#include "browser.hpp"
#include "utils.hpp"

static std::string extra_page_shell(const BrowserApp* app, const std::string& title, const std::string& body) {
    bool light = is_light_theme(app->config);
    std::string bg = light ? "#f4f6f9" : "#0b0b0d", card = light ? "#ffffff" : "#16161a";
    std::string s2 = light ? "#eef1f5" : "#212126", bdr = light ? "#d8dde4" : "#2e2e36";
    std::string fg = light ? "#202124" : "#f1f3f4", muted = light ? "#5f6368" : "#9aa0a6";
    std::string acc = light ? "#1a73e8" : "#8ab4f8", acc_fg = light ? "#ffffff" : "#0b0b0d";

    return "<!DOCTYPE html><html><head><meta charset='utf-8'><title>" + html_escape(title) + "</title><style>"
           "body{margin:0;background:" + bg + ";color:" + fg + ";font-family:'DejaVu Sans',system-ui,sans-serif;line-height:1.5}"
           ".top{display:flex;gap:10px;flex-wrap:wrap;padding:12px 22px;background:" + card + ";border-bottom:1px solid " + bdr + "}"
           ".top a{color:" + muted + ";text-decoration:none;font-size:13px;padding:6px 11px;border-radius:999px}"
           ".top a:hover{color:" + fg + ";background:" + s2 + "}"
           ".w{max-width:820px;margin:26px auto;padding:0 20px}"
           ".c{background:" + card + ";border:1px solid " + bdr + ";border-radius:18px;padding:22px;margin-bottom:16px}"
           "input,textarea{width:100%;box-sizing:border-box;padding:10px 14px;border-radius:14px;border:1px solid " + bdr +
           ";background:" + s2 + ";color:" + fg + ";font-size:14px;margin:6px 0 12px}"
           "button{padding:8px 16px;border:none;border-radius:999px;background:" + acc + ";color:" + acc_fg + ";font-weight:600;cursor:pointer;margin-right:6px}"
           "button.sec{background:" + s2 + ";color:" + fg + ";border:1px solid " + bdr + "}"
           ".row{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:10px 0;border-bottom:1px solid " + bdr + "}"
           ".row:last-child{border-bottom:none}.m{color:" + muted + ";font-size:13px}"
           "pre{white-space:pre-wrap;background:" + s2 + ";padding:14px;border-radius:12px;border:1px solid " + bdr + ";font-family:inherit}"
           "code{background:" + s2 + ";padding:2px 6px;border-radius:6px;font-size:12px}</style></head><body>"
           "<div class='top'><a href='sasy://home'>Home</a><a href='sasy://ai'>Local AI</a>"
           "<a href='sasy://extensions'>Extensions</a><a href='sasy://permissions'>Permissions</a>"
           "<a href='sasy://backup'>Backup</a><a href='sasy://settings'>Settings</a></div>"
           "<div class='w'>" + body + "</div>"
           "<script>function send(a,p){var s=['action='+encodeURIComponent(a)];if(p)Object.keys(p).forEach(function(k){"
           "s.push(encodeURIComponent(k)+'='+encodeURIComponent(p[k]));});window.webkit.messageHandlers.sasy.postMessage(s.join('&'));}</script>"
           "</body></html>";
}

std::string render_ai_html(BrowserApp* app) {
    std::string ans;
    if (app->ai_loading) {
        ans = "<div class='c'><p class='m'>Thinking locally with <strong>" + html_escape(app->config.ai_model) + "</strong>...</p></div>";
    } else if (!app->last_ai_error.empty()) {
        ans = "<div class='c'><h3>Local AI Error</h3><p class='m'>" + html_escape(app->last_ai_error) + "</p></div>";
    } else if (!app->last_ai_answer.empty()) {
        ans = "<div class='c'><div class='m'>Prompt: " + html_escape(app->last_ai_prompt) +
              (app->last_ai_cached ? " &middot; <strong>from SQLite cache</strong>" : "") + "</div>"
              "<pre>" + html_escape(app->last_ai_answer) + "</pre></div>";
    }

    std::string body =
        "<div class='c'><h2 style='margin-top:0'>Local AI Assistant</h2>"
        "<p class='m'>Model: <code>" + html_escape(app->config.ai_model) + "</code> &middot; "
        "Endpoint: <code>" + html_escape(app->config.ai_endpoint) + "</code> &middot; "
        "Cached: <strong>" + std::to_string(ai_cache_count(app->db)) + "</strong></p>"
        "<textarea id='ap' rows='3' placeholder='Ask anything or summarize the last visited page...'>" +
        html_escape(app->last_ai_prompt) + "</textarea>"
        "<label style='display:flex;align-items:center;gap:8px;font-size:13px;margin-bottom:12px'>"
        "<input id='ac' type='checkbox' style='width:auto;margin:0'>Include last visited page context</label>"
        "<button onclick=\"send('ai_ask',{prompt:ap.value,ctx:ac.checked?'1':'0'})\">Ask Local AI</button>"
        "<button class='sec' onclick=\"send('ai_clear_cache')\">Clear AI Cache</button></div>" + ans;
    return extra_page_shell(app, "Local AI", body);
}

