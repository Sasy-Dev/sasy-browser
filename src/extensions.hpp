#pragma once

#include <webkit2/webkit2.h>
#include <string>
#include <vector>

struct ExtensionEntry {
    std::string filename;
    std::string type; // "js" or "css"
    bool enabled = true;
};

std::string get_extensions_dir();
std::vector<ExtensionEntry> list_extensions();
bool save_extension_file(const std::string& filename, const std::string& content);
bool toggle_extension_file(const std::string& filename);
bool delete_extension_file(const std::string& filename);
void inject_enabled_extensions(WebKitUserContentManager* ucm);
