#pragma once

#include <string>
#include <vector>
#include <set>
#include <cstdint>
#include <functional>
#include <atomic>

struct LinkInfo {
    std::string url;
    std::string filename;
    std::string extension;
    int64_t size{0};
};

class LinkExtractor {
public:
    LinkExtractor();

    std::vector<LinkInfo> extractLinks(const std::string& baseUrl);
    void setFileTypeFilter(const std::set<std::string>& extensions);
    std::set<std::string> getAvailableExtensions() const { return availableExtensions; }
    void setRecursive(bool recursive) { this->recursive = recursive; }
    int getTotalDirectories() const { return totalDirectories; }
    int getTotalFiles() const { return totalFiles; }
    void setProgressCallback(std::function<void(int dirs, int files)> callback) {
        progressCallback = callback;
    }
    void setLinkCallback(std::function<void(const LinkInfo&)> callback) {
        linkCallback = callback;
    }

private:
    std::string downloadPage(const std::string& url);
    std::vector<std::string> parseLinks(const std::string& html, const std::string& baseUrl);
    void extractLinksRecursive(const std::string& url, std::vector<LinkInfo>& results, std::set<std::string>& visited);
    bool isDirectory(const std::string& url);
    std::string getFileExtension(const std::string& filename);
    bool shouldIncludeFile(const std::string& extension);

    std::set<std::string> fileTypeFilter;
    std::set<std::string> availableExtensions;
    bool filterEnabled{false};
    bool recursive{true};
    std::atomic<int> totalDirectories{0};
    std::atomic<int> totalFiles{0};
    std::function<void(int, int)> progressCallback;
    std::function<void(const LinkInfo&)> linkCallback;

    static constexpr const wchar_t* USER_AGENT =
        L"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
        L"(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36";
};
