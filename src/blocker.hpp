#pragma once

#include <webkit2/webkit2.h>
#include <functional>

struct ContentFilters {
    WebKitUserContentFilterStore* store = nullptr;
    WebKitUserContentFilter* adblock = nullptr;
    WebKitUserContentFilter* lite = nullptr;
    std::function<void()> on_ready;
};

void init_content_filters(ContentFilters& filters, std::function<void()> on_ready);
void free_content_filters(ContentFilters& filters);
void apply_content_filters(const ContentFilters& filters,
                           WebKitUserContentManager* ucm,
                           bool enable_adblock,
                           bool enable_lite);
