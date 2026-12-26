#pragma once

#include "search.hpp"
#include <functional>
#include <string>
#include <vector>

struct LiveSearchResponse {
    std::vector<SearchEntry> results;
    std::string next_params;
    std::string source;
    std::string error;
};

using LiveSearchCallback = std::function<void(const LiveSearchResponse&)>;

void fetch_live_search_async(const std::string& query,
                             const std::string& next_params,
                             const std::string& searxng_url,
                             LiveSearchCallback callback);
