@echo off
REM Web Downloader 构建脚本 (Windows)

setlocal enabledelayedexpansion

echo ================================
echo Web Downloader 构建脚本
echo ================================
echo.

REM 检查是否需要清理
if "%1"=="clean" (
    echo 清理构建目录...
    if exist build rmdir /s /q build
    echo 清理完成
    exit /b 0
)

REM 创建构建目录
if not exist build (
    echo 创建构建目录...
    mkdir build
)

REM 进入构建目录
cd build

REM 配置CMake
echo 配置CMake...
cmake -G "Unix Makefiles" .. >nul 2>&1
if errorlevel 1 (
    echo CMake配置失败
    cmake -G "Unix Makefiles" ..
    cd ..
    exit /b 1
)
echo CMake配置成功
echo.

REM 编译
echo 开始编译...
cmake --build . 2>&1 | findstr /V "warning:"
if errorlevel 1 (
    echo 编译失败
    cd ..
    exit /b 1
)
echo 编译成功
echo.

REM 复制可执行文件到项目根目录
if exist WebDownloader.exe (
    copy /Y WebDownloader.exe .. >nul
    echo 可执行文件已复制到项目根目录
)

REM 返回项目根目录
cd ..

REM 显示文件信息
if exist WebDownloader.exe (
    for %%A in (WebDownloader.exe) do set SIZE=%%~zA
    set /a SIZE_MB=!SIZE! / 1048576
    echo.
    echo ================================
    echo 构建完成！
    echo 文件: WebDownloader.exe
    echo 大小: !SIZE_MB! MB
    echo ================================
)

endlocal
