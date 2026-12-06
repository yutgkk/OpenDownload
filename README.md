# OpenDownload 全能下载器

C++20 / Qt 6，Windows 中文下载器。v0.2.0 开发版，MIT 主程序许可证。

- 基础 HTTP/HTTPS 并发下载；高级队列通过 aria2 支持匿名 FTP、本地 BT 种子、magnet、多连接与续传。
- FFmpeg 下载有权保存的非 DRM HTTPS M3U8；中断后重新下载，不支持分片续传。
- JSON 原子持久化、可信 SHA-256 比对、可选 ClamAV 扫描。
- 10,000 任务写入、去重、重启读取测试已配置，结果以 CI 为准。

## 使用
高级下载窗口手动选择可信 aria2c、FFmpeg 和可选 clamscan；如果 aria2c/FFmpeg 已放在程序目录，会自动识别。第三方工具须单独安装，遵循各自许可证。仅下载有权保存的资源。

## 编译
Qt 6 Widgets/Network、CMake 3.21+；运行 `cmake -S . -B build`、`cmake --build build --config Release`、`ctest --test-dir build -C Release --output-on-failure`。

预览版尚未独立安全审计，BT、磁力及 Windows 全流程测试以实际 CI 结果为准。
