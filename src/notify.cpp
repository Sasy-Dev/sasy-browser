#include "notify.hpp"
#include <glib.h>

void send_desktop_notification(const std::string& title, const std::string& body) {
    gchar* bin = g_find_program_in_path("notify-send");
    if (!bin) return;
    char* argv[] = {
        bin,
        const_cast<char*>("--app-name=Sasy-Browser"),
        const_cast<char*>(title.c_str()),
        const_cast<char*>(body.c_str()),
        nullptr
    };
    g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
    g_free(bin);
}
