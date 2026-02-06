#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "link_extractor.h"
#include "persistence.h"
#include <d3d11.h>
#include <tchar.h>
#include <string>
#include <vector>
#include <memory>
#include <set>
#include <fstream>
#include <chrono>
#include <mutex>
#include <thread>
#include <filesystem>
#include <regex>  // 用于URL解析
#include <cmath>  // 用于std::ceil和std::sqrt
#include <shlwapi.h>  // 用于PathFileExistsA

#pragma comment(lib, "shlwapi.lib")

// DirectX data
static ID3D11Device* g_pd3dDevice = nullptr;
static ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
static IDXGISwapChain* g_pSwapChain = nullptr;
static ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;

// Forward declarations
bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Forward declaration of TabState
struct TabState;

// Application state - Single tab state
struct TabState {
    char urlInput[512] = "https://gbs.joshw.info/";
    LinkExtractor linkExtractor;
    std::vector<LinkInfo> extractedLinks;
    std::set<std::string> availableExtensions;
    std::set<std::string> selectedExtensions;
    bool extracting = false;
    std::string statusMessage;
    bool searchParentDirs = true;   // 搜寻父目录
    bool searchSubDirs = true;      // 搜寻子目录
    std::atomic<int> currentDirs{0};
    std::atomic<int> currentFiles{0};
    std::mutex linksMutex;  // Protect extractedLinks for thread-safe access

    // Aria2 process management
    HANDLE aria2Process = nullptr;
    HANDLE aria2Thread = nullptr;
    bool aria2Running = false;
    std::atomic<bool> shouldStopAria2{false};
    std::string downloadDir;  // Download directory for this tab
    std::string tabName = "Tab 1";  // Tab display name

    // Window state for ImGui child window
    bool windowOpen = true;        // Is window open
    bool windowFocused = false;    // Is window focused
    ImVec2 windowPos = ImVec2(50, 50);    // Window position
    ImVec2 windowSize = ImVec2(800, 600); // Window size
    bool forceSetPosition = false; // Force update position (for auto-layout)

    // Per-window log
    std::string logBuffer;         // Independent log for this window
    bool autoScrollLog = true;     // Auto-scroll for this window's log
    std::mutex logMutex;           // Protect log buffer

    // Network speed monitoring
    std::atomic<double> uploadSpeed{0.0};    // Upload speed in KB/s
    std::atomic<double> downloadSpeed{0.0};  // Download speed in KB/s
    std::atomic<size_t> totalBytesUploaded{0};
    std::atomic<size_t> totalBytesDownloaded{0};
    std::chrono::steady_clock::time_point lastSpeedUpdate;
};

// Global application state
struct AppState {
    std::vector<std::unique_ptr<TabState>> tabs;
    int activeTabIndex = 0;
    int nextWindowNumber = 1;  // Track next window number for naming
};

static AppState g_appState;

// Forward declarations for helper functions
void AddLog(TabState* tab, const std::string& message);
void StartAria2Download();
void StopAria2Download();
void RenderTabWindow(TabState* tab, int tabIndex);

// Helper function to get current active tab
TabState& GetActiveTab() {
    if (g_appState.tabs.empty()) {
        g_appState.tabs.push_back(std::make_unique<TabState>());
        g_appState.activeTabIndex = 0;
    }
    // Ensure activeTabIndex is valid
    if (g_appState.activeTabIndex < 0 || g_appState.activeTabIndex >= (int)g_appState.tabs.size()) {
        g_appState.activeTabIndex = 0;
    }
    return *g_appState.tabs[g_appState.activeTabIndex];
}

