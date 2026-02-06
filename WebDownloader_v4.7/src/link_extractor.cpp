#include "link_extractor.h"
#include <windows.h>
#include <winhttp.h>
#include <regex>
#include <algorithm>

LinkExtractor::LinkExtractor() {}

void LinkExtractor::setFileTypeFilter(const std::set<std::string>& extensions) {
    fileTypeFilter = extensions;
    filterEnabled = !extensions.empty();
}

std::string LinkExtractor::downloadPage(const std::string& url) {
    // Convert URL to wide string
    int urlLen = MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, nullptr, 0);
    std::wstring wUrl(urlLen, 0);
    MultiByteToWideChar(CP_UTF8, 0, url.c_str(), -1, &wUrl[0], urlLen);

    // Initialize WinHTTP
    HINTERNET hSession = WinHttpOpen(USER_AGENT,
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);

    if (!hSession) {
        return "";
    }

    // Parse URL
    URL_COMPONENTSW urlComp = {0};
    urlComp.dwStructSize = sizeof(urlComp);
    urlComp.dwSchemeLength = -1;
    urlComp.dwHostNameLength = -1;
    urlComp.dwUrlPathLength = -1;

    if (!WinHttpCrackUrl(wUrl.c_str(), 0, 0, &urlComp)) {
        WinHttpCloseHandle(hSession);
        return "";
    }

    std::wstring hostName(urlComp.lpszHostName, urlComp.dwHostNameLength);
    std::wstring urlPath(urlComp.lpszUrlPath, urlComp.dwUrlPathLength);

    // Connect
    HINTERNET hConnect = WinHttpConnect(hSession, hostName.c_str(),
        urlComp.nPort, 0);

    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return "";
    }

    // Open request
    DWORD flags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET",
        urlPath.c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);

    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "";
    }

    // Send request
    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS,
        0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "";
    }

    // Receive response
    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "";
    }

    // Read data
    std::string result;
    const DWORD bufferSize = 8192;
    char buffer[bufferSize];
    DWORD bytesRead = 0;

    while (WinHttpReadData(hRequest, buffer, bufferSize, &bytesRead) && bytesRead > 0) {
        result.append(buffer, bytesRead);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    return result;
}

std::vector<std::string> LinkExtractor::parseLinks(const std::string& html, const std::string& baseUrl) {
    std::vector<std::string> links;

    // Match href attributes in anchor tags
    std::regex linkRegex(R"(href\s*=\s*[\"']([^\"']+)[\"'])", std::regex::icase);
    std::smatch match;

    std::string::const_iterator searchStart(html.cbegin());
    while (std::regex_search(searchStart, html.cend(), match, linkRegex)) {
        std::string link = match[1].str();

        // Skip empty links, anchors, javascript, and Apache sorting links
        if (link.empty() || link[0] == '#' ||
            link.find("javascript:") == 0 ||
            link.find("mailto:") == 0 ||
            link.find("?C=") == 0) {  // Skip Apache directory sorting links
            searchStart = match.suffix().first;
            continue;
        }

        // Convert relative URLs to absolute
        if (link.find("http://") != 0 && link.find("https://") != 0) {
            if (link[0] == '/') {
                // Absolute path
                size_t schemeEnd = baseUrl.find("://");
                if (schemeEnd != std::string::npos) {
                    size_t hostEnd = baseUrl.find('/', schemeEnd + 3);
                    std::string host = (hostEnd != std::string::npos) ?
                        baseUrl.substr(0, hostEnd) : baseUrl;
                    link = host + link;
                }
            } else {
                // Relative path
                size_t lastSlash = baseUrl.find_last_of('/');
                std::string basePath = (lastSlash != std::string::npos) ?
                    baseUrl.substr(0, lastSlash + 1) : baseUrl + "/";
                link = basePath + link;
            }
        }

        links.push_back(link);
        searchStart = match.suffix().first;
    }

    return links;
}

std::string LinkExtractor::getFileExtension(const std::string& filename) {
    size_t dotPos = filename.find_last_of('.');
    if (dotPos != std::string::npos && dotPos < filename.length() - 1) {
        std::string ext = filename.substr(dotPos + 1);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        return ext;
    }
    return "";
}

bool LinkExtractor::shouldIncludeFile(const std::string& extension) {
    if (!filterEnabled || fileTypeFilter.empty()) {
        return true;
    }
    return fileTypeFilter.find(extension) != fileTypeFilter.end();
}

