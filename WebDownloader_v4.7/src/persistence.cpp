#include "persistence.h"
#include "json.hpp"
#include "link_extractor.h"
#include "imgui.h"
#include <fstream>
#include <set>
#include <vector>
#include <memory>
#include <atomic>
#include <mutex>
#include <windows.h>

using json = nlohmann::json;

// Forward declaration from main.cpp
struct TabState {
    char urlInput[512];
    LinkExtractor linkExtractor;
    std::vector<LinkInfo> extractedLinks;
    std::set<std::string> availableExtensions;
    std::set<std::string> selectedExtensions;
    bool extracting;
    std::string statusMessage;
    bool searchParentDirs;      // 搜寻父目录
    bool searchSubDirs;         // 搜寻子目录
    std::atomic<int> currentDirs;
    std::atomic<int> currentFiles;
    std::mutex linksMutex;
    HANDLE aria2Process;
    HANDLE aria2Thread;
    bool aria2Running;
    std::atomic<bool> shouldStopAria2;
    std::string downloadDir;
    std::string tabName;
    bool windowOpen;
    bool windowFocused;
    ImVec2 windowPos;
    ImVec2 windowSize;
    bool forceSetPosition;
    // Per-window log
    std::string logBuffer;
    bool autoScrollLog;
    std::mutex logMutex;

    // Network speed monitoring
    std::atomic<double> uploadSpeed;
    std::atomic<double> downloadSpeed;
    std::atomic<size_t> totalBytesUploaded;
    std::atomic<size_t> totalBytesDownloaded;
    std::chrono::steady_clock::time_point lastSpeedUpdate;
};

struct AppState {
    std::vector<std::unique_ptr<TabState>> tabs;
    int activeTabIndex;
    int nextWindowNumber;
};

// Helper: Convert LinkInfo to JSON
void to_json(json& j, const LinkInfo& link) {
    j = json{
        {"url", link.url},
        {"filename", link.filename},
        {"extension", link.extension},
        {"size", link.size}
    };
}

// Helper: Convert JSON to LinkInfo
void from_json(const json& j, LinkInfo& link) {
    j.at("url").get_to(link.url);
    j.at("filename").get_to(link.filename);
    j.at("extension").get_to(link.extension);
    if (j.contains("size")) {
        j.at("size").get_to(link.size);
    }
}

// Save all tabs state to JSON file
bool SaveProgress(const AppState& appState, const std::string& filename) {
    try {
        json j;
        j["version"] = "4.2";
        j["nextWindowNumber"] = appState.nextWindowNumber;
        j["activeTabIndex"] = appState.activeTabIndex;

        json tabsArray = json::array();

        for (const auto& tab : appState.tabs) {
            json tabJson;

            // Basic info
            tabJson["tabName"] = tab->tabName;
            tabJson["urlInput"] = std::string(tab->urlInput);
            tabJson["downloadDir"] = tab->downloadDir;
            tabJson["statusMessage"] = tab->statusMessage;

            // Window state
            tabJson["windowOpen"] = tab->windowOpen;
            tabJson["windowPos"] = {tab->windowPos.x, tab->windowPos.y};
            tabJson["windowSize"] = {tab->windowSize.x, tab->windowSize.y};

            // Extracted links (thread-safe access)
            {
                std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(tab->linksMutex));
                tabJson["extractedLinks"] = tab->extractedLinks;
            }

            // Extensions
            tabJson["availableExtensions"] = tab->availableExtensions;
            tabJson["selectedExtensions"] = tab->selectedExtensions;

            // Statistics
            tabJson["currentDirs"] = tab->currentDirs.load();
            tabJson["currentFiles"] = tab->currentFiles.load();

            tabsArray.push_back(tabJson);
        }

        j["tabs"] = tabsArray;

        // Write to file
        std::ofstream file(filename);
        if (!file.is_open()) {
            return false;
        }

        file << j.dump(2);  // Pretty print with 2-space indent
        file.close();

        return true;
    }
    catch (const std::exception& e) {
        // Log error (would need AddLog function)
        return false;
    }
}

// Load tabs state from JSON file
bool LoadProgress(AppState& appState, const std::string& filename) {
    try {
        std::ifstream file(filename);
        if (!file.is_open()) {
            return false;  // File doesn't exist, not an error
        }

        json j;
        file >> j;
        file.close();

        // Check version
        if (!j.contains("version")) {
            return false;
        }

        // Clear existing tabs
        appState.tabs.clear();

        // Load global state
        if (j.contains("nextWindowNumber")) {
            appState.nextWindowNumber = j["nextWindowNumber"];
        }
        if (j.contains("activeTabIndex")) {
            appState.activeTabIndex = j["activeTabIndex"];
        }

        // Load tabs
        if (j.contains("tabs") && j["tabs"].is_array()) {
            for (const auto& tabJson : j["tabs"]) {
                auto tab = std::make_unique<TabState>();

                // Basic info
                if (tabJson.contains("tabName")) {
                    tab->tabName = tabJson["tabName"];
                }
                if (tabJson.contains("urlInput")) {
                    std::string url = tabJson["urlInput"];
                    strncpy_s(tab->urlInput, url.c_str(), sizeof(tab->urlInput) - 1);
                }
                if (tabJson.contains("downloadDir")) {
                    tab->downloadDir = tabJson["downloadDir"];
                }
                if (tabJson.contains("statusMessage")) {
                    tab->statusMessage = tabJson["statusMessage"];
                }

                // Window state
                if (tabJson.contains("windowOpen")) {
                    tab->windowOpen = tabJson["windowOpen"];
                }
                if (tabJson.contains("windowPos") && tabJson["windowPos"].is_array() && tabJson["windowPos"].size() == 2) {
                    tab->windowPos.x = tabJson["windowPos"][0];
                    tab->windowPos.y = tabJson["windowPos"][1];
                }
                if (tabJson.contains("windowSize") && tabJson["windowSize"].is_array() && tabJson["windowSize"].size() == 2) {
                    tab->windowSize.x = tabJson["windowSize"][0];
                    tab->windowSize.y = tabJson["windowSize"][1];
                }

                // Extracted links
                if (tabJson.contains("extractedLinks") && tabJson["extractedLinks"].is_array()) {
                    tab->extractedLinks = tabJson["extractedLinks"].get<std::vector<LinkInfo>>();
                }

                // Extensions
                if (tabJson.contains("availableExtensions")) {
                    tab->availableExtensions = tabJson["availableExtensions"].get<std::set<std::string>>();
                }
                if (tabJson.contains("selectedExtensions")) {
                    tab->selectedExtensions = tabJson["selectedExtensions"].get<std::set<std::string>>();
                }

                // Statistics
                if (tabJson.contains("currentDirs")) {
                    tab->currentDirs = tabJson["currentDirs"];
                }
                if (tabJson.contains("currentFiles")) {
                    tab->currentFiles = tabJson["currentFiles"];
                }

                appState.tabs.push_back(std::move(tab));
            }
        }

        // Validate activeTabIndex
        if (appState.activeTabIndex < 0 || appState.activeTabIndex >= (int)appState.tabs.size()) {
            appState.activeTabIndex = 0;
        }

        // If no tabs loaded, create a default one
        if (appState.tabs.empty()) {
            appState.tabs.push_back(std::make_unique<TabState>());
            appState.activeTabIndex = 0;
        }

        return true;
    }
    catch (const std::exception& e) {
        // Log error
        return false;
    }
}