std::string render_extensions_html(BrowserApp* app) {
    std::string rows;
    auto list = list_extensions();
    if (list.empty()) {
        rows = "<p class='m'>No userscripts, userstyles, or unpacked WebExtensions installed yet.</p>";
    } else {
        for (const auto& e : list) {
            std::string eid = html_escape(e.id), dname = html_escape(e.display_name);
            std::string ver = e.version.empty() ? "" : (" v" + html_escape(e.version));
            rows += "<div class='row'><div><strong>" + dname + "</strong> <span class='m'>(" +
                    e.type + ver + " &middot; " + (e.enabled ? "Enabled" : "Disabled") + ")</span></div>"
                    "<div><button class='sec' data-f='" + eid + "' onclick=\"send('ext_toggle',{name:this.dataset.f})\">" +
                    (e.enabled ? "Disable" : "Enable") + "</button>"
                    "<button class='sec' data-f='" + eid + "' onclick=\"send('ext_delete',{name:this.dataset.f})\">Delete</button></div></div>";
        }
    }
    std::string el_msg = app->last_easylist_msg.empty() ? "" : ("<p class='m'><strong>" + html_escape(app->last_easylist_msg) + "</strong></p>");
    std::string body =
        "<div class='c'><h2 style='margin-top:0'>Extensions &amp; WebExtensions (manifest.json)</h2>"
        "<p class='m'>Drop unpacked WebExtension folders (with <code>manifest.json</code>) or <code>.js</code>/<code>.css</code> scripts into <code>" +
        html_escape(get_extensions_dir()) + "</code>. Supports <code>chrome.storage.local</code>, <code>chrome.tabs.create</code>, and <code>GM_*</code> APIs.</p>" + rows + "</div>"
        "<div class='c'><h3 style='margin-top:0'>EasyList Adblock Filter Importer</h3>"
        "<p class='m'>Compiles standard Adblock Plus / EasyList domain lists into native WebKit rules (active custom rules: <strong>" +
        std::to_string(app->filters.easylist_rule_count) + "</strong>).</p>" + el_msg +
        "<input id='elu' value='https://easylist.to/easylist/easylist.txt' placeholder='https://easylist.to/easylist/easylist.txt'>"
        "<button onclick=\"send('easylist_import',{url:elu.value})\">Import EasyList</button>"
        "<button class='sec' onclick=\"send('easylist_clear')\">Clear Custom List</button></div>"
        "<div class='c'><h3 style='margin-top:0'>Create Userscript / UserStyle</h3>"
        "<input id='en' placeholder='example.js or darkfix.css'>"
        "<textarea id='ec' rows='5' placeholder='// @match https://*/*&#10;// Supports GM_addStyle, GM_setValue, chrome.storage.local'></textarea>"
        "<button onclick=\"send('ext_save',{name:en.value,content:ec.value})\">Save Script</button></div>";
    return extra_page_shell(app, "Extensions", body);
}

std::string render_permissions_html(BrowserApp* app) {
    std::string rows;
    auto list = list_site_permissions(app->db);
    if (list.empty()) rows = "<p class='m'>No saved site permissions yet.</p>";
    else for (const auto& r : list) {
        std::string eo = html_escape(r.origin), ep = html_escape(r.perm_type);
        rows += "<div class='row'><div><strong>" + eo + "</strong> &middot; <span class='m'>" + ep +
                " &middot; " + (r.allow ? "Allowed" : "Denied") + "</span></div>"
                "<button class='sec' data-o='" + eo + "' data-p='" + ep + "' "
                "onclick=\"send('perm_delete',{origin:this.dataset.o,perm:this.dataset.p})\">Remove</button></div>";
    }
    std::string body =
        "<div class='c'><div class='row' style='border:none;padding:0'><h2 style='margin:0'>Site Permissions</h2>"
        "<button class='sec' onclick=\"send('perm_clear')\">Clear All</button></div>"
        "<p class='m'>Saved decisions for geolocation, notifications, camera, and microphone.</p>" + rows + "</div>";
    return extra_page_shell(app, "Site Permissions", body);
}

std::string render_backup_html(BrowserApp* app) {
    std::string def_path = default_backup_path();
    std::string status = app->last_backup_msg.empty() ? "" : "<div class='c'><p>" + html_escape(app->last_backup_msg) + "</p></div>";
    std::string body =
        status + "<div class='c'><h2 style='margin-top:0'>Export / Import Profile Backup</h2>"
        "<p class='m'>Safely backs up <code>sasybrowser.db</code> (online SQLite backup) and <code>config.ini</code> into a <code>.tar.gz</code> archive.</p>"
        "<input id='bp' value='" + html_escape(def_path) + "'>"
        "<button onclick=\"send('backup_export',{path:bp.value})\">Export Backup</button>"
        "<button class='sec' onclick=\"send('backup_import',{path:bp.value})\">Import / Restore</button></div>";
    return extra_page_shell(app, "Profile Backup", body);
}
