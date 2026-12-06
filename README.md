# OpenDownload 全能下载器

C++20 / Qt 6 中文下载器。0.1 开发版：HTTP/HTTPS 批量队列、并发下载、进度、取消、会话去重。未完成：断点续传、持久化、BT、FTP、M3U8、安全审计。

## 编译
安装 Qt 6 Widgets、Network 和 CMake 3.21+，运行 `cmake -S . -B build` 与 `cmake --build build --config Release`。Windows Actions 生成便携包。

仅下载有权保存的资源。当前版本尚未验证，不用于生产环境。

## aria2 实验后端
点击 aria2 持久化下载，手动选择官方 aria2c 和可选 ClamAV clamscan。支持 HTTP(S)、magnet、单任务多连接、队列 JSON 原子保存。每行 URL 后可附可信 SHA-256。扫描结果不保证文件安全。当前未打包第三方工具，未验证大规模队列、断点恢复或磁力下载。
