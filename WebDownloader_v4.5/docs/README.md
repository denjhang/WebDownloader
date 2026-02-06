# Web Downloader v3.1 - Link Extractor + Aria2

一个基于C++和ImGui的网页链接抓取工具，配合aria2实现高速下载，支持实时日志显示。

## 功能特性

- ✅ **链接抓取**：递归抓取网站所有文件链接
- ✅ **实时显示**：抓取一条显示一条，实时查看进度
- ✅ **文件类型筛选**：支持按扩展名筛选文件
- ✅ **Aria2集成**：一键启动aria2，无需手动运行脚本
- ✅ **实时日志**：Aria2输出重定向到程序，实时显示下载进度
- ✅ **日志复制**：支持文本选择、一键复制全部日志
- ✅ **高DPI显示**：点对点清晰显示，20px微软雅黑字体
- ✅ **进程管理**：支持停止下载，程序退出自动清理

## 使用说明

### 1. 抓取链接
1. 运行 `WebDownloader_v3.1.exe`
2. 输入网站URL（如：https://gbs.joshw.info/）
3. 点击"递归抓取所有链接"
4. 实时查看抓取进度和最新找到的文件
5. 等待抓取完成

### 2. 筛选文件类型
- 在"File Type Filter"区域勾选要下载的文件类型
- 如：7z, zip, rar等

### 3. 开始下载
1. 点击"开始下载 (Start Download)"
2. Aria2自动启动，在程序内显示实时进度
3. 需要时点击"停止下载 (Stop Download)"

### 4. 日志操作
- **选择文本**：鼠标拖动选择日志内容
- **复制选中**：Ctrl+C 或右键复制
- **复制全部**：点击"复制全部"按钮
- **清空日志**：点击"清空"按钮

## Aria2参数说明

- `--max-connection-per-server=16` - 每个服务器最大连接数
- `--split=16` - 单文件最大分片数
- `--min-split-size=1M` - 最小分片大小
- `--max-concurrent-downloads=5` - 最大并发下载数
- `--continue=true` - 支持断点续传
- `--auto-file-renaming=false` - 禁止自动重命名

## 项目结构

```
.
├── WebDownloader_v3.1.exe    # 主程序
├── download.txt               # 下载链接列表（自动生成）
├── downloads/                 # 下载目录
├── tools/                     # 工具目录
│   └── aria2-1.37.0-win-64bit-build1/
│       └── aria2c.exe         # Aria2下载器
├── docs/                      # 文档目录
├── old_versions/              # 旧版本
└── build/                     # 编译目录
```

## 版本历史

- **v3.1** - 集成Aria2自动下载，实时日志，日志复制
- **v3.0** - 重构为链接抓取器 + Aria2下载
- **v2.4** - 修复Apache排序链接问题
- **v2.3** - 集成aria2风格的HTTPS下载和重试机制
- **v2.2** - 添加右侧日志区域，过滤无用文件
- **v2.1** - 修复文件识别BUG，实时进度显示
- **v2.0** - 高DPI显示，递归抓取
- **v1.0** - 初始版本

## 技术栈

- **ImGui** - 图形界面库
- **DirectX 11** - 渲染后端
- **WinHTTP** - HTTP/HTTPS请求
- **Aria2** - 高速下载器
- **C++17** - 编程语言

## 编译说明

```bash
mkdir build && cd build
cmake ..
make -j4
# 如果链接失败，使用手动链接：
c++ CMakeFiles/WebDownloader.dir/*.o CMakeFiles/WebDownloader.dir/imgui/*.o \
  -o WebDownloader.exe -lwinhttp -ld3d11 -ld3dcompiler -ldxgi -lgdi32 \
  -ldwmapi -limm32 -lole32 -lshell32 -lurlmon -static-libgcc -static-libstdc++
```

## 注意事项

- 需要Windows 10/11系统
- 确保 `tools/aria2-1.37.0-win-64bit-build1/aria2c.exe` 存在
- 下载的文件保存在 `downloads/` 目录
- 支持断点续传，可随时停止和恢复下载
- 下载过程中不要关闭程序
- 日志区域支持鼠标选择和复制