// Render a single tab as a child window
void RenderTabWindow(TabState* tab, int tabIndex) {
    if (!tab->windowOpen) return;

    // Ensure window doesn't overlap with taskbar (minimum Y = 50)
    const float taskbarHeight = 50.0f;
    if (tab->windowPos.y < taskbarHeight) {
        tab->windowPos.y = taskbarHeight;
    }

    // Set window position and size
    // Use ImGuiCond_Always if forceSetPosition is true (for auto-layout)
    ImGuiCond posCondition = tab->forceSetPosition ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGuiCond sizeCondition = tab->forceSetPosition ? ImGuiCond_Always : ImGuiCond_FirstUseEver;

    ImGui::SetNextWindowPos(tab->windowPos, posCondition);
    ImGui::SetNextWindowSize(tab->windowSize, sizeCondition);

    // Reset the force flag after using it
    if (tab->forceSetPosition) {
        tab->forceSetPosition = false;
    }

    // Don't force focus every frame - it interrupts input fields
    // The window will naturally get focus when user clicks on it
    // if (tabIndex == g_appState.activeTabIndex) {
    //     ImGui::SetNextWindowFocus();
    // }

    // Build window title with network speed
    char windowTitle[256];
    double upSpeed = tab->uploadSpeed.load();
    double downSpeed = tab->downloadSpeed.load();

    if (upSpeed > 0.0 || downSpeed > 0.0) {
        snprintf(windowTitle, sizeof(windowTitle), "%s  [↑%.1f KB/s ↓%.1f KB/s]",
                 tab->tabName.c_str(), upSpeed, downSpeed);
    } else {
        snprintf(windowTitle, sizeof(windowTitle), "%s", tab->tabName.c_str());
    }

    // Begin window with close button
    if (!ImGui::Begin(windowTitle, &tab->windowOpen,
                      ImGuiWindowFlags_None)) {
        ImGui::End();
        return;
    }

    // Update window state
    bool wasFocused = tab->windowFocused;
    tab->windowFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootWindow);
    tab->windowPos = ImGui::GetWindowPos();
    tab->windowSize = ImGui::GetWindowSize();

    // Clamp window position to not overlap taskbar
    if (tab->windowPos.y < taskbarHeight) {
        tab->windowPos.y = taskbarHeight;
        ImGui::SetWindowPos(ImVec2(tab->windowPos.x, taskbarHeight));
    }

    // If window is focused or hovered and clicked, update active tab index
    // This ensures the taskbar tab highlights when user interacts with the window
    if (tab->windowFocused && g_appState.activeTabIndex != tabIndex) {
        g_appState.activeTabIndex = tabIndex;
    }
    // Also update if window is clicked (use RootWindow flag to include child windows)
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootWindow | ImGuiHoveredFlags_ChildWindows) &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        g_appState.activeTabIndex = tabIndex;
    }
    // Additionally, if any item in this window is active (being interacted with), update active tab
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && g_appState.activeTabIndex != tabIndex) {
        g_appState.activeTabIndex = tabIndex;
    }

    // Split into left and right panels
    float leftPanelWidth = tab->windowSize.x * 0.65f - 20;

    ImGui::BeginChild("LeftPanel", ImVec2(leftPanelWidth, 0), true);

    ImGui::Text("Web Downloader - Link Extractor + Aria2");
    ImGui::Separator();

    // URL input
    ImGui::Text("Website URL:");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##url", tab->urlInput, sizeof(tab->urlInput));

    ImGui::Separator();

    // Extract links button and options
    if (ImGui::Button("递归抓取", ImVec2(120, 40))) {
        if (!tab->extracting) {
            tab->extracting = true;
            tab->statusMessage = "正在递归抓取链接...";
            tab->currentDirs = 0;
            tab->currentFiles = 0;
            {
                std::lock_guard<std::mutex> lock(tab->linksMutex);
                tab->extractedLinks.clear();
            }
            AddLog(tab, "开始递归抓取: " + std::string(tab->urlInput));

            // Extract domain name from URL for window title
            std::string url = tab->urlInput;
            std::string domain;
            size_t start = url.find("://");
            if (start != std::string::npos) {
                start += 3;  // Skip "://"
                size_t end = url.find("/", start);
                if (end == std::string::npos) end = url.length();
                domain = url.substr(start, end - start);

                // Remove "www." prefix if present
                if (domain.substr(0, 4) == "www.") {
                    domain = domain.substr(4);
                }

                // Update window name to domain
                tab->tabName = domain;
                AddLog(tab, "窗口重命名为: " + domain);
            }

            // Capture current tab pointer to avoid issues when switching tabs
            TabState* currentTab = tab;

            // Run extraction in separate thread
            std::thread([currentTab]() {
                currentTab->linkExtractor.setRecursive(true);

                // Set progress callback to update UI in real-time
                currentTab->linkExtractor.setProgressCallback([currentTab](int dirs, int files) {
                    currentTab->currentDirs = dirs;
                    currentTab->currentFiles = files;
                });

                // Set link callback to display links in real-time
                currentTab->linkExtractor.setLinkCallback([currentTab](const LinkInfo& link) {
                    std::lock_guard<std::mutex> lock(currentTab->linksMutex);
                    currentTab->extractedLinks.push_back(link);
                });

                auto finalLinks = currentTab->linkExtractor.extractLinks(
                    currentTab->urlInput);

                // Update final results
                {
                    std::lock_guard<std::mutex> lock(currentTab->linksMutex);
                    currentTab->extractedLinks = finalLinks;
                }
                currentTab->availableExtensions = currentTab->linkExtractor.getAvailableExtensions();
                currentTab->currentDirs = currentTab->linkExtractor.getTotalDirectories();
                currentTab->currentFiles = currentTab->linkExtractor.getTotalFiles();
                currentTab->extracting = false;

                char buffer[256];
                snprintf(buffer, sizeof(buffer), "[OK] 完成！找到 %d 个文件，扫描了 %d 个目录",
                    currentTab->currentFiles.load(),
                    currentTab->currentDirs.load());
                currentTab->statusMessage = buffer;
                AddLog(currentTab, buffer);

                // Log file types found
                std::string extList = "找到的文件类型: ";
                for (const auto& ext : currentTab->availableExtensions) {
                    extList += ext + " ";
                }
                AddLog(currentTab, extList);

                // Auto-save file list and aria2 script
                std::string domain = currentTab->tabName;
                std::string safeFilename = domain;
                // Replace invalid filename characters
                for (char& c : safeFilename) {
                    if (c == ':' || c == '/' || c == '\\' || c == '?' || c == '*' || c == '"' || c == '<' || c == '>' || c == '|') {
                        c = '_';
                    }
                }

                // Save file list (plain filenames, no URL encoding)
                std::string fileListPath = safeFilename + "_filelist.txt";
                std::ofstream fileList(fileListPath);
                if (fileList.is_open()) {
                    for (const auto& link : currentTab->extractedLinks) {
                        fileList << link.filename << "\n";
                    }
                    fileList.close();
                    AddLog(currentTab, "[OK] 文件列表已保存到: " + fileListPath);
                } else {
                    AddLog(currentTab, "[ERROR] 无法保存文件列表");
                }

                // Save aria2 download script
                std::string aria2ScriptPath = safeFilename + "_aria2.txt";
                std::ofstream aria2Script(aria2ScriptPath);
                if (aria2Script.is_open()) {
                    for (const auto& link : currentTab->extractedLinks) {
                        aria2Script << link.url << "\n";
                        aria2Script << "  out=" << link.filename << "\n";
                    }
                    aria2Script.close();
                    AddLog(currentTab, "[OK] Aria2脚本已保存到: " + aria2ScriptPath);
                } else {
                    AddLog(currentTab, "[ERROR] 无法保存Aria2脚本");
                }

                // Auto-save progress after extraction completes
                AddLog(currentTab, "自动保存进度...");
                if (SaveProgress(g_appState, "progress.json")) {
                    AddLog(currentTab, "[OK] 进度已自动保存");
                } else {
                    AddLog(currentTab, "[ERROR] 自动保存失败");
                }
            }).detach();
        }
    }

    // Checkboxes for search options
    ImGui::SameLine();
    ImGui::Checkbox("搜寻父目录", &tab->searchParentDirs);
    ImGui::SameLine();
    ImGui::Checkbox("搜寻子目录", &tab->searchSubDirs);

    ImGui::SameLine();
    if (tab->extracting) {
        ImGui::TextColored(ImVec4(1, 1, 0, 1), "%s", tab->statusMessage.c_str());
    } else {
        ImGui::TextColored(ImVec4(0, 1, 0, 1), "%s", tab->statusMessage.c_str());
    }

    // Show real-time extraction progress
    if (tab->extracting || tab->currentFiles > 0) {
        ImGui::Separator();
        ImGui::Text("抓取进度：");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1), "目录: %d", tab->currentDirs.load());
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.5f, 1), "文件: %d", tab->currentFiles.load());

        // Show real-time link preview
        {
            std::lock_guard<std::mutex> lock(tab->linksMutex);
            if (!tab->extractedLinks.empty()) {
                ImGui::Text("已找到的文件（共 %d 个）：", (int)tab->extractedLinks.size());

                // 使用BeginChild创建可滚动区域，扩展到和日志一样高
                if (ImGui::BeginChild("LinkPreview", ImVec2(0, 0), true,
                                      ImGuiWindowFlags_HorizontalScrollbar)) {
                    // 显示所有链接
                    for (const auto& link : tab->extractedLinks) {
                        ImGui::TextWrapped("[%s] %s", link.extension.c_str(), link.filename.c_str());
                    }

                    // 抓取过程中自动滚动到底部
                    if (tab->extracting && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 10) {
                        ImGui::SetScrollHereY(1.0f);
                    }
                }
                ImGui::EndChild();
            }
        }
    }

    // File type filter
    if (!tab->availableExtensions.empty()) {
        ImGui::Separator();
        ImGui::Text("File Type Filter (select types to download):");

        int count = 0;
        for (const auto& ext : tab->availableExtensions) {
            bool selected = tab->selectedExtensions.find(ext) !=
                tab->selectedExtensions.end();

            if (ImGui::Checkbox(ext.c_str(), &selected)) {
                if (selected) {
                    tab->selectedExtensions.insert(ext);
                } else {
                    tab->selectedExtensions.erase(ext);
                }
            }

            count++;
            if (count % 6 != 0) {
                ImGui::SameLine();
            }
        }

        ImGui::Separator();

        // Download buttons
        if (!tab->aria2Running) {
            if (ImGui::Button("开始下载 (Start Download)", ImVec2(200, 40))) {
                // Set active tab to this tab before starting download
                g_appState.activeTabIndex = tabIndex;
                StartAria2Download();
            }
            ImGui::SameLine();
            if (ImGui::Button("载入Aria2脚本", ImVec2(150, 40))) {
                // Set active tab to this tab
                g_appState.activeTabIndex = tabIndex;

                // Open file dialog to select aria2 script
                std::string scriptPath;
                OPENFILENAMEA ofn = {0};
                char szFile[260] = {0};
                ofn.lStructSize = sizeof(ofn);
                ofn.hwndOwner = nullptr;
                ofn.lpstrFile = szFile;
                ofn.nMaxFile = sizeof(szFile);
                ofn.lpstrFilter = "Aria2 Script\0*_aria2.txt\0All Files\0*.*\0";
                ofn.nFilterIndex = 1;
                ofn.lpstrFileTitle = nullptr;
                ofn.nMaxFileTitle = 0;
                ofn.lpstrInitialDir = nullptr;
                ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;

                if (GetOpenFileNameA(&ofn)) {
                    scriptPath = szFile;
                    AddLog(tab, "载入Aria2脚本: " + scriptPath);

                    // Read and parse aria2 script
                    std::ifstream scriptFile(scriptPath);
                    if (scriptFile.is_open()) {
                        std::vector<LinkInfo> loadedLinks;
                        std::string line;
                        std::string currentUrl;

                        while (std::getline(scriptFile, line)) {
                            // Remove carriage return if present
                            if (!line.empty() && line.back() == '\r') {
                                line.pop_back();
                            }

                            if (line.empty()) continue;

                            if (line[0] != ' ') {
                                // This is a URL line
                                currentUrl = line;
                            } else {
                                // This is an option line (starts with space)
                                if (line.find("out=") == 2 && !currentUrl.empty()) {
                                    std::string filename = line.substr(6); // Skip "  out="
                                    LinkInfo link;
                                    link.url = currentUrl;
                                    link.filename = filename;
                                    // Extract extension
                                    size_t dotPos = filename.find_last_of('.');
                                    if (dotPos != std::string::npos) {
                                        link.extension = filename.substr(dotPos);
                                    }
                                    loadedLinks.push_back(link);
                                    currentUrl.clear();
                                }
                            }
                        }
                        scriptFile.close();

                        // Update tab with loaded links
                        {
                            std::lock_guard<std::mutex> lock(tab->linksMutex);
                            tab->extractedLinks = loadedLinks;

                            // Update available extensions
                            tab->availableExtensions.clear();
                            for (const auto& link : loadedLinks) {
                                if (!link.extension.empty()) {
                                    tab->availableExtensions.insert(link.extension);
                                }
                            }

                            // Select all extensions by default
                            tab->selectedExtensions = tab->availableExtensions;
                        }

                        AddLog(tab, "[OK] 成功载入 " + std::to_string(loadedLinks.size()) + " 个文件");
                        tab->statusMessage = "已载入 " + std::to_string(loadedLinks.size()) + " 个文件";
                    } else {
                        AddLog(tab, "[ERROR] 无法打开脚本文件");
                    }
                }
            }
        } else {
            if (ImGui::Button("停止下载 (Stop Download)", ImVec2(200, 40))) {
                // Set active tab to this tab before stopping download
                g_appState.activeTabIndex = tabIndex;
                StopAria2Download();
            }
        }

        ImGui::SameLine();
        if (tab->aria2Running) {
            ImGui::TextColored(ImVec4(0, 1, 0, 1), "Aria2 运行中...");
        } else {
            ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1),
                "已选择 %d 种文件类型", (int)tab->selectedExtensions.size());
        }
    }

    ImGui::EndChild();

    ImGui::SameLine();

    // Right panel - log
    ImGui::BeginChild("RightPanel", ImVec2(0, 0), true);

    ImGui::Text("日志 (Log)");
    ImGui::SameLine();
    if (ImGui::SmallButton("清空")) {
        std::lock_guard<std::mutex> lock(tab->logMutex);
        tab->logBuffer.clear();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("复制全部")) {
        std::string textToCopy;
        {
            std::lock_guard<std::mutex> lock(tab->logMutex);
            textToCopy = tab->logBuffer;
        }
        ImGui::SetClipboardText(textToCopy.c_str());
        AddLog(tab, "[OK] 已复制到剪贴板");
    }
    ImGui::SameLine();
    ImGui::Checkbox("自动滚动", &tab->autoScrollLog);

    ImGui::Separator();

    // Log display area with scrollbar - use InputTextMultiline for selection support
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.1f, 0.1f, 0.1f, 1.0f));
    {
        std::lock_guard<std::mutex> lock(tab->logMutex);
        // Use a static buffer for display (InputTextMultiline requires writable buffer)
        static char displayBuffer[100000] = {0};
        strncpy(displayBuffer, tab->logBuffer.c_str(), sizeof(displayBuffer) - 1);
        displayBuffer[sizeof(displayBuffer) - 1] = '\0';

        ImGui::InputTextMultiline("##log", displayBuffer, sizeof(displayBuffer),
            ImVec2(-1, -1), ImGuiInputTextFlags_ReadOnly);
    }
    ImGui::PopStyleColor();

    ImGui::EndChild();

    ImGui::End();
}

