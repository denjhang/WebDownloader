# Web Downloader - 构建说明

## 构建方法

本项目提供三种构建方式，选择最适合你的：

### 方法1：使用构建脚本（推荐）

#### Windows (MSYS2/Git Bash)
```bash
./build.sh          # 编译项目
./build.sh clean    # 清理构建文件
```

#### Windows (命令提示符/PowerShell)
```cmd
build.bat           # 编译项目
build.bat clean     # 清理构建文件
```

### 方法2：使用CMake

```bash
# 配置
cmake -B build -G "Unix Makefiles"

# 编译
cmake --build build

# 清理
rm -rf build
```

### 方法3：使用Makefile

```bash
make            # 编译项目
make clean      # 清理构建文件
make rebuild    # 清理并重新编译
make run        # 编译并运行
make help       # 显示帮助
```

---

## 构建要求

### 必需工具
- **编译器**: MinGW GCC 15.2.0 或更高版本
- **CMake**: 3.15 或更高版本（如果使用CMake）
- **Make**: GNU Make（如果使用Makefile）

### 必需库
所有库都是Windows系统库，无需额外安装：
- d3d11 (DirectX 11)
- d3dcompiler
- dxgi
- winhttp
- gdi32
- dwmapi
- imm32
- ole32
- shell32
- urlmon
- comdlg32

### 第三方依赖
项目已包含以下依赖，无需额外下载：
- **ImGui**: 图形界面库（imgui/目录）
- **nlohmann/json**: JSON解析库（json.hpp）

---

## 构建输出

编译成功后会生成：
- **WebDownloader.exe** - 主程序（约8MB）

运行时生成的文件：
- **progress.json** - 程序状态保存
- **网站名_filelist.txt** - 文件列表
- **网站名_aria2.txt** - Aria2下载脚本
- **download.txt** - 临时下载列表
- **downloads/** - 下载目录

---

## 推荐的构建流程

### 首次构建
```bash
# 使用构建脚本（最简单）
./build.sh

# 或使用CMake（更灵活）
cmake -B build -G "Unix Makefiles"
cmake --build build
```

### 日常开发
```bash
# 修改代码后，只需重新编译
./build.sh

# 或使用Makefile（增量编译更快）
make
```

### 完全重新编译
```bash
# 清理后重新编译
./build.sh clean
./build.sh

# 或使用Makefile
make rebuild
```

---

## 构建脚本说明

### build.sh / build.bat
- 自动创建build目录
- 配置CMake
- 编译项目
- 复制可执行文件到项目根目录
- 显示构建结果

**优点**：
- 一键构建
- 自动处理目录
- 彩色输出（build.sh）
- 错误处理

### Makefile
- 增量编译（只编译修改的文件）
- 多个目标（clean, rebuild, run）
- 简洁的命令

**优点**：
- 编译速度快（增量编译）
- 命令简短
- 适合频繁修改代码

### CMakeLists.txt
- 跨平台构建配置
- 自动依赖管理
- 支持多种生成器

**优点**：
- 最灵活
- 跨平台
- IDE集成好

---

## 常见问题

### Q: 编译失败，提示找不到库
A: 确保使用MinGW环境，所有库都是Windows系统库。

### Q: CMake配置失败
A: 检查CMake版本是否 >= 3.15，使用 `cmake --version` 查看。

### Q: Makefile编译失败
A: 确保在MSYS2或Git Bash环境中运行，不要在Windows命令提示符中使用Makefile。

### Q: 编译很慢
A:
- 首次编译需要编译所有文件（约30秒）
- 后续使用Makefile增量编译更快（约5秒）
- 或使用 `cmake --build build -j4` 并行编译

### Q: 想要调试版本
A:
```bash
# CMake
cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build

# Makefile
# 修改Makefile，添加 -g 到CXXFLAGS
```

---

## 构建性能对比

| 方法 | 首次编译 | 增量编译 | 易用性 |
|------|---------|---------|--------|
| build.sh | 30秒 | 30秒 | ⭐⭐⭐⭐⭐ |
| CMake | 30秒 | 15秒 | ⭐⭐⭐⭐ |
| Makefile | 30秒 | 5秒 | ⭐⭐⭐⭐ |

**推荐**：
- 偶尔编译：使用 `build.sh`
- 频繁修改：使用 `make`
- IDE开发：使用 CMake

---

## 项目结构

```
WebDownloader/
├── main.cpp              # 主程序
├── link_extractor.cpp    # 链接提取器
├── link_extractor.h
├── persistence.cpp       # 数据持久化
├── persistence.h
├── json.hpp              # JSON库
├── CMakeLists.txt        # CMake配置
├── Makefile              # Makefile
├── build.sh              # Linux/Mac构建脚本
├── build.bat             # Windows构建脚本
├── BUILD.md              # 本文件
├── imgui/                # ImGui库
│   ├── imgui.cpp
│   ├── imgui.h
│   └── ...
├── docs/                 # 文档
│   ├── 更新说明_v4.4_独立日志和文件管理.txt
│   └── ...
└── build/                # 构建目录（自动生成）
```

---

## 维护建议

### 添加新源文件
1. 将文件添加到 `CMakeLists.txt` 的 `add_executable`
2. 将文件添加到 `Makefile` 的 `SOURCES`
3. 重新编译

### 添加新库
1. 将库添加到 `CMakeLists.txt` 的 `target_link_libraries`
2. 将库添加到 `Makefile` 的 `LIBS`
3. 重新编译

### 修改编译选项
- CMake: 修改 `CMakeLists.txt` 的 `target_compile_options`
- Makefile: 修改 `Makefile` 的 `CXXFLAGS`

---

## 版本信息

- **项目版本**: v4.4
- **编译器**: MinGW GCC 15.2.0
- **C++标准**: C++17
- **构建系统**: CMake 3.15+ / GNU Make

---

## 联系方式

如有问题或建议，请查看项目文档或提交Issue。
