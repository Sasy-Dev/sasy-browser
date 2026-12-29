#include "browser.hpp"
#include <cstdlib>

int main(int argc, char* argv[]) {
    g_set_prgname("sasy-browser");
    BrowserApp app;
    load_config(app.config, app.config_path);
    if (app.config.low_ram_jit) {
        setenv("JSC_useJIT", "0", 0);
        setenv("JSC_useFTLJIT", "false", 0);
        setenv("JSC_useDFGJIT", "false", 0);
        setenv("JSC_useBaselineJIT", "false", 0);
    }
    gtk_init(&argc, &argv);
    db_open(app.db);
    load_search_index(app.search_index, app.db);
    load_user_data(app.user_data, app.db);
    init_password_store(app.db);
    init_site_prefs(app.db);
    init_ext_storage(app.db);
    init_session_table(app.db);
    init_download_manager(app.downloads, app.db, [&app](int) { update_dl_button(&app); });
    build_browser_window(&app);
    gtk_widget_show_all(app.window);
    bool inc = false; std::string url;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--incognito") inc = true; else url = a;
    }
    if (!url.empty()) create_tab(&app, url, nullptr, inc);
    else if (app.config.restore_session && !inc && !load_saved_session(app.db).empty()) restore_session_state(&app);
    else create_tab(&app, app.config.home_url, nullptr, inc);
    gtk_main();
    cleanup_browser_app(&app);
    return 0;
}