// 智能查找 aria2c.exe 路径
// 优先级：1. 程序同目录 2. tools目录 3. 系统PATH
std::string FindAria2Path() {
    // 1. 获取程序所在目录
    char exePath[MAX_PATH];
    GetModuleFileNameA(NULL, exePath, MAX_PATH);
    std::string exeDir = std::string(exePath);
    size_t pos = exeDir.find_last_of("\\/");
    if (pos != std::string::npos) {
        exeDir = exeDir.substr(0, pos);
    }

    // 2. 检查程序同目录
    std::string localAria2 = exeDir + "\\aria2c.exe";
    if (PathFileExistsA(localAria2.c_str())) {
        return localAria2;
    }

    // 3. 检查 tools 目录（兼容旧版本）
    std::string toolsAria2 = exeDir + "\\tools\\aria2-1.37.0-win-64bit-build1\\aria2c.exe";
    if (PathFileExistsA(toolsAria2.c_str())) {
        return toolsAria2;
    }

    // 4. 尝试相对路径（开发环境）
    if (PathFileExistsA("tools\\aria2-1.37.0-win-64bit-build1\\aria2c.exe")) {
        return "tools\\aria2-1.37.0-win-64bit-build1\\aria2c.exe";
    }

    // 5. 使用系统 PATH（假设用户已安装）
    return "aria2c.exe";
}

