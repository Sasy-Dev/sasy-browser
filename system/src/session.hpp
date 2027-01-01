#pragma once

#include "db.hpp"
#include <string>
#include <vector>

struct SavedTab {
    int idx = 0;
    std::string url;
    std::string title;
    bool incognito = false;
    bool is_mini = true;
};

void init_session_table(AppDatabase& db);
void save_current_session(AppDatabase& db, const std::vector<SavedTab>& tabs);
std::vector<SavedTab> load_saved_session(AppDatabase& db);
void clear_saved_session(AppDatabase& db);
