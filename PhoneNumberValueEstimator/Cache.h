#pragma once
#include <filesystem>
#include <string>

namespace cache {
using Path = std::filesystem::path;
constexpr size_t maxSize = 6 * 1024 * 1024;

Path directory();
bool fresh(const Path& file);
std::string read(const Path& file);
bool replace(const Path& file, const std::string& body);
}
