#pragma once

#include "blocker.hpp"
#include "config.hpp"
#include "downloads.hpp"
#include "passwords.hpp"
#include "search.hpp"
#include "userdata.hpp"
#include <string>
#include <vector>

struct LiveSearchViewState {
    std::string query;
    std::string source;
    std::string next_params;
    std::string error;
    std::vector<SearchEntry> results;
};

std::string parse_internal_route(const std::string& uri);
std::string render_internal_page(const BrowserConfig& config,
                                 const SearchIndex& search_index,
                                 const UserData& user_data,
                                 const DownloadManager& downloads,
                                 const LiveSearchViewState& live_state,
                                 const std::string& config_path,
                                 const std::string& raw_uri,
                                 size_t easylist_rule_count = 0);

