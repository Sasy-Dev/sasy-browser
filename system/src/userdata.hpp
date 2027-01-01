#pragma once

#include "db.hpp"
#include <glib.h>
#include <string>
#include <vector>

struct BookmarkEntry {
    std::string url;
    std::string title;
    gint64 created_at = 0;
};

struct HistoryEntry {
    std::string url;
    std::string title;
    gint64 visited_at = 0;
    int visits = 1;
};

struct UserData {
    AppDatabase* db = nullptr;
    std::string bookmarks_path;
    std::string history_path;
    std::vector<BookmarkEntry> bookmarks;
    std::vector<HistoryEntry> history;
};

void load_user_data(UserData& data, AppDatabase& db);
void save_bookmarks(const UserData& data);
void save_history(const UserData& data);

bool is_bookmarked(const UserData& data, const std::string& url);
void add_or_update_bookmark(UserData& data, const std::string& url, const std::string& title);
bool remove_bookmark(UserData& data, const std::string& url);
bool toggle_bookmark(UserData& data, const std::string& url, const std::string& title);
void clear_bookmarks(UserData& data);
std::vector<BookmarkEntry> search_bookmarks(const UserData& data, const std::string& query);

void record_history(UserData& data, const std::string& url, const std::string& title);
bool remove_history_entry(UserData& data, const std::string& url);
void clear_history(UserData& data);
std::vector<HistoryEntry> search_history(const UserData& data, const std::string& query);

std::string format_timestamp(gint64 epoch_sec);
