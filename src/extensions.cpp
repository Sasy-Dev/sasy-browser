#include "extensions.hpp"
#include "config.hpp"
#include "utils.hpp"

#include <glib.h>
#include <algorithm>
#include <cstdio>

static bool is_safe_ext_name(const std::string& name) {
    if (name.empty() || name.find('/') != std::string::npos ||
        name.find('\\') != std::string::npos || name.find("..") != std::string::npos) {
        return false;
    }
    return true;
}

static bool ends_with(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string get_extensions_dir() {
    std::string dir = get_config_dir() + "/extensions";
    g_mkdir_with_parents(dir.c_str(), 0700);
    return dir;
}

std::vector<ExtensionEntry> list_extensions() {
    std::vector<ExtensionEntry> out;
    std::string dir_path = get_extensions_dir();
    GDir* dir = g_dir_open(dir_path.c_str(), 0, nullptr);
    if (!dir) return out;
    const gchar* name = nullptr;
    while ((name = g_dir_read_name(dir)) != nullptr) {
        std::string f = name;
        if (ends_with(f, ".js")) out.push_back({f, "js", true});
        else if (ends_with(f, ".css")) out.push_back({f, "css", true});
        else if (ends_with(f, ".js.disabled")) out.push_back({f, "js", false});
        else if (ends_with(f, ".css.disabled")) out.push_back({f, "css", false});
    }
    g_dir_close(dir);
    std::sort(out.begin(), out.end(), [](const ExtensionEntry& a, const ExtensionEntry& b) {
        return a.filename < b.filename;
    });
    return out;
}

bool save_extension_file(const std::string& raw_name, const std::string& content) {
    std::string name = trim(raw_name);
    if (!is_safe_ext_name(name) || (!ends_with(name, ".js") && !ends_with(name, ".css"))) return false;
    std::string full = get_extensions_dir() + "/" + name;
    return g_file_set_contents(full.c_str(), content.c_str(), static_cast<gssize>(content.size()), nullptr) != FALSE;
}

bool toggle_extension_file(const std::string& filename) {
    if (!is_safe_ext_name(filename)) return false;
    std::string dir = get_extensions_dir();
    std::string src = dir + "/" + filename;
    std::string dst;
    if (ends_with(filename, ".disabled")) dst = dir + "/" + filename.substr(0, filename.size() - 9);
    else if (ends_with(filename, ".js") || ends_with(filename, ".css")) dst = src + ".disabled";
    else return false;
    return std::rename(src.c_str(), dst.c_str()) == 0;
}

bool delete_extension_file(const std::string& filename) {
    if (!is_safe_ext_name(filename)) return false;
    std::string full = get_extensions_dir() + "/" + filename;
    return std::remove(full.c_str()) == 0;
}

void inject_enabled_extensions(WebKitUserContentManager* ucm) {
    if (!ucm) return;
    static const gchar* const kExt[] = { "http://*/*", "https://*/*", nullptr };
    std::string dir = get_extensions_dir();
    for (const auto& ext : list_extensions()) {
        if (!ext.enabled) continue;
        std::string full = dir + "/" + ext.filename;
        gchar* contents = nullptr;
        gsize len = 0;
        if (!g_file_get_contents(full.c_str(), &contents, &len, nullptr)) continue;
        if (len > 0) {
            if (ext.type == "css") {
                WebKitUserStyleSheet* ss = webkit_user_style_sheet_new(
                    contents, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_STYLE_LEVEL_USER, kExt, nullptr);
                webkit_user_content_manager_add_style_sheet(ucm, ss);
                webkit_user_style_sheet_unref(ss);
            } else {
                WebKitUserScript* sc = webkit_user_script_new(
                    contents, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END, kExt, nullptr);
                webkit_user_content_manager_add_script(ucm, sc);
                webkit_user_script_unref(sc);
            }
        }
        g_free(contents);
    }
}
