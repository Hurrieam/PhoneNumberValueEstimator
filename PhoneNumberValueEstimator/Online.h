#pragma once
#include "Estimator.h"
#include "Cache.h"
#include <unordered_map>

struct OnlineData {
    using Table = std::unordered_map<std::wstring, std::wstring>;
    Table rules, cities, carriers;
    bool cached = false, downloaded = false, needsRefresh = false;
    bool empty() const { return rules.empty() && cities.empty() && carriers.empty(); }
};

OnlineData loadData(const cache::Path& folder, bool allowNetwork);
Result lookup(const OnlineData& data, Region region, std::wstring_view input,
              std::wstring& place, std::wstring& source);
