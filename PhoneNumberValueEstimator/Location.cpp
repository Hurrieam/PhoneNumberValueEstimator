#include "Estimator.h"
#include <windows.h>
#include <algorithm>

using std::wstring, std::wstring_view;

static wstring city(const wstring& number) {
    static constexpr wstring_view names[] = {
#include "Cities.inc"
    };
    auto resource = FindResourceW(nullptr, MAKEINTRESOURCEW(101), RT_RCDATA);
    if (!resource) return {};
    auto data = static_cast<const DWORD*>(LockResource(LoadResource(nullptr, resource)));
    if (!data) return {};
    auto end = data + SizeofResource(nullptr, resource) / sizeof(DWORD);
    // update.ps1 sorts by prefix and packs the city index in the low nine bits.
    for (DWORD key = std::stoul(number.substr(0, 7)); key >= 100; key /= 10) {
        auto it = std::lower_bound(data, end, key << 9);
        if (it != end && (*it >> 9) == key && (*it & 511) < std::size(names))
            return wstring(names[*it & 511]);
    }
    return {};
}

wstring chinaLocation(const wstring& number, wstring place, wstring carrier) {
    if (place.empty()) place = city(number);
    if (place.empty()) place = L"中国大陆";
    if (carrier.empty()) {
        static constexpr std::pair<wstring_view, wstring_view> carriers[] = {
#include "Carriers.inc"
        };
        wstring_view best;
        for (auto [prefix, value] : carriers) {
            if (prefix.size() > best.size() && number.starts_with(prefix)) {
                best = prefix;
                carrier = value;
            }
        }
    }
    if (!carrier.empty()) place += L"  ·  " + carrier + L"号段";
    return place;
}

wstring location(const Region& region, const wstring& number) {
    wstring name(region.name.substr(0, region.name.find(L' ')));
    if (region.id == L"CN") return chinaLocation(number, {}, {});
    if (region.code == L"+1") {
        static constexpr std::pair<wstring_view, wstring_view> areas[] = {
            {L"212", L"纽约"}, {L"718", L"纽约"}, {L"917", L"纽约"},
            {L"213", L"洛杉矶"}, {L"310", L"洛杉矶"}, {L"626", L"洛杉矶"},
            {L"415", L"旧金山湾区"}, {L"650", L"旧金山湾区"}, {L"312", L"芝加哥"},
            {L"416", L"多伦多"}, {L"647", L"多伦多"}, {L"604", L"温哥华"}
        };
        for (auto [prefix, value] : areas)
            if (number.starts_with(prefix)) return name + L"  ·  " + wstring(value);
    }
    return name + L"  " + wstring(region.code);
}
