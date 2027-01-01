#pragma once

#include "db.hpp"
#include <glib.h>
#include <string>
#include <vector>

struct SearchEntry {
    std::string url;
    std::string title;
    std::string snippet;
    std::string keywords;
    int visits = 0;
    gint64 last_seen = 0;
};

struct SearchResult {
    SearchEntry entry;
    int score = 0;
};

struct SearchIndex {
    AppDatabase* db = nullptr;
    std::string file_path;
    std::vector<SearchEntry> entries;
};

void load_search_index(SearchIndex& index, AppDatabase& db);
void save_search_index(const SearchIndex& index);

void upsert_search_entry(SearchIndex& index,
                         const std::string& url,
                         const std::string& title,
                         const std::string& snippet,
                         const std::string& keywords = "",
                         bool increment_visits = true);

bool remove_search_entry(SearchIndex& index, const std::string& url);
void clear_search_index(SearchIndex& index);

std::vector<SearchResult> run_search(const SearchIndex& index, const std::string& query);
