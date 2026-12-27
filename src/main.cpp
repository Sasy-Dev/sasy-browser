#include "browser.hpp"
#include "config.hpp"
#include "db.hpp"
#include "downloads.hpp"
#include "local_ai.hpp"
#include "passwords.hpp"
#include "search.hpp"
#include "site_prefs.hpp"
#include "userdata.hpp"

int main(int argc, char* argv[]) {
    g_set_prgname("sasy-browser");
    gtk_init(&argc, &argv);

    BrowserApp app;
    db_open(app.db);
    load_config(app.config, app.config_path);
    load_search_index(app.search_index, app.db);
    load_user_data(app.user_data, app.db);
    init_password_store(app.db);
    init_site_prefs(app.db);
    init_local_ai(app.db);
    init_ext_storage(app.db);
    init_download_manager(app.downloads, app.db, [&app](int) {
        update_dl_button(&app);
    });

    build_browser_window(&app);
    gtk_widget_show_all(app.window);

    bool start_incognito = false;
    std::string start_url = app.config.home_url;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--incognito") start_incognito = true;
        else start_url = arg;
    }
    create_tab(&app, start_url, nullptr, start_incognito);

    gtk_main();
    cleanup_browser_app(&app);
    return 0;
}
