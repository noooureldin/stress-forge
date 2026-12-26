#include "stressforge/paths.hpp"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cctype>
#include <cstdlib>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace stressforge {
namespace paths {
namespace {

bool is_separator(char ch) {
    return ch == '/' || ch == '\\';
}

std::string parent(const std::string& path) {
    if (path.empty()) {
        return ".";
    }
    const std::size_t end = path.find_last_not_of("/\\");
    if (end == std::string::npos) {
        return path.substr(0, 1);
    }
    const std::size_t separator = path.find_last_of("/\\", end);
    if (separator == std::string::npos) {
        if (end >= 1 && path[1] == ':') {
            return path.substr(0, 2);
        }
        return ".";
    }
    if (separator == 0) {
        return path.substr(0, 1);
    }
    if (separator == 2 && path.size() >= 3 && path[1] == ':') {
        return path.substr(0, 3);
    }
    return path.substr(0, separator);
}

#ifdef _WIN32
void remove_contents(const std::string& directory) {
    WIN32_FIND_DATAA entry{};
    const std::string pattern = join(directory, "*");
    HANDLE search = FindFirstFileA(pattern.c_str(), &entry);
    if (search == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        const std::string name = entry.cFileName;
        if (name == "." || name == "..") {
            continue;
        }
        const std::string child = join(directory, name);
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            remove_contents(child);
            RemoveDirectoryA(child.c_str());
        } else {
            DeleteFileA(child.c_str());
        }
    } while (FindNextFileA(search, &entry));
    FindClose(search);
}
#else
void remove_contents(const std::string& directory) {
    DIR* stream = opendir(directory.c_str());
    if (!stream) {
        return;
    }
    while (dirent* entry = readdir(stream)) {
        const std::string name = entry->d_name;
        if (name == "." || name == "..") {
            continue;
        }
        const std::string child = join(directory, name);
        struct stat info{};
        if (lstat(child.c_str(), &info) == 0 && S_ISDIR(info.st_mode)) {
            remove_contents(child);
            rmdir(child.c_str());
        } else {
            unlink(child.c_str());
        }
    }
    closedir(stream);
}
#endif

}  // namespace

std::string join(const std::string& left, const std::string& right) {
    if (left.empty()) {
        return right;
    }
    if (right.empty()) {
        return left;
    }
    if (is_separator(left.back())) {
        return left + right;
    }
#ifdef _WIN32
    return left + "\\" + right;
#else
    return left + "/" + right;
#endif
}

std::string filename(const std::string& path) {
    const std::size_t separator = path.find_last_of("/\\");
    return separator == std::string::npos ? path : path.substr(separator + 1);
}

std::string extension(const std::string& path) {
    const std::string name = filename(path);
    const std::size_t dot = name.find_last_of('.');
    if (dot == std::string::npos || dot == 0) {
        return "";
    }
    std::string result = name.substr(dot);
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return result;
}

std::string stem(const std::string& path) {
    const std::string name = filename(path);
    const std::string suffix = extension(path);
    return suffix.empty() ? name : name.substr(0, name.size() - suffix.size());
}

std::string absolute(const std::string& path) {
#ifdef _WIN32
    const DWORD needed = GetFullPathNameA(path.c_str(), 0, nullptr, nullptr);
    if (needed == 0) {
        throw std::runtime_error("cannot resolve path: " + path);
    }
    std::string result(static_cast<std::size_t>(needed), '\0');
    const DWORD written =
        GetFullPathNameA(path.c_str(), needed, &result[0], nullptr);
    if (written == 0 || written >= needed) {
        throw std::runtime_error("cannot resolve path: " + path);
    }
    result.resize(written);
    return result;
#else
    char resolved[PATH_MAX];
    if (realpath(path.c_str(), resolved)) {
        return resolved;
    }
    char working_directory[PATH_MAX];
    if (!getcwd(working_directory, sizeof(working_directory))) {
        throw std::runtime_error("cannot resolve path: " + path);
    }
    if (!path.empty() && path[0] == '/') {
        return path;
    }
    return join(working_directory, path);
#endif
}

