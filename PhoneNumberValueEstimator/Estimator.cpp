#include "Estimator.h"
#include <algorithm>
#include <cmath>
#include <regex>

using std::wstring, std::wstring_view, std::to_wstring;

std::span<const Region> regions() {
    static constexpr Region data[] = {
#include "Regions.inc"
    };
    return data;
}

static wstring normalize(const Region& region, wstring_view input, wstring& digits) {
    bool international = false;
    for (auto ch : input) {
        if (ch >= L'！' && ch <= L'～') ch -= 0xfee0;
        if (ch >= L'0' && ch <= L'9') digits += ch;
        else if (ch == L'+' && digits.empty() && !international) international = true;
        else if (wstring_view(L" -().\t\u00a0\u202f\u3000").find(ch) == wstring_view::npos)
            return L"请只输入一个号码，可使用空格、括号或短横线。";
    }
    if (digits.empty()) return L"请输入手机号码。";
    if (!international && digits.starts_with(L"00")) {
        digits.erase(0, 2);
        international = true;
    }
    if (international) {
        auto code = region.code.substr(1);
        if (!digits.starts_with(code)) return L"国际区号与所选地区不符，请检查地区。";
        digits.erase(0, code.size());
    }
    auto hint = L"请检查号码长度和号段，区号后应为 " + wstring(region.lengths) + L" 位。";
    if (digits.size() < 5 || digits.size() > 15) return hint;
    const std::wregex rule(region.pattern.begin(), region.pattern.end());
    if (digits.size() >= 5 && std::regex_match(digits, rule)) return {};
    // Only remove a domestic dialing prefix if the full input did not match.
    if (!international && region.id != L"CN" && !region.trunk.empty() && digits.starts_with(region.trunk)) {
        digits.erase(0, region.trunk.size());
        if (digits.size() >= 5 && std::regex_match(digits, rule)) return {};
    }
    return hint;
}

Result estimate(const Region& region, wstring_view input) {
    Result result;
    auto& n = result.number;
    result.error = normalize(region, input, n);
    if (!result.error.empty()) return result;

    int repeat = 1, rising = 1, longestRepeat = 1, longestRise = 1;
    for (size_t i = 1; i < n.size(); ++i) {
        repeat = n[i] == n[i-1] ? repeat + 1 : 1;
        rising = n[i] == n[i-1] + 1 ? rising + 1 : 1;
        longestRepeat = std::max(longestRepeat, repeat);
        longestRise = std::max(longestRise, rising);
    }
    int points = 0;
    auto add = [&](int value, const wstring& label) {
        points += value;
        if (!result.reasons.empty()) result.reasons += L"  ·  ";
        result.reasons += label;
    };
    if (longestRepeat >= 3)
        add(longestRepeat == 3 ? 100 : longestRepeat == 4 ? 800 : longestRepeat == 5 ? 3000 : 15000,
            to_wstring(longestRepeat) + L" 位重复");
    if (longestRise >= 4)
        add(longestRise == 4 ? 250 : longestRise == 5 ? 1000 : 5000, to_wstring(longestRise) + L" 位递增");

    const auto tail = n.substr(n.size() - 4);
    if (tail[0] == tail[1] && tail[2] == tail[3] && tail[0] != tail[2]) add(150, L"尾号 AABB");
    if (tail[0] == tail[2] && tail[1] == tail[3] && tail[0] != tail[1]) add(120, L"尾号 ABAB");

    auto id = region.id;
    if (!points) result.reasons = L"未命中重复、递增或特殊尾号规则";
    else if (id == L"CN" || id == L"HK" || id == L"MO" || id == L"TW") {
        int adjustment = 0;
        for (auto c : n) adjustment += c == L'8' ? 15 : c == L'6' ? 8 : c == L'4' ? -5 : 0;
        if (adjustment) add(adjustment, L"数字偏好 " + wstring(adjustment > 0 ? L"+" : L"") + to_wstring(adjustment));
    }
    int scale = id == L"JP" ? 150 : id == L"KR" ? 1300 : id == L"ID" ? 15000 : id == L"VN" ? 25000 : 1;
    auto amount = to_wstring(std::llround(points * region.rate * scale));
    for (size_t i = amount.size(); i > 3; i -= 3) amount.insert(i - 3, L",");
    result.price = wstring(region.currency) + L" " + amount;
    return result;
}
