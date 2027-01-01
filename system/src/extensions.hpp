#pragma once

#include "db.hpp"
#include <webkit2/webkit2.h>
#include <string>
#include <vector>

struct ExtensionEntry {
    std::string id;
    std::string display_name;
    std::string version;
    std::string type; // "webext", "js", "css"
    bool is_dir = false;
    bool enabled = true;
};

void init_ext_storage(AppDatabase& db);
void ext_storage_set(AppDatabase& db, const std::string& ext_id, const std::string& key, const std::string& val);
void ext_storage_remove(AppDatabase& db, const std::string& ext_id, const std::string& key);
std::string ext_storage_dump_json(AppDatabase& db);

std::string get_extensions_dir();
std::vector<ExtensionEntry> list_extensions();
bool save_extension_file(const std::string& filename, const std::string& content);
bool toggle_extension_entry(const std::string& id);
bool delete_extension_entry(const std::string& id);
void inject_enabled_extensions(WebKitUserContentManager* ucm, AppDatabase& db);