// Helper function to add log
// Add log message to specific tab's log buffer
void AddLog(TabState* tab, const std::string& message) {
    if (!tab) return;

    std::lock_guard<std::mutex> lock(tab->logMutex);
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    char timeStr[32];
    strftime(timeStr, sizeof(timeStr), "%H:%M:%S", localtime(&time));
    tab->logBuffer += "[" + std::string(timeStr) + "] " + message + "\n";

    // Keep log buffer size reasonable (last 10000 chars)
    if (tab->logBuffer.size() > 10000) {
        tab->logBuffer = tab->logBuffer.substr(tab->logBuffer.size() - 10000);
    }
}

// Extract domain name from URL for download directory
std::string GetDownloadDirFromUrl(const std::string& url) {
    std::regex urlRegex(R"(https?://([^/]+))");
    std::smatch match;

    if (std::regex_search(url, match, urlRegex)) {
        std::string domain = match[1].str();

        // Clean invalid characters for directory name
        std::replace(domain.begin(), domain.end(), ':', '_');
        std::replace(domain.begin(), domain.end(), '?', '_');
        std::replace(domain.begin(), domain.end(), '*', '_');
        std::replace(domain.begin(), domain.end(), '"', '_');
        std::replace(domain.begin(), domain.end(), '<', '_');
        std::replace(domain.begin(), domain.end(), '>', '_');
        std::replace(domain.begin(), domain.end(), '|', '_');

        return "downloads/" + domain;
    }

    return "downloads/unknown";
}

