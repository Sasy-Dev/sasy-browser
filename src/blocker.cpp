#include "blocker.hpp"
#include "config.hpp"

#include <cstring>

static const char* kAdblockRulesJson = R"JSON([
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?doubleclick\\.net/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?googlesyndication\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?googleadservices\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?google-analytics\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?googletagmanager\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?googletagservices\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?adservice\\.google\\."},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?connect\\.facebook\\.net/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?analytics\\.tiktok\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?taboola\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?outbrain\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?criteo\\.(com|net)/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?hotjar\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?scorecardresearch\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?amazon-adsystem\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?adnxs\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?pubmatic\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?rubiconproject\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?openx\\.net/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?popads\\.net/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?sentry\\.io/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?mixpanel\\.com/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?segment\\.io/"},"action":{"type":"block"}},
  {"trigger":{"url-filter":"^https?://([^/]+\\.)?amplitude\\.com/"},"action":{"type":"block"}}
])JSON";

static const char* kLiteRulesJson = R"JSON([
  {
    "trigger": {
      "url-filter": "^https?://",
      "resource-type": ["image", "font", "media", "script"]
    },
    "action": { "type": "block" }
  }
])JSON";

static void on_adblock_saved(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* filters = static_cast<ContentFilters*>(user_data);
    GError* err = nullptr;
    WebKitUserContentFilter* filter =
        webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    if (err) {
        g_warning("Adblock filter compile failed: %s", err->message);
        g_error_free(err);
        return;
    }
    if (filters->adblock) webkit_user_content_filter_unref(filters->adblock);
    filters->adblock = filter;
    if (filters->on_ready) filters->on_ready();
}

static void on_lite_saved(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* filters = static_cast<ContentFilters*>(user_data);
    GError* err = nullptr;
    WebKitUserContentFilter* filter =
        webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(source), res, &err);
    if (err) {
        g_warning("Lite filter compile failed: %s", err->message);
        g_error_free(err);
        return;
    }
    if (filters->lite) webkit_user_content_filter_unref(filters->lite);
    filters->lite = filter;
    if (filters->on_ready) filters->on_ready();
}

void init_content_filters(ContentFilters& filters, std::function<void()> on_ready) {
    filters.on_ready = std::move(on_ready);
    std::string store_dir = get_config_dir() + "/filters";
    g_mkdir_with_parents(store_dir.c_str(), 0700);
    filters.store = webkit_user_content_filter_store_new(store_dir.c_str());

    GBytes* ad_bytes = g_bytes_new_static(kAdblockRulesJson, std::strlen(kAdblockRulesJson));
    webkit_user_content_filter_store_save(filters.store, "sasy-adblock-v1", ad_bytes, nullptr, on_adblock_saved, &filters);
    g_bytes_unref(ad_bytes);

    GBytes* lite_bytes = g_bytes_new_static(kLiteRulesJson, std::strlen(kLiteRulesJson));
    webkit_user_content_filter_store_save(filters.store, "sasy-lite-v2", lite_bytes, nullptr, on_lite_saved, &filters);
    g_bytes_unref(lite_bytes);
}

void free_content_filters(ContentFilters& filters) {
    if (filters.adblock) { webkit_user_content_filter_unref(filters.adblock); filters.adblock = nullptr; }
    if (filters.lite) { webkit_user_content_filter_unref(filters.lite); filters.lite = nullptr; }
    if (filters.store) { g_object_unref(filters.store); filters.store = nullptr; }
}

void apply_content_filters(const ContentFilters& filters,
                           WebKitUserContentManager* ucm,
                           bool enable_adblock,
                           bool enable_lite) {
    if (!ucm) return;
    webkit_user_content_manager_remove_all_filters(ucm);
    if (enable_adblock && filters.adblock) {
        webkit_user_content_manager_add_filter(ucm, filters.adblock);
    }
    if (enable_lite && filters.lite) {
        webkit_user_content_manager_add_filter(ucm, filters.lite);
    }
}
