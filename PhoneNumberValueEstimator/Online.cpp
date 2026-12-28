#include "Online.h"
#include <windows.h>
#include <winhttp.h>
#include <future>
#include <memory>
#include <regex>

#pragma comment(lib, "winhttp.lib")

namespace {
using std::wstring, std::wstring_view, std::string, std::string_view;
using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;

struct Server { const wchar_t* host; const wchar_t* root; };
constexpr Server servers[] = {
    {L"gitee.com", L"/mirrors/libphonenumber/raw/master/resources/"},
    {L"cdn.jsdelivr.net", L"/gh/google/libphonenumber@master/resources/"},
    {L"raw.githubusercontent.com", L"/google/libphonenumber/master/resources/"}
};

string fetch(const Server& server, const wchar_t* file) {
    Handle session(WinHttpOpen(L"PhoneNumberValueEstimator/2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        nullptr, nullptr, 0), WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 1400, 1600, 1600, 2500)) return {};
    Handle connection(WinHttpConnect(session.get(), server.host, INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!connection) return {};
    auto path = wstring(server.root) + file;
    Handle request(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr,
        nullptr, nullptr, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    if (!request) return {};
    DWORD compression = WINHTTP_DECOMPRESSION_FLAG_GZIP | WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
    WinHttpSetOption(request.get(), WINHTTP_OPTION_DECOMPRESSION, &compression, sizeof(compression));
    if (!WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) return {};
    DWORD status = 0, size = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        nullptr, &status, &size, nullptr) || status != 200) return {};
    string body;
    char buffer[16384];
    DWORD count;
    while (WinHttpReadData(request.get(), buffer, sizeof(buffer), &count)) {
        if (!count) return body;
        if (body.size() + count > cache::maxSize) break;
        body.append(buffer, count);
    }
    return {};
}

wstring decode(string_view text) {
    wstring value(text.size(), 0);
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
        static_cast<int>(text.size()), value.data(), static_cast<int>(value.size()));
    value.resize(n);
    return value;
}

OnlineData::Table parsePrefixes(string_view body) {
    OnlineData::Table table;
    while (!body.empty()) {
        auto line = body.substr(0, body.find('\n'));
        body.remove_prefix(line.size() + (line.size() < body.size()));
        if (!line.starts_with("861") || line.size() < 6 || line[3] < '3') continue;
        if (line.ends_with('\r')) line.remove_suffix(1);
        auto split = line.find('|');
        if (split < 4 || split > 9 || line.size() > 120) continue;
        auto key = line.substr(2, split-2);
        if (key.find_first_not_of("0123456789") != string_view::npos) continue;
        auto name = decode(line.substr(split+1));
        if (!name.empty() && name.size() <= 30) table.emplace(decode(key), std::move(name));
    }
    return table;
}

// Only extract mobile patterns for known regions. Never process XML entities or DTDs.
string_view between(string_view text, string_view start, string_view end) {
    auto first = text.find(start);
    if (first == string_view::npos) return {};
    text.remove_prefix(first + start.size());
    auto last = text.find(end);
    return last == string_view::npos ? string_view{} : text.substr(0, last);
}

// Accept only bounded digit repetitions and shallow, non-capturing groups.
bool supported(string_view pattern) {
    if (pattern.empty() || pattern.size() > 2048 ||
        pattern.find_first_not_of("0123456789[]\\d{}()?:|-,") != string_view::npos) return false;
    int depth = 0;
    for (size_t i = 0; i < pattern.size(); ++i) {
        auto rest = pattern.substr(i);
        if (rest.front() == '(' && (!rest.starts_with("(?:") || ++depth > 16)) return false;
        if (rest.front() == ')' && --depth < 0) return false;
        if (rest.front() == '?' && (!i || pattern[i-1] != '(')) return false;
        if (rest.front() == '\\' && !rest.starts_with("\\d")) return false;
        if (rest.front() == '{') {
            if (i < 2 || pattern.substr(i-2, 2) != "\\d") return false;
            static const std::regex repeat(R"(\{([1-9]|1[0-5])(,([1-9]|1[0-5]))?\})");
            if (!std::regex_search(rest.begin(), rest.end(), repeat, std::regex_constants::match_continuous))
                return false;
        }
    }
    return depth == 0;
}

OnlineData::Table parseRules(string_view body) {
    OnlineData::Table table;
    if (body.find("</phoneNumberMetadata>") == string_view::npos) return table;
    for (const auto& r : regions()) {
        auto tag = "<territory id=\"" + string{static_cast<char>(r.id[0]), static_cast<char>(r.id[1])} + "\"";
        auto territory = between(body, tag, "</territory>");
        auto mobile = between(territory, "<mobile>", "</mobile>");
        auto raw = between(mobile, "<nationalNumberPattern>", "</nationalNumberPattern>");
        if (raw.empty() || raw.size() > 32768) continue;
        string pattern(raw);
        std::erase_if(pattern, [](char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\t'; });
        if (!supported(pattern)) continue;
        auto rule = decode(pattern);
        try {
            auto example = decode(between(mobile, "<exampleNumber>", "</exampleNumber>"));
            if (example.size() >= 5 && example.size() <= 15 && std::regex_match(example, std::wregex(rule)))
                table.emplace(r.id, std::move(rule));
        } catch (const std::regex_error&) { /* Unsupported syntax uses the embedded pattern. */ }
    }
    return table;
}

struct Dataset {
    const wchar_t* remote;
    const wchar_t* filename;
    size_t minimum;
    OnlineData::Table (*parse)(string_view);
};

struct Loaded {
    OnlineData::Table table;
    bool downloaded = false;
    bool due = false;
};

Loaded load(const cache::Path& folder, const Dataset& dataset, bool allowNetwork) {
    const auto file = folder.empty() ? cache::Path{} : folder / dataset.filename;
    auto old = dataset.parse(cache::read(file));
    if (old.size() < dataset.minimum) old.clear();
    if (!old.empty() && cache::fresh(file)) return {std::move(old)};
    if (allowNetwork) {
        for (auto server : servers) {
            auto body = fetch(server, dataset.remote);
            auto table = dataset.parse(body);
            if (table.size() < dataset.minimum) continue;
            cache::replace(file, body);
            return {std::move(table), true};
        }
    }
    return {std::move(old), false, true};
}

wstring longest(const OnlineData::Table& table, const wstring& n) {
    for (size_t length = 7; length >= 2; --length) {
        auto found = table.find(n.substr(0, length));
        if (found != table.end()) return found->second;
    }
    return {};
}
} // namespace

OnlineData loadData(const cache::Path& folder, bool allowNetwork) {
    constexpr Dataset rules{L"PhoneNumberMetadata.xml", L"rules.xml", 30, parseRules};
    constexpr Dataset cities{L"geocoding/zh/86.txt", L"cities.txt", 100000, parsePrefixes};
    constexpr Dataset carriers{L"carrier/zh/86.txt", L"carriers.txt", 40, parsePrefixes};
    auto geo = std::async(std::launch::async, load, folder, cities, allowNetwork);
    auto tel = std::async(std::launch::async, load, folder, carriers, allowNetwork);
    OnlineData data;
    auto collect = [&](Loaded part, OnlineData::Table& target) {
        data.cached |= !part.downloaded && !part.table.empty();
        data.downloaded |= part.downloaded;
        data.needsRefresh |= part.due;
        target = std::move(part.table);
    };
    collect(load(folder, rules, allowNetwork), data.rules);
    collect(geo.get(), data.cities);
    collect(tel.get(), data.carriers);
    return data;
}

Result lookup(const OnlineData& data, Region region, std::wstring_view input,
              std::wstring& place, std::wstring& source) {
    auto rule = data.rules.find(std::wstring(region.id));
    bool remote = false, local = false;
    Result result;
    if (rule != data.rules.end()) {
        auto online = region;
        online.pattern = rule->second;
        try {
            result = estimate(online, input);
            remote = result.error.empty();
        } catch (const std::regex_error&) {}
    }
    if (!remote) {
        result = estimate(region, input);
        local = true;
    }
    if (result.error.empty()) {
        if (region.id == L"CN") {
            auto city = longest(data.cities, result.number);
            auto carrier = longest(data.carriers, result.number);
            remote |= !city.empty() || !carrier.empty();
            local |= city.empty() || carrier.empty();
            place = chinaLocation(result.number, city, carrier);
        } else place = location(region, result.number);
    }
    if (!remote) source = L"本地数据";
    else if (data.cached && !data.downloaded) source = local ? L"缓存 + 本地" : L"缓存数据";
    else if (data.cached) source = local ? L"混合数据" : L"在线 + 缓存";
    else source = local ? L"在线 + 本地" : L"在线数据";
    return result;
}
