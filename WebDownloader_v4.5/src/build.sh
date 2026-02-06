#!/bin/bash
# Web Downloader 构建脚本

set -e  # 遇到错误立即退出

echo "================================"
echo "Web Downloader 构建脚本"
echo "================================"
echo ""

# 颜色定义
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m' # No Color

# 检查是否需要清理
if [ "$1" == "clean" ]; then
    echo -e "${YELLOW}清理构建目录...${NC}"
    rm -rf build
    echo -e "${GREEN}✓ 清理完成${NC}"
    exit 0
fi

# 创建构建目录
if [ ! -d "build" ]; then
    echo -e "${YELLOW}创建构建目录...${NC}"
    mkdir build
fi

# 进入构建目录
cd build

# 配置CMake
echo -e "${YELLOW}配置CMake...${NC}"
cmake -G "Unix Makefiles" .. || {
    echo -e "${RED}✗ CMake配置失败${NC}"
    exit 1
}
echo -e "${GREEN}✓ CMake配置成功${NC}"
echo ""

# 编译
echo -e "${YELLOW}开始编译...${NC}"
cmake --build . || {
    echo -e "${RED}✗ 编译失败${NC}"
    exit 1
}
echo -e "${GREEN}✓ 编译成功${NC}"
echo ""

# 复制可执行文件到项目根目录
if [ -f "WebDownloader.exe" ]; then
    cp WebDownloader.exe ..
    echo -e "${GREEN}✓ 可执行文件已复制到项目根目录${NC}"
fi

# 显示文件信息
if [ -f "../WebDownloader.exe" ]; then
    SIZE=$(ls -lh ../WebDownloader.exe | awk '{print $5}')
    echo ""
    echo "================================"
    echo -e "${GREEN}构建完成！${NC}"
    echo "文件: WebDownloader.exe"
    echo "大小: $SIZE"
    echo "================================"
fi
