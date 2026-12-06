# OpenDownload 全能下载器

免费开源的 Windows 中文下载器。当前为早期开发版本。

## 第一阶段
HTTP/HTTPS 批量下载、并发队列、进度显示与取消下载。

## 后续计划
断点续传、持久化队列、FTP/SFTP、BT、Magnet、授权 M3U8、校验及安全审计。

## 编译
需要 CMake 3.21+、C++20 和 Qt 6 (Widgets, Network)。

```sh
cmake -S . -B build
cmake --build build --config Release
```

仅下载有权保存的资源。未经测试的开发版本不应作为生产工具使用。
