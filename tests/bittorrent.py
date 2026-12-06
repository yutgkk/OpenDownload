import hashlib
import pathlib
import subprocess
import tempfile
import time
import libtorrent as lt

with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp)
    seed = root / "seed"
    seed.mkdir()
    payload = b"OpenDownload local integration fixture\n" * 65536
    (seed / "sample.bin").write_bytes(payload)
    fs = lt.file_storage()
    fs.add_file("sample.bin", len(payload))
    creator = lt.create_torrent(fs, 16384, lt.create_torrent.v1_only)
    lt.set_piece_hashes(creator, str(seed))
    torrent = root / "fixture.torrent"
    torrent.write_bytes(lt.bencode(creator.generate()))
    info = lt.torrent_info(str(torrent))
    session = lt.session({"listen_interfaces": "127.0.0.1:0", "enable_dht": False,
                          "enable_lsd": False, "enable_upnp": False, "enable_natpmp": False})
    handle = session.add_torrent({"ti": info, "save_path": str(seed)})
    for _ in range(100):
        if handle.status().is_seeding:
            break
        time.sleep(0.1)
    assert handle.status().is_seeding, "local seed not ready"
    peer = f"127.0.0.1:{session.listen_port()}"
    # Supply the seed through a local HTTP tracker, including magnet metadata lookup.
    import http.server
    import threading
    import socket
    class Tracker(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            peers = socket.inet_aton("127.0.0.1") + session.listen_port().to_bytes(2, "big")
            body = lt.bencode({"interval": 2, "complete": 1, "incomplete": 0, "peers": peers})
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        def log_message(self, *args):
            pass
    tracker = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Tracker)
    threading.Thread(target=tracker.serve_forever, daemon=True).start()
    tracker_url = f"http://127.0.0.1:{tracker.server_port}/announce"
    import urllib.parse
    for mode in ("torrent", "magnet"):
        dest = root / ("aria2-" + mode)
        dest.mkdir()
        if mode == "torrent":
            meta = lt.bdecode(torrent.read_bytes())
            meta[b"announce"] = tracker_url.encode()
            tracked = root / "tracked.torrent"
            tracked.write_bytes(lt.bencode(meta))
            source = str(tracked)
        else:
            source = lt.make_magnet_uri(info) + "&tr=" + urllib.parse.quote(tracker_url, safe="")
        subprocess.run(["aria2c", "--no-conf", "--enable-dht=false",
                        "--enable-dht6=false", "--bt-enable-lpd=false",
                        "--enable-peer-exchange=false", "--seed-time=0",
                        "--check-integrity=true", "--bt-tracker-interval=2",
                        "--bt-stop-timeout=45", "--dir=" + str(dest), source],
                       check=True, timeout=100)
        assert (dest / "sample.bin").read_bytes() == payload
        print(f"aria2 {mode}: transfer and checksum verified", flush=True)
    tracker.shutdown()
    tracker.server_close()
    # libtorrent directly connects a second local peer for deterministic magnet exchange.
    for mode in ("torrent", "magnet"):
        dest = root / mode
        dest.mkdir()
        settings = {"listen_interfaces": "127.0.0.1:0", "enable_dht": False,
                    "enable_lsd": False, "enable_upnp": False, "enable_natpmp": False}
        leecher = lt.session(settings)
        if mode == "torrent":
            params = lt.add_torrent_params()
            params.ti = info
        else:
            params = lt.parse_magnet_uri(lt.make_magnet_uri(info))
        params.save_path = str(dest)
        task = leecher.add_torrent(params)
        for _ in range(240):
            task.connect_peer(("127.0.0.1", session.listen_port()))
            if task.status().is_seeding:
                break
            time.sleep(0.25)
        assert task.status().is_seeding, f"{mode}: transfer incomplete"
        assert hashlib.sha256((dest / "sample.bin").read_bytes()).digest() == hashlib.sha256(payload).digest()
        print(f"{mode}: local peer transfer and SHA-256 verified", flush=True)
        leecher.remove_torrent(task)
# This verifies the protocol via libtorrent, not the application or aria2 integration.