// Generate aria2 download script and start download
void StartAria2Download() {
    // Filter links based on selected extensions
    std::vector<std::string> filteredUrls;

    {
        std::lock_guard<std::mutex> lock(GetActiveTab().linksMutex);
        for (const auto& link : GetActiveTab().extractedLinks) {
            if (GetActiveTab().selectedExtensions.empty() ||
                GetActiveTab().selectedExtensions.find(link.extension) != GetActiveTab().selectedExtensions.end()) {
                filteredUrls.push_back(link.url);
            }
        }
    }

    if (filteredUrls.empty()) {
        AddLog(&GetActiveTab(), "没有选择任何文件");
        return;
    }

    // Write URLs to download.txt
    std::ofstream urlFile("download.txt");
    if (!urlFile.is_open()) {
        AddLog(&GetActiveTab(), "[ERROR] 无法创建 download.txt");
        return;
    }

    for (const auto& url : filteredUrls) {
        urlFile << url << "\n";
    }
    urlFile.close();

    AddLog(&GetActiveTab(), "[OK] 已生成 download.txt (" + std::to_string(filteredUrls.size()) + " 个文件)");

    // Create downloads directory based on URL domain
    std::string downloadDir = GetDownloadDirFromUrl(GetActiveTab().urlInput);
    std::filesystem::create_directories(downloadDir);
    AddLog(&GetActiveTab(), "下载目录: " + downloadDir);

    // Start aria2 in a separate thread
    if (GetActiveTab().aria2Running) {
        AddLog(&GetActiveTab(), "Aria2 已在运行中");
        return;
    }

    GetActiveTab().shouldStopAria2 = false;
    // Capture downloadDir by value for the thread
    GetActiveTab().aria2Thread = CreateThread(nullptr, 0, [](LPVOID param) -> DWORD {
        std::string downloadDir = *static_cast<std::string*>(param);
        delete static_cast<std::string*>(param);  // Clean up

        AddLog(&GetActiveTab(), "正在启动 Aria2...");

        // Create pipes for stdout/stderr redirection
        HANDLE hReadPipe, hWritePipe;
        SECURITY_ATTRIBUTES sa = {sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};

        if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
            AddLog(&GetActiveTab(), "[ERROR] 无法创建管道");
            return 1;
        }

        // Make sure the read handle is not inherited
        SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

        // Setup process startup info
        STARTUPINFOA si = {0};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.hStdOutput = hWritePipe;
        si.hStdError = hWritePipe;
        si.wShowWindow = SW_HIDE;

        PROCESS_INFORMATION pi = {0};

        // 智能查找 aria2c.exe 路径
        std::string aria2Path = FindAria2Path();

        // 验证 aria2c.exe 是否存在
        bool aria2Exists = false;
        if (aria2Path == "aria2c.exe") {
            // 如果是系统PATH，尝试验证
            // 简单检查：尝试创建进程看是否能找到
            aria2Exists = true; // 假设存在，如果不存在CreateProcess会失败
        } else {
            // 检查文件是否存在
            aria2Exists = PathFileExistsA(aria2Path.c_str());
        }

        if (!aria2Exists) {
            std::string errorMsg = "[ERROR] 未找到 aria2c.exe\n\n"
                "请将 aria2c.exe 放在以下任一位置：\n"
                "1. 程序同目录\n"
                "2. 添加到系统 PATH 环境变量\n\n"
                "下载地址：https://github.com/aria2/aria2/releases";

            AddLog(&GetActiveTab(), errorMsg);
            MessageBoxA(nullptr, errorMsg.c_str(), "错误", MB_OK | MB_ICONERROR);
            CloseHandle(hReadPipe);
            CloseHandle(hWritePipe);
            return 1;
        }

        AddLog(&GetActiveTab(), "[OK] 使用 aria2c: " + aria2Path);

        // Build command line with dynamic download directory
        std::string cmdLine = "\"" + aria2Path + "\" "
            "--input-file=download.txt "
            "--dir=" + downloadDir + " "
            "--max-connection-per-server=16 "
            "--split=16 "
            "--min-split-size=1M "
            "--max-concurrent-downloads=5 "
            "--continue=true "
            "--auto-file-renaming=false "
            "--console-log-level=notice "
            "--summary-interval=1";

        // Create process
        if (!CreateProcessA(nullptr, const_cast<char*>(cmdLine.c_str()),
            nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            std::string errorMsg = "[ERROR] 无法启动 Aria2\n\n可能原因：\n"
                "1. aria2c.exe 文件损坏\n"
                "2. 缺少必要的 DLL 文件\n"
                "3. 权限不足";

            AddLog(&GetActiveTab(), errorMsg);
            MessageBoxA(nullptr, errorMsg.c_str(), "错误", MB_OK | MB_ICONERROR);
            CloseHandle(hReadPipe);
            CloseHandle(hWritePipe);
            return 1;
        }

        GetActiveTab().aria2Process = pi.hProcess;
        GetActiveTab().aria2Running = true;
        AddLog(&GetActiveTab(), "[OK] Aria2 已启动");

        CloseHandle(hWritePipe);
        CloseHandle(pi.hThread);

        // Read output in a loop
        char buffer[4096];
        DWORD bytesRead;

        while (!GetActiveTab().shouldStopAria2) {
            if (ReadFile(hReadPipe, buffer, sizeof(buffer) - 1, &bytesRead, nullptr) && bytesRead > 0) {
                buffer[bytesRead] = '\0';

                // Process output line by line
                std::string output(buffer);
                size_t pos = 0;
                while ((pos = output.find('\n')) != std::string::npos) {
                    std::string line = output.substr(0, pos);
                    if (!line.empty() && line != "\r") {
                        // Remove carriage return
                        if (!line.empty() && line.back() == '\r') {
                            line.pop_back();
                        }
                        if (!line.empty()) {
                            AddLog(&GetActiveTab(), "[Aria2] " + line);

                            // Parse download speed from aria2 output
                            // Format: "DL:123.4KiB" or "DL:1.2MiB"
                            size_t dlPos = line.find("DL:");
                            if (dlPos != std::string::npos) {
                                size_t endPos = line.find_first_of(" \t", dlPos + 3);
                                if (endPos != std::string::npos) {
                                    std::string speedStr = line.substr(dlPos + 3, endPos - dlPos - 3);
                                    double speed = 0.0;

                                    // Parse speed value
                                    if (speedStr.find("MiB") != std::string::npos) {
                                        speed = std::stod(speedStr) * 1024.0; // Convert MiB to KiB
                                    } else if (speedStr.find("KiB") != std::string::npos) {
                                        speed = std::stod(speedStr);
                                    } else if (speedStr.find("GiB") != std::string::npos) {
                                        speed = std::stod(speedStr) * 1024.0 * 1024.0; // Convert GiB to KiB
                                    }

                                    GetActiveTab().downloadSpeed = speed;
                                }
                            }

                            // Parse upload speed (for seeding)
                            // Format: "UP:12.3KiB"
                            size_t upPos = line.find("UP:");
                            if (upPos != std::string::npos) {
                                size_t endPos = line.find_first_of(" \t", upPos + 3);
                                if (endPos != std::string::npos) {
                                    std::string speedStr = line.substr(upPos + 3, endPos - upPos - 3);
                                    double speed = 0.0;

                                    if (speedStr.find("MiB") != std::string::npos) {
                                        speed = std::stod(speedStr) * 1024.0;
                                    } else if (speedStr.find("KiB") != std::string::npos) {
                                        speed = std::stod(speedStr);
                                    } else if (speedStr.find("GiB") != std::string::npos) {
                                        speed = std::stod(speedStr) * 1024.0 * 1024.0;
                                    }

                                    GetActiveTab().uploadSpeed = speed;
                                }
                            }
                        }
                    }
                    output.erase(0, pos + 1);
                }
            } else {
                // Check if process is still running
                DWORD exitCode;
                if (GetExitCodeProcess(pi.hProcess, &exitCode) && exitCode != STILL_ACTIVE) {
                    break;
                }
                Sleep(100);
            }
        }

        // Wait for process to finish
        WaitForSingleObject(pi.hProcess, 5000);

        DWORD exitCode;
        GetExitCodeProcess(pi.hProcess, &exitCode);

        CloseHandle(hReadPipe);
        CloseHandle(pi.hProcess);

        GetActiveTab().aria2Process = nullptr;
        GetActiveTab().aria2Running = false;

        // Clear network speed
        GetActiveTab().uploadSpeed = 0.0;
        GetActiveTab().downloadSpeed = 0.0;

        if (exitCode == 0) {
            AddLog(&GetActiveTab(), "[OK] Aria2 下载完成");
        } else {
            AddLog(&GetActiveTab(), "[ERROR] Aria2 退出，代码: " + std::to_string(exitCode));
        }

        return 0;
    }, new std::string(downloadDir), 0, nullptr);  // Pass downloadDir as parameter
}

