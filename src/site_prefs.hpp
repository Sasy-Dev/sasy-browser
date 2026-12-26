#pragma once

#include "db.hpp"
#include <string>
#include <vector>

struct SitePermissionRow {
    std::string origin;
    std::string perm_type;
    bool allow = false;
};

void init_site_prefs(AppDatabase& db);

int get_site_zoom(AppDatabase& db, const std::string& url, int fallback_pct = 100);
void set_site_zoom(AppDatabase& db, const std::string& url, int zoom_pct);

// Returns: -1 = ask, 0 = deny, 1 = allow
int get_site_permission(AppDatabase& db, const std::string& origin, const std::string& perm_type);
void set_site_permission(AppDatabase& db, const std::string& origin, const std::string& perm_type, bool allow);
std::vector<SitePermissionRow> list_site_permissions(AppDatabase& db);
void delete_site_permission(AppDatabase& db, const std::string& origin, const std::string& perm_type);
void clear_site_permissions(AppDatabase& db);

double get_scroll_y(AppDatabase& db, const std::string& url);
void set_scroll_y(AppDatabase& db, const std::string& url, double y);
