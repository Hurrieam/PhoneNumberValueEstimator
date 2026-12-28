#include "../PhoneNumberValueEstimator/Online.h"
#include <cassert>
#include <chrono>
#include <windows.h>
#include <iostream>

const Region& findRegion(std::wstring_view id) {
    for (const auto& r : regions()) if (r.id == id) return r;
    std::abort();
}

void checkCache(bool live) {
    namespace fs = std::filesystem;
    using namespace std::chrono;
    auto folder = fs::temp_directory_path() / (L"estimator-test-" + std::to_wstring(GetCurrentProcessId()));
    assert(fs::create_directory(folder));
    auto file = folder / L"carriers.txt";
    auto now = fs::file_time_type::clock::now();
    assert(loadData(folder, false).needsRefresh);
    assert(cache::replace(file, "original"));
    assert(!cache::replace(file, "") && cache::read(file) == "original");
    assert(loadData(folder, false).empty());
    fs::last_write_time(file, now - days(6));
    assert(cache::fresh(file));
    fs::last_write_time(file, now - days(7));
    assert(!cache::fresh(file));
    fs::last_write_time(file, now + days(1));
    assert(!cache::fresh(file));

    if (live) {
        auto first = loadData(folder, true);
        assert(first.downloaded && !first.needsRefresh && !first.cached);
        auto stamp = fs::last_write_time(folder / L"cities.txt");
        auto restart = loadData(folder, true);
        assert(restart.cached && !restart.downloaded && restart.cities == first.cities);
        fs::last_write_time(file, now - days(8));
        auto old = loadData(folder, false);
        assert(old.needsRefresh && old.carriers == first.carriers);
        auto updated = loadData(folder, true);
        assert(updated.downloaded && updated.cached && !updated.needsRefresh);
        assert(cache::fresh(file) && fs::last_write_time(folder / L"cities.txt") == stamp);
        assert(cache::replace(file, "invalid"));
        auto broken = loadData(folder, false);
        assert(broken.needsRefresh && broken.carriers.empty() && !broken.cities.empty());
        std::cout << "Download, cache reuse and selective refresh passed\n";
    }
    for (auto name : {L"rules.xml", L"cities.txt", L"carriers.txt"}) fs::remove(folder / name);
    fs::remove(folder);
}

int main(int argc, char** argv) {
    checkCache(argc > 1 && std::string_view(argv[1]) == "--live");
    assert(FindResourceW(nullptr, MAKEINTRESOURCEW(102), RT_RCDATA));
    for (const auto& r : regions()) {
        auto local = estimate(r, r.example);
        auto full = estimate(r, std::wstring(r.code) + L" " + std::wstring(r.example));
        assert(local.error.empty() && full.error.empty() && full.price == local.price);
        assert(!estimate(r, L"123").error.empty());
    }
    const auto& cn = findRegion(L"CN");
    auto a = estimate(cn, L"＋８６ 139-0100-8888");
    assert(a.number == L"13901008888" && a.price == L"￥ 860");
    assert(location(cn, a.number) == L"北京市  ·  中国移动号段");
    assert(location(cn, L"19212345678").find(L"中国广电") != std::wstring::npos);
    for (auto bad : {L"", L"15412345678", L"14012345678", L"139010088881", L"139a01008888", L"+1 13901008888"})
        assert(!estimate(cn, bad).error.empty());
    assert(estimate(cn, L"0086 138 2057 9162").price == L"￥ 0");
    assert(estimate(cn, L"13920571122").price == L"￥ 150");
    assert(estimate(cn, L"13920571212").price == L"￥ 120");
    assert(estimate(cn, L"13920571234").price == L"￥ 245");
    assert(estimate(findRegion(L"JP"), L"090-1234-5678").number == L"9012345678");
    assert(estimate(findRegion(L"KE"), L"0112 345 678").error.empty());
    assert(!estimate(findRegion(L"US"), L"+1 416 555 0123").error.empty());
    assert(estimate(findRegion(L"CA"), L"+1 416 555 0123").error.empty());
    OnlineData data;
    std::wstring place, source;
    auto offline = lookup(data, cn, a.number, place, source);
    assert(offline.price == a.price && source == L"本地数据");
    data.cities[L"13901"] = L"在线城市";
    data.cities[L"1390100"] = L"更精确城市";
    data.rules[L"CN"] = LR"(15\d{9})";
    auto partial = lookup(data, cn, a.number, place, source);
    assert(partial.price == a.price && source == L"在线 + 本地");
    assert(place == L"更精确城市  ·  中国移动号段");
    data.rules[L"CN"] = LR"(1\d{10})";
    data.carriers[L"139"] = L"在线运营商";
    assert(lookup(data, cn, L"13901008888", place, source).error.empty());
    assert(source == L"在线数据" && place == L"更精确城市  ·  在线运营商号段");
    assert(lookup(data, cn, L"15412345678", place, source).error.empty());
    std::cout << regions().size() << " regions and regression checks passed\n";
}
