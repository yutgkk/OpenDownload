# OpenDownload 全能下载器

C++20 / Qt 6 中文下载器。0.1 开发版：HTTP/HTTPS 批量队列、并发下载、进度、取消、会话去重。未完成：断点续传、持久化、BT、FTP、M3U8、安全审计。

## 编译
安装 Qt 6 Widgets、Network 和 CMake 3.21+，运行 `cmake -S . -B build` 与 `cmake --build build --config Release`。Windows Actions 生成便携包。

仅下载有权保存的资源。当前版本尚未验证，不用于生产环境。
