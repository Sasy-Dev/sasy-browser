#include "db.hpp"
#pragma once

#include <webkit2/webkit2.h>
#include <functional>
#include <string>

struct ContentFilters {
    WebKitUserContentFilterStore* store = nullptr;
    WebKitUserContentFilter* adblock = nullptr;
    WebKitUserContentFilter* easylist = nullptr;
    WebKitUserContentFilter* lite = nullptr;
    std::function<void()> on_ready;
    size_t easylist_rule_count = 0;
};

void init_content_filters(ContentFilters& filters, std::function<void()> on_ready);
void free_content_filters(ContentFilters& filters);
void apply_content_filters(const ContentFilters& filters,
                           WebKitUserContentManager* ucm,
                           bool enable_adblock,
                           bool enable_lite);

std::string convert_easylist_to_webkit_json(const std::string& easylist_txt, size_t max_rules = 4000, size_t* out_count = nullptr);
void import_easylist_from_url_async(ContentFilters& filters,
                                    const std::string& url,
                                    std::function<void(bool ok, const std::string& msg)> cb);
void clear_custom_easylist(ContentFilters& filters);
bool is_domain_whitelisted(AppDatabase& db, const std::string& domain);
void set_domain_whitelisted(AppDatabase& db, const std::string& domain, bool whitelisted);
std::vector<std::string> get_adblock_whitelist(AppDatabase& db);