std::vector<LinkInfo> LinkExtractor::extractLinks(const std::string& baseUrl) {
    std::vector<LinkInfo> result;
    availableExtensions.clear();
    totalDirectories = 0;
    totalFiles = 0;

    if (recursive) {
        std::set<std::string> visited;
        extractLinksRecursive(baseUrl, result, visited);
    } else {
        std::string html = downloadPage(baseUrl);
        if (html.empty()) {
            return result;
        }

        std::vector<std::string> links = parseLinks(html, baseUrl);

        for (const auto& link : links) {
            // Extract filename
            size_t lastSlash = link.find_last_of('/');
            if (lastSlash == std::string::npos) {
                continue;
            }

            std::string filename = link.substr(lastSlash + 1);
            if (filename.empty() || filename == "..") {
                continue;
            }

            // Get extension
            std::string extension = getFileExtension(filename);
            if (!extension.empty()) {
                availableExtensions.insert(extension);
            }

            // Check if should include based on filter
            if (!shouldIncludeFile(extension)) {
                continue;
            }

            LinkInfo info;
            info.url = link;
            info.filename = filename;
            info.extension = extension;

            result.push_back(info);
            totalFiles++;
        }
    }

    return result;
}

void LinkExtractor::extractLinksRecursive(const std::string& url, std::vector<LinkInfo>& results, std::set<std::string>& visited) {
    // Avoid visiting the same URL twice
    if (visited.find(url) != visited.end()) {
        return;
    }
    visited.insert(url);

    std::string html = downloadPage(url);
    if (html.empty()) {
        return;
    }

    std::vector<std::string> links = parseLinks(html, url);

    for (const auto& link : links) {
        // Check if it's a directory first (before extracting filename)
        if (isDirectory(link)) {
            totalDirectories++;
            // Call progress callback
            if (progressCallback) {
                progressCallback(totalDirectories, totalFiles);
            }
            // Recursively extract from subdirectory
            extractLinksRecursive(link, results, visited);
            continue;
        }

        // Extract filename for files
        size_t lastSlash = link.find_last_of('/');
        if (lastSlash == std::string::npos) {
            continue;
        }

        std::string filename = link.substr(lastSlash + 1);
        if (filename.empty() || filename == ".." || filename == ".") {
            continue;
        }

        // Skip common non-downloadable files
        std::string lowerFilename = filename;
        std::transform(lowerFilename.begin(), lowerFilename.end(), lowerFilename.begin(), ::tolower);

        const char* skipFiles[] = {
            "robots.txt", "index.html", "index.htm", ".htaccess",
            "favicon.ico", "sitemap.xml", "readme.txt", "readme.md"
        };

        bool shouldSkip = false;
        for (const char* skip : skipFiles) {
            if (lowerFilename == skip) {
                shouldSkip = true;
                break;
            }
        }

        if (shouldSkip) {
            continue;
        }

        // Process file (already confirmed not a directory)
        std::string extension = getFileExtension(filename);
        if (!extension.empty()) {
            availableExtensions.insert(extension);
        }

        // Check if should include based on filter
        if (!shouldIncludeFile(extension)) {
            continue;
        }

        LinkInfo info;
        info.url = link;
        info.filename = filename;
        info.extension = extension;

        results.push_back(info);
        totalFiles++;

        // Call link callback for real-time display
        if (linkCallback) {
            linkCallback(info);
        }

        // Call progress callback
        if (progressCallback) {
            progressCallback(totalDirectories, totalFiles);
        }
    }
}

bool LinkExtractor::isDirectory(const std::string& url) {
    // Directories typically end with /
    if (!url.empty() && url.back() == '/') {
        return true;
    }

    // Extract the last part after the last slash
    size_t lastSlash = url.find_last_of('/');
    if (lastSlash != std::string::npos) {
        std::string lastPart = url.substr(lastSlash + 1);

        // Decode URL-encoded characters to check for file extension
        // Common file extensions that indicate it's a file, not a directory
        std::string lowerPart = lastPart;
        std::transform(lowerPart.begin(), lowerPart.end(), lowerPart.begin(), ::tolower);

        // Skip common non-downloadable files
        const char* skipFiles[] = {
            "robots.txt", "index.html", "index.htm", ".htaccess",
            "favicon.ico", "sitemap.xml", "readme.txt", "readme.md"
        };

        for (const char* skip : skipFiles) {
            if (lowerPart == skip) {
                return false; // Skip this file (treat as non-file)
            }
        }

        // Check for common archive and file extensions
        const char* fileExtensions[] = {
            ".7z", ".zip", ".rar", ".tar", ".gz", ".bz2", ".xz",
            ".mp3", ".wav", ".ogg", ".flac", ".m4a", ".aac", ".wma",
            ".txt", ".pdf", ".doc", ".docx",
            ".jpg", ".jpeg", ".png", ".gif", ".bmp", ".webp",
            ".exe", ".dll", ".so", ".bin",
            ".gbs", ".nsf", ".spc", ".vgm", ".gym", ".sid", ".psf",
            ".mid", ".midi", ".mod", ".xm", ".it", ".s3m"
        };

        for (const char* ext : fileExtensions) {
            if (lowerPart.find(ext) != std::string::npos) {
                return false; // It's a file
            }
        }

        // If no dot in the last part, it's likely a directory
        if (lastPart.find('.') == std::string::npos) {
            return true;
        }
    }

    return false;
}
