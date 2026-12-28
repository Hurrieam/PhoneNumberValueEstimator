#pragma once
#include <string>
#include <string_view>
#include <span>

struct Region {
    std::wstring_view id, name, code, trunk;
    double rate;
    std::wstring_view currency, lengths, pattern, example;
};

struct Result {
    std::wstring error, number, price, reasons;
};

std::span<const Region> regions();
Result estimate(const Region& region, std::wstring_view input);
std::wstring location(const Region& region, const std::wstring& number);
std::wstring chinaLocation(const std::wstring& number, std::wstring place, std::wstring carrier);
