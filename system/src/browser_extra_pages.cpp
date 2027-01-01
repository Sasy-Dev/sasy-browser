#include <map>
#include "browser.hpp"
#include "utils.hpp"

static std::string parse_info_path(const std::string& uri) {
    if (!starts_with(uri, "info://")) return "/";
    size_t slash = uri.find('/', 7);
    if (slash == std::string::npos) return "/";
    std::string p = uri.substr(slash);
    size_t q = p.find_first_of("?#");
    if (q != std::string::npos) p = p.substr(0, q);
    return p.empty() ? "/" : p;
}

std::string render_info_sasy_page(BrowserApp* app, const std::string& uri) {
    std::string path = parse_info_path(uri);
    bool light = is_light_theme(app->config);
    std::string bg = light ? "#f4f6f9" : "#0b0b0d", card = light ? "#ffffff" : "#16161a";
    std::string s2 = light ? "#eef1f5" : "#212126", bdr = light ? "#d8dde4" : "#2e2e36";
    std::string fg = light ? "#202124" : "#f1f3f4", muted = light ? "#5f6368" : "#9aa0a6";
    std::string acc = light ? "#1a73e8" : "#8ab4f8", acc_fg = light ? "#ffffff" : "#0b0b0d";

    std::string body;
    if (path == "/helps") {
        body =
            "<div class='c'><h2>Settings Guide</h2><p class='m'>Everything inside the <b>Settings</b> menu (<code>⋮</code> or <code>Ctrl+,</code>) explained:</p><div class='grid'>"
            "<div class='box'><b>Search Engine</b><br><span class='m'>Sets your default search provider and home page (Bing, DuckDuckGo, Google, Brave, Startpage, Ecosia).</span></div>"
            "<div class='box'><b>Browser &amp; Search Theme</b><br><span class='m'>Switches between Black (Dark) and White (Light) across the UI, Bing search, and internal pages.</span></div>"
            "<div class='box'><b>Mini Mode (No-JS / Light)</b><br><span class='m'>Disables JavaScript and blocks external scripts, web fonts, and media for ultra-low RAM and distraction-free reading.</span></div>"
            "<div class='box'><b>Block Images (Low RAM)</b><br><span class='m'>Prevents WebKit from downloading or decoding raster images on webpages to save memory and bandwidth.</span></div>"
            "<div class='box'><b>Adblock</b><br><span class='m'>Blocks ads and trackers at the network level using native compiled WebKit content filters.</span></div>"
            "<div class='box'><b>Low-RAM No-JIT (restart)</b><br><span class='m'>Disables the JavaScriptCore JIT compiler on startup to avoid large executable memory pools.</span></div>"
            "<div class='box'><b>Zero Persistent Cookies</b><br><span class='m'>Wipes cookies on startup, tab close, and exit so websites cannot track you across sessions.</span></div>"
            "<div class='box'><b>Reader View</b><br><span class='m'>Strips sidebars, navigation bars, and clutter from the current article for clean reading.</span></div>"
            "<div class='box'><b>Zap Element (Ctrl+E)</b><br><span class='m'>Hover over any cookie banner, popup, or box and click it to hide it permanently on that domain (works even in Mini Mode).</span></div>"
            "<div class='box'><b>Check for Updates</b><br><span class='m'>Optional async check against GitHub version.json (silent if offline).</span></div><div class='box'><b>Clear Cache (Free RAM)</b><br><span class='m'>Immediately purges decoded WebKit caches from RAM without closing your active tab.</span></div>"
            "</div></div>"
            "<div class='c'><h2>Shortcuts &amp; Built-in Tricks</h2><p class='m'>"
            "<code>Ctrl+L</code> Address Bar &middot; <code>Ctrl+T</code> New Tab &middot; <code>Ctrl+W</code> Close Tab &middot; "
            "<code>Ctrl+E</code> Zap Element &middot; <code>Ctrl+Shift+N</code> Toggle In-Place Incognito &middot; "
            "<code>Ctrl+P</code> Command Palette &middot; <code>Ctrl+F</code> Find &middot; <code>Ctrl+,</code> Settings &middot; <code>Ctrl++/-/0</code> Zoom<br><br>"
            "<b>Silent Tab Sleeping:</b> Background tabs automatically release their WebKit process RAM and wake back up only when clicked.</p></div>";
    } else if (path == "/zapper.settings") {
        auto zaps = list_zapped_elements(app->db);
        std::map<std::string, std::vector<std::string>> grp;
        for (const auto& z : zaps) grp[z.domain].push_back(z.selector);
        std::string zap_blocks;
        if (grp.empty()) zap_blocks = "<div class='c'><p class='m'>No zapped elements yet. Press <code>Ctrl+E</code> or right-click &rarr; <b>Zap Element</b> on any website.</p></div>";
        else for (const auto& kv : grp) {
            std::string ed = html_escape(kv.first), rows;
            for (const auto& sel : kv.second) {
                std::string es = html_escape(sel);
                rows += "<label class='row' style='cursor:pointer'><span style='display:flex;align-items:center;gap:10px;min-width:0'><input type='checkbox' checked data-d='" + ed + "' data-s='" + es + "' onchange=\"if(!this.checked)send('zap_remove',{domain:this.dataset.d,selector:this.dataset.s})\"><code style='word-break:break-all'>" + es + "</code></span><span class='m'>Hidden</span></label>";
            }
            zap_blocks += "<div class='c'><div style='display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:8px'><h3 style='margin:0'>" + ed + "</h3><button class='sec' data-d='" + ed + "' onclick=\"send('zap_clear_domain',{domain:this.dataset.d})\">Clear All Zaps</button></div>" + rows + "</div>";
        }
        body = "<div class='c'><div style='display:flex;justify-content:space-between;align-items:center;gap:10px'><h2 style='margin:0'>Zapped Sites &amp; Elements (" + std::to_string(zaps.size()) + ")</h2><button class='sec' onclick=\"send('zap_clear_all')\">Clear All</button></div><p class='m'>Saved in <code>user/zapped.txt</code>. Uncheck any rule to restore it (reload the tab after).</p></div>" + zap_blocks;
    } else if (path == "/adblock.settings") {
        auto wl = get_adblock_whitelist(app->db);
        std::string wl_rows;
        if (wl.empty()) wl_rows = "<p class='m'>No whitelisted domains. Adblock is active on all websites.</p>";
        else for (const auto& d : wl) {
            std::string ed = html_escape(d);
            wl_rows += "<div class='row'><span>" + ed + "</span>"
                       "<button class='sec' data-d='" + ed + "' onclick=\"send('adblock_wl_remove',{domain:this.dataset.d})\">Remove</button></div>";
        }
        body =
            "<div class='c'><div style='display:flex;justify-content:space-between;align-items:center;gap:10px;margin-bottom:10px'>"
            "<h2 style='margin:0'>Adblock Settings</h2>"
            "<button class='" + std::string(app->config.adblock_enabled ? "sec" : "") + "' onclick=\"send('adblock_toggle')\">" +
            (app->config.adblock_enabled ? "Adblock: ACTIVE" : "Adblock: DISABLED") + "</button></div>"
            "<p class='m'>Native compiled WebKit filter rules block major ad networks, third-party trackers, and Bing/MSN telemetry.</p></div>"
            "<div class='c'><h3>Whitelist Domains (Bypass Adblock)</h3>"
            "<form style='display:flex;gap:8px;margin-bottom:12px' onsubmit=\"event.preventDefault();send('adblock_wl_add',{domain:wld.value});\">"
            "<input id='wld' type='text' placeholder='example.com'><button type='submit'>Whitelist Domain</button></form>" + wl_rows + "</div>";
    } else {
        body =
            "<div class='c'><h1 style='margin-bottom:6px'>Sasy-Browser v1.5.0</h1>"
            "<p class='m'>Ultra-lightweight, privacy-first desktop web browser for Linux. Happy 2027! 🎉</p>"
            "<div class='grid' style='margin-top:14px'>"
            "<div class='box'><b>Engine</b><br><span class='m'>WebKit2GTK 4.1 &middot; GTK3</span></div>"
            "<div class='box'><b>Language &amp; Storage</b><br><span class='m'>C++17 &middot; SQLite3 WAL &middot; OpenSSL</span></div>"
            "<div class='box'><b>License &amp; Author</b><br><span class='m'>GPL-3.0-or-later &middot; Sasy-Dev</span></div>"
            "<div class='box'><b>Source Code</b><br><span class='m'>github.com/Sasy-Dev/sasy-browser</span></div>"
            "</div></div>"
            "<div class='c'><h2>Quick Sections</h2><div class='grid'>"
            "<a class='box' style='text-decoration:none;color:inherit' href='info://sasy.browser/helps'><b>Settings Help</b><br><span class='m'>Full guide to settings &amp; shortcuts</span></a>"
            "<a class='box' style='text-decoration:none;color:inherit' href='info://sasy.browser/zapper.settings'><b>Zapper Settings</b><br><span class='m'>View &amp; uncheck zapped elements</span></a>"
            "<a class='box' style='text-decoration:none;color:inherit' href='info://sasy.browser/adblock.settings'><b>Adblock Settings</b><br><span class='m'>Toggle adblock &amp; domain whitelist</span></a>"
            "</div></div>";
    }

    auto nav_cls = [&](const char* target) { return path == target ? "active" : ""; };
    return "<!DOCTYPE html><html><head><meta charset='utf-8'><title>info://sasy.browser" + html_escape(path) + "</title><style>"
           "*{box-sizing:border-box}body{margin:0;background:" + bg + ";color:" + fg + ";font-family:'DejaVu Sans',system-ui,sans-serif;line-height:1.55}"
           "a{color:" + acc + "}.top{display:flex;gap:8px;flex-wrap:wrap;padding:12px 24px;background:" + card + ";border-bottom:1px solid " + bdr + ";align-items:center}"
           ".top a{color:" + muted + ";text-decoration:none;font-size:13px;padding:6px 12px;border-radius:999px}"
           ".top a:hover,.top a.active{color:" + fg + ";background:" + s2 + "}"
           ".w{max-width:860px;margin:26px auto;padding:0 20px}"
           ".c{background:" + card + ";border:1px solid " + bdr + ";border-radius:18px;padding:22px;margin-bottom:16px}"
           "h1,h2,h3{margin-top:0}.m{color:" + muted + ";font-size:13px}"
           ".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:12px}"
           ".box{background:" + s2 + ";border:1px solid " + bdr + ";border-radius:12px;padding:12px 14px;display:block}"
           ".row{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:10px 0;border-bottom:1px solid " + bdr + "}"
           ".row:last-child{border-bottom:none}"
           "input[type=text]{padding:9px 14px;border-radius:999px;border:1px solid " + bdr + ";background:" + s2 + ";color:" + fg + ";flex:1;min-width:0}"
           "input[type=checkbox]{width:17px;height:17px;accent-color:" + acc + ";flex-shrink:0}"
           "button{padding:8px 16px;border:none;border-radius:999px;background:" + acc + ";color:" + acc_fg + ";font-weight:600;cursor:pointer}"
           "button.sec{background:" + s2 + ";color:" + fg + ";border:1px solid " + bdr + "}"
           "code{background:" + s2 + ";padding:2px 6px;border-radius:6px;font-size:12px;border:1px solid " + bdr + "}</style></head><body>"
           "<div class='top'><strong style='margin-right:8px'>Sasy-Browser</strong>"
           "<a href='info://sasy.browser/' class='" + std::string(nav_cls("/")) + "'>Browser Info</a>"
           "<a href='info://sasy.browser/helps' class='" + std::string(nav_cls("/helps")) + "'>Help &amp; Commands</a>"
           "<a href='info://sasy.browser/zapper.settings' class='" + std::string(nav_cls("/zapper.settings")) + "'>Zapper Settings</a>"
           "<a href='info://sasy.browser/adblock.settings' class='" + std::string(nav_cls("/adblock.settings")) + "'>Adblock Settings</a></div>"
           "<div class='w'>" + body + "</div>"
           "<script>function send(a,p){var s=['action='+encodeURIComponent(a)];if(p)Object.keys(p).forEach(function(k){"
           "s.push(encodeURIComponent(k)+'='+encodeURIComponent(p[k]));});window.webkit.messageHandlers.sasy.postMessage(s.join('&'));}</script>"
           "</body></html>";
}
