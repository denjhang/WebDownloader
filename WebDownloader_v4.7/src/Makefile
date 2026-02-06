# Web Downloader Makefile
# 使用方法：
#   make        - 编译项目
#   make clean  - 清理构建文件
#   make rebuild - 清理并重新编译
#   make run    - 编译并运行

# 编译器设置
CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -I. -Iimgui

# 链接库
LIBS = -ld3d11 -ld3dcompiler -ldxgi -lwinhttp -lgdi32 -ldwmapi -limm32 -lole32 -lshell32 -lurlmon -lcomdlg32 -lshlwapi
LDFLAGS = -static-libgcc -static-libstdc++

# 源文件
SOURCES = main.cpp link_extractor.cpp persistence.cpp \
          imgui/imgui.cpp imgui/imgui_draw.cpp imgui/imgui_tables.cpp imgui/imgui_widgets.cpp \
          imgui/imgui_impl_win32.cpp imgui/imgui_impl_dx11.cpp

# 目标文件
OBJECTS = $(SOURCES:.cpp=.o)

# 可执行文件
TARGET = WebDownloader.exe

# 默认目标
all: $(TARGET)
	@echo "================================"
	@echo "构建完成！"
	@echo "文件: $(TARGET)"
	@ls -lh $(TARGET) | awk '{print "大小:", $$5}'
	@echo "================================"

# 链接
$(TARGET): $(OBJECTS)
	@echo "链接 $(TARGET)..."
	@$(CXX) $(OBJECTS) -o $(TARGET) $(LDFLAGS) $(LIBS)

# 编译
%.o: %.cpp
	@echo "编译 $<..."
	@$(CXX) $(CXXFLAGS) -c $< -o $@

# 清理
clean:
	@echo "清理构建文件..."
	@rm -f $(OBJECTS) $(TARGET)
	@rm -rf build
	@echo "清理完成"

# 重新编译
rebuild: clean all

# 运行
run: all
	@echo "运行 $(TARGET)..."
	@./$(TARGET)

# 显示帮助
help:
	@echo "Web Downloader Makefile"
	@echo ""
	@echo "使用方法:"
	@echo "  make        - 编译项目"
	@echo "  make clean  - 清理构建文件"
	@echo "  make rebuild - 清理并重新编译"
	@echo "  make run    - 编译并运行"
	@echo "  make help   - 显示此帮助信息"

.PHONY: all clean rebuild run help
