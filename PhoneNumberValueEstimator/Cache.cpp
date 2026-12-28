#include "Cache.h"
#include <windows.h>
#include <shlobj.h>
#include <fstream>

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace cache {
namespace fs = std::filesystem;

Path directory() {
    PWSTR root = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &root))) return {};
    Path folder(root);
    CoTaskMemFree(root);
    return folder / L"PhoneNumberValueEstimator" / L"Cache";
}

bool fresh(const Path& file) {
    std::error_code ec;
    auto stamp = fs::last_write_time(file, ec);
    if (ec) return false;
    auto age = fs::file_time_type::clock::now() - stamp;
    return age >= std::chrono::seconds(0) && age < std::chrono::days(7);
}

std::string read(const Path& file) {
    if (file.empty()) return {};
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    const std::streamoff size = input.tellg();
    if (size <= 0 || size > static_cast<std::streamoff>(maxSize)) return {};
    std::string data(static_cast<size_t>(size), '\0');
    input.seekg(0);
    if (!input.read(data.data(), static_cast<std::streamsize>(size))) return {};
    return data;
}

bool replace(const Path& file, const std::string& body) {
    if (file.empty() || body.empty() || body.size() > maxSize) return false;
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    if (ec) return false;
    // Publish only a complete file. Concurrent instances use different temp files.
    wchar_t temp[MAX_PATH];
    if (!GetTempFileNameW(file.parent_path().c_str(), L"pne", 0, temp)) return false;
    std::ofstream out(Path(temp), std::ios::binary);
    out.write(body.data(), static_cast<std::streamsize>(body.size()));
    out.close();
    if (out && MoveFileExW(temp, file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp);
    return false;
}
}
