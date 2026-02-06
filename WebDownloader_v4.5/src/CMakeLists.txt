cmake_minimum_required(VERSION 3.15)
project(WebDownloader)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ImGui source path
set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/imgui")

# ImGui sources
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/imgui_impl_win32.cpp
    ${IMGUI_DIR}/imgui_impl_dx11.cpp
)

# Main application
add_executable(WebDownloader
    main.cpp
    link_extractor.cpp
    persistence.cpp
    ${IMGUI_SOURCES}
)

# Include directories
target_include_directories(WebDownloader PRIVATE
    ${IMGUI_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}  # For json.hpp
)

# Windows libraries
if(WIN32)
    # For MinGW, add static linking flags
    if(MINGW)
        target_link_options(WebDownloader PRIVATE -static-libgcc -static-libstdc++)
    endif()

    target_link_libraries(WebDownloader
        d3d11
        d3dcompiler
        dxgi
        winhttp
        gdi32
        dwmapi
        imm32
        ole32
        shell32
        urlmon
        comdlg32  # For file dialogs
    )
endif()

# Compiler flags for Windows
if(MSVC)
    target_compile_options(WebDownloader PRIVATE /W4 /utf-8)
    target_compile_definitions(WebDownloader PRIVATE
        _CRT_SECURE_NO_WARNINGS
        UNICODE
        _UNICODE
    )
else()
    target_compile_options(WebDownloader PRIVATE -Wall -Wextra)
endif()