bool exists(const std::string& path) {
#ifdef _WIN32
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat info{};
    return stat(path.c_str(), &info) == 0;
#endif
}

bool is_directory(const std::string& path) {
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat info{};
    return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
#endif
}

void create_directories(const std::string& path) {
    if (path.empty() || is_directory(path)) {
        return;
    }
    if (exists(path)) {
        throw std::runtime_error("path exists but is not a directory: " + path);
    }
    const std::string parent_path = parent(path);
    if (parent_path != path && parent_path != ".") {
        create_directories(parent_path);
    }
#ifdef _WIN32
    if (!CreateDirectoryA(path.c_str(), nullptr) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        throw std::runtime_error("cannot create directory: " + path);
    }
#else
    if (mkdir(path.c_str(), 0755) != 0 && errno != EEXIST) {
        throw std::runtime_error("cannot create directory: " + path);
    }
#endif
    if (!is_directory(path)) {
        throw std::runtime_error("cannot create directory: " + path);
    }
}

std::vector<std::string> files_with_extension(const std::string& directory,
                                              const std::string& suffix) {
    std::vector<std::string> files;
    std::string normalized_suffix = suffix;
    std::transform(normalized_suffix.begin(), normalized_suffix.end(), normalized_suffix.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
#ifdef _WIN32
    WIN32_FIND_DATAA entry{};
    const std::string pattern = join(directory, "*");
    HANDLE search = FindFirstFileA(pattern.c_str(), &entry);
    if (search == INVALID_HANDLE_VALUE) {
        return files;
    }
    do {
        if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 &&
            extension(entry.cFileName) == normalized_suffix) {
            files.push_back(join(directory, entry.cFileName));
        }
    } while (FindNextFileA(search, &entry));
    FindClose(search);
#else
    DIR* stream = opendir(directory.c_str());
    if (!stream) {
        return files;
    }
    while (dirent* entry = readdir(stream)) {
        const std::string name = entry->d_name;
        if (extension(name) == normalized_suffix) {
            const std::string path = join(directory, name);
            struct stat info{};
            if (stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode)) {
                files.push_back(path);
            }
        }
    }
    closedir(stream);
#endif
    return files;
}

std::string make_temp_directory() {
#ifdef _WIN32
    char temp_path[MAX_PATH + 1]{};
    const DWORD length = GetTempPathA(MAX_PATH, temp_path);
    if (length == 0 || length > MAX_PATH) {
        throw std::runtime_error("cannot locate the Windows temporary directory");
    }
    static std::atomic<unsigned long> counter{0};
    for (int attempt = 0; attempt < 100; ++attempt) {
        const std::string candidate =
            join(temp_path, "stressforge-" + std::to_string(GetCurrentProcessId()) +
                                "-" + std::to_string(counter.fetch_add(1) + 1));
        if (CreateDirectoryA(candidate.c_str(), nullptr)) {
            return candidate;
        }
    }
    throw std::runtime_error("cannot create a temporary directory");
#else
    const char* configured = std::getenv("TMPDIR");
    std::string pattern = join(configured && *configured ? configured : "/tmp",
                               "stressforge-XXXXXX");
    std::vector<char> writable(pattern.begin(), pattern.end());
    writable.push_back('\0');
    char* created = mkdtemp(writable.data());
    if (!created) {
        throw std::runtime_error("cannot create a temporary directory");
    }
    return created;
#endif
}

void remove_tree(const std::string& path) {
    if (!is_directory(path)) {
        return;
    }
    remove_contents(path);
#ifdef _WIN32
    RemoveDirectoryA(path.c_str());
#else
    rmdir(path.c_str());
#endif
}

}  // namespace paths
}  // namespace stressforge