// Stop aria2 download
void StopAria2Download() {
    if (!GetActiveTab().aria2Running) {
        return;
    }

    AddLog(&GetActiveTab(), "正在停止 Aria2...");
    GetActiveTab().shouldStopAria2 = true;

    if (GetActiveTab().aria2Process) {
        TerminateProcess(GetActiveTab().aria2Process, 0);
        WaitForSingleObject(GetActiveTab().aria2Process, 2000);
    }

    if (GetActiveTab().aria2Thread) {
        WaitForSingleObject(GetActiveTab().aria2Thread, 2000);
        CloseHandle(GetActiveTab().aria2Thread);
        GetActiveTab().aria2Thread = nullptr;
    }

    GetActiveTab().aria2Running = false;

    // Clear network speed
    GetActiveTab().uploadSpeed = 0.0;
    GetActiveTab().downloadSpeed = 0.0;

    AddLog(&GetActiveTab(), "[OK] Aria2 已停止");
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // Set DPI awareness for crisp display
    HMODULE user32 = LoadLibraryA("user32.dll");
    if (user32) {
        typedef BOOL (WINAPI *SetProcessDpiAwarenessContext_t)(void*);
        SetProcessDpiAwarenessContext_t func =
            (SetProcessDpiAwarenessContext_t)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (func) {
            func((void*)-4); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        } else {
            HMODULE shcore = LoadLibraryA("shcore.dll");
            if (shcore) {
                typedef HRESULT (WINAPI *SetProcessDpiAwareness_t)(int);
                SetProcessDpiAwareness_t func2 =
                    (SetProcessDpiAwareness_t)GetProcAddress(shcore, "SetProcessDpiAwareness");
                if (func2) {
                    func2(2); // PROCESS_PER_MONITOR_DPI_AWARE
                }
                FreeLibrary(shcore);
            }
        }
        FreeLibrary(user32);
    }

    // Initialize COM for folder browser
    CoInitialize(nullptr);

    // Load progress from file, or create first tab if no save file exists
    if (!LoadProgress(g_appState, "progress.json")) {
        // No save file or load failed, create default tab
        g_appState.tabs.push_back(std::make_unique<TabState>());
        g_appState.tabs[0]->tabName = "Window 1";
        g_appState.activeTabIndex = 0;
        AddLog(g_appState.tabs[0].get(), "未找到保存文件，创建默认窗口");
    } else {
        AddLog(&GetActiveTab(), "成功加载保存的进度，恢复 " + std::to_string(g_appState.tabs.size()) + " 个窗口");
    }

    // Create application window
    WNDCLASSEXW wc = {
        sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L,
        GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr,
        L"WebDownloader", nullptr
    };
    RegisterClassExW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Web Downloader - Link Extractor",
        WS_OVERLAPPEDWINDOW, 100, 100, 1400, 900,
        nullptr, nullptr, wc.hInstance, nullptr);

    // Initialize Direct3D
    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWMAXIMIZED);  // 自动最大化窗口
    UpdateWindow(hwnd);

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Set global font scale for crisp display
    io.FontGlobalScale = 1.0f;

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();

    // Setup Platform/Renderer backends
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    // Load high-DPI font with proper configuration
    ImFontConfig fontConfig;
    fontConfig.OversampleH = 2;
    fontConfig.OversampleV = 2;
    fontConfig.PixelSnapH = true;

    ImFont* font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\msyh.ttc", 20.0f, &fontConfig,
        io.Fonts->GetGlyphRangesChineseSimplifiedCommon());

    if (!font) {
        // Fallback to SimSun if Microsoft YaHei is not available
        font = io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\simsun.ttc", 20.0f, &fontConfig,
            io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
    }

    if (!font) {
        // Final fallback to default font
        fontConfig.SizePixels = 20.0f;
        io.Fonts->AddFontDefault(&fontConfig);
    }

    // Main loop
    bool done = false;
    ImVec4 clear_color = ImVec4(0.1f, 0.1f, 0.1f, 1.00f);

    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }
        if (done)
            break;

        // Start the Dear ImGui frame
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // Render all tab windows FIRST
        for (int i = 0; i < (int)g_appState.tabs.size(); i++) {
            RenderTabWindow(g_appState.tabs[i].get(), i);
        }

        // Top taskbar - render LAST so it's always on top
        float taskbarHeight = 50;
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x, taskbarHeight));
        ImGui::SetNextWindowBgAlpha(1.0f);  // Fully opaque

        // Force focus on taskbar ONLY when clicked, not just hovered
        // This prevents stealing focus from input fields
        ImVec2 mousePos = ImGui::GetMousePos();
        if (mousePos.y < taskbarHeight && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ImGui::SetNextWindowFocus();
        }

        ImGui::Begin("Taskbar", nullptr,
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoScrollbar);

        // Debug logging disabled - taskbar is working correctly now
        // static int frameCount = 0;
        // frameCount++;
        // if (frameCount % 60 == 0) {
        //     bool isHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        //     bool isFocused = ImGui::IsWindowFocused();
        //     AddLog("任务栏状态 - Hovered: " + std::string(isHovered ? "是" : "否") +
        //            ", Focused: " + std::string(isFocused ? "是" : "否"));
        // }

        // "+" button to create new window (leftmost)
        bool plusButtonHovered = false;
        bool plusButtonClicked = ImGui::Button("+##newwindow", ImVec2(30, 30));
        plusButtonHovered = ImGui::IsItemHovered();

        // Alternative click detection: if button is hovered and mouse is clicked
        if (!plusButtonClicked && plusButtonHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            plusButtonClicked = true;
            // AddLog("+ 按钮被点击（备用检测）！");  // Debug log disabled
        }

        // Debug log disabled
        // if (plusButtonHovered && frameCount % 30 == 0) {
        //     AddLog("+ 按钮被悬停");
        // }

        if (plusButtonClicked) {
            AddLog(&GetActiveTab(), "+ 按钮被点击！");

            // Check if all windows are closed, reset counter
            bool anyWindowOpen = false;
            for (auto& tab : g_appState.tabs) {
                if (tab->windowOpen) {
                    anyWindowOpen = true;
                    break;
                }
            }
            if (!anyWindowOpen) {
                g_appState.nextWindowNumber = 1;  // Reset to 1 if all closed
            }

            int newTabIndex = g_appState.tabs.size();
            g_appState.tabs.push_back(std::make_unique<TabState>());
            g_appState.tabs[newTabIndex]->tabName = "Window " + std::to_string(g_appState.nextWindowNumber);
            g_appState.tabs[newTabIndex]->windowPos = ImVec2(50 + newTabIndex * 30, taskbarHeight + 50 + newTabIndex * 30);
            g_appState.activeTabIndex = newTabIndex;
            g_appState.nextWindowNumber++;  // Increment for next window

            AddLog(g_appState.tabs[newTabIndex].get(), "创建窗口: " + g_appState.tabs[newTabIndex]->tabName);
        }

        // Auto-layout button (tile all windows)
        ImGui::SameLine();
        bool layoutClicked = ImGui::Button("自动布局##autolayout", ImVec2(80, 30));
        bool layoutHovered = ImGui::IsItemHovered();

        // Alternative click detection
        if (!layoutClicked && layoutHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            layoutClicked = true;
            // AddLog("自动布局按钮被点击（备用检测）！");  // Debug log disabled
        }

        if (layoutClicked) {
            AddLog(&GetActiveTab(), "自动布局按钮被点击！");
            // Calculate grid layout
            int windowCount = 0;
            for (auto& tab : g_appState.tabs) {
                if (tab->windowOpen) windowCount++;
            }

            // AddLog("当前打开的窗口数: " + std::to_string(windowCount));  // Debug log disabled

            if (windowCount > 0) {
                // Calculate grid dimensions
                int cols = (int)std::ceil(std::sqrt(windowCount));
                int rows = (int)std::ceil((float)windowCount / cols);

                float availableWidth = io.DisplaySize.x;
                float availableHeight = io.DisplaySize.y - taskbarHeight;
                float windowWidth = availableWidth / cols;
                float windowHeight = availableHeight / rows;

                // AddLog("网格布局: " + std::to_string(rows) + "行 × " + std::to_string(cols) + "列");  // Debug log disabled

                int idx = 0;
                for (auto& tab : g_appState.tabs) {
                    if (tab->windowOpen) {
                        int row = idx / cols;
                        int col = idx % cols;
                        tab->windowPos = ImVec2(col * windowWidth, taskbarHeight + row * windowHeight);
                        tab->windowSize = ImVec2(windowWidth - 10, windowHeight - 10);
                        tab->forceSetPosition = true;  // Force update position
                        idx++;
                    }
                }
                AddLog(&GetActiveTab(), "[OK] 自动布局完成");
            }
        }

        ImGui::SameLine();
        ImGui::Text("窗口:");
        ImGui::SameLine();

        // Render window buttons with close buttons (only show open windows)
        for (int i = 0; i < (int)g_appState.tabs.size(); i++) {
            // Skip closed windows in taskbar
            if (!g_appState.tabs[i]->windowOpen) continue;

            ImGui::SameLine();

            // Tab background color (light blue if active, gray if not)
            // Use activeTabIndex instead of windowFocused for more reliable highlighting
            ImVec4 tabColor = (i == g_appState.activeTabIndex)
                ? ImVec4(0.3f, 0.6f, 0.9f, 1.0f)   // Light blue for active
                : ImVec4(0.25f, 0.25f, 0.25f, 1.0f); // Dark gray for inactive

            ImGui::PushStyleColor(ImGuiCol_Button, tabColor);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.4f, 0.7f, 1.0f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.2f, 0.5f, 0.8f, 1.0f));

            // Tab button
            std::string buttonId = g_appState.tabs[i]->tabName + "##tab" + std::to_string(i);
            bool tabClicked = ImGui::Button(buttonId.c_str(), ImVec2(100, 30));
            bool tabHovered = ImGui::IsItemHovered();

            ImGui::PopStyleColor(3);

            // Alternative click detection for tab
            if (!tabClicked && tabHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                tabClicked = true;
            }

            if (tabClicked) {
                // Focus this window
                g_appState.tabs[i]->windowOpen = true;
                g_appState.activeTabIndex = i;
            }

            // Close button (×) next to tab - light blue/gray style
            ImGui::SameLine(0, 2);

            // Close button color based on active state
            ImVec4 closeNormalColor = (i == g_appState.activeTabIndex)
                ? ImVec4(0.5f, 0.75f, 1.0f, 1.0f)    // Light blue for active
                : ImVec4(0.4f, 0.4f, 0.4f, 1.0f);    // Gray for inactive

            ImGui::PushStyleColor(ImGuiCol_Button, closeNormalColor);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 0.5f, 0.5f, 1.0f));  // Light red on hover
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.9f, 0.3f, 0.3f, 1.0f));   // Darker red on click

            std::string closeId = "×##close" + std::to_string(i);
            bool closeClicked = ImGui::Button(closeId.c_str(), ImVec2(20, 30));
            bool closeHovered = ImGui::IsItemHovered();

            ImGui::PopStyleColor(3);

            // Alternative click detection for close button
            if (!closeClicked && closeHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                closeClicked = true;
                // AddLog("关闭按钮被点击（备用检测）！");  // Debug log disabled
            }

            if (closeClicked) {
                g_appState.tabs[i]->windowOpen = false;
                AddLog(g_appState.tabs[i].get(), "关闭窗口: " + g_appState.tabs[i]->tabName);
            }
        }

        ImGui::End();  // Taskbar window

        // Rendering
        ImGui::Render();
        const float clear_color_with_alpha[4] = {
            clear_color.x, clear_color.y, clear_color.z, clear_color.w
        };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color_with_alpha);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_pSwapChain->Present(1, 0);
    }

    // Cleanup
    // Save progress before exit
    AddLog(&GetActiveTab(), "正在保存进度...");
    if (SaveProgress(g_appState, "progress.json")) {
        AddLog(&GetActiveTab(), "[OK] 进度已保存到 progress.json");
    } else {
        AddLog(&GetActiveTab(), "[ERROR] 保存进度失败");
    }

    // Stop aria2 for all tabs
    for (auto& tab : g_appState.tabs) {
        if (tab->aria2Running) {
            AddLog(tab.get(), "正在停止标签页 " + tab->tabName + " 的 Aria2...");
            tab->shouldStopAria2 = true;

            if (tab->aria2Process) {
                TerminateProcess(tab->aria2Process, 0);
                WaitForSingleObject(tab->aria2Process, 2000);
            }

            if (tab->aria2Thread) {
                WaitForSingleObject(tab->aria2Thread, 2000);
                CloseHandle(tab->aria2Thread);
                tab->aria2Thread = nullptr;
            }

            tab->aria2Running = false;
        }
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    CoUninitialize();

    return 0;
}

// Helper functions for DirectX
bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };
    HRESULT res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED)
        res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags,
            featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res != S_OK)
        return false;

    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
    pBackBuffer->Release();
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
            return 0;
        if (g_pd3dDevice != nullptr) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
            CreateRenderTarget();
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU)
            return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
