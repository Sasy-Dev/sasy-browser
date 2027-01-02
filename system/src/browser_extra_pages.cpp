#include "browser.hpp"
#include "utils.hpp"
#include <map>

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
            "<div class='c'><h2>Settings Explained (Simple Guide)</h2><p class='m'>What each toggle in the <b>Settings</b> menu (<code>⋮</code> or <code>Ctrl+,</code>) does:</p><div class='grid'>"
            "<div class='box'><b>Ultra-Light Engine (~60 MB)</b><br><span class='m'>Switches to a fast text-and-layout reader written in pure C++. Disables the heavy web engine for minimum RAM.</span></div>"
            "<div class='box'><b>Disable Website Scripts</b><br><span class='m'>Stops pages from running background code. Keeps navigation interactive while blocking annoying popups and auto-play animations.</span></div>"
            "<div class='box'><b>Block Images</b><br><span class='m'>Prevents downloading pictures and banners to save mobile data, battery, and memory.</span></div>"
            "<div class='box'><b>Adblock</b><br><span class='m'>Blocks advertisements and tracking scripts before they can load.</span></div>"
            "<div class='box'><b>Auto-Delete Cookies</b><br><span class='m'>Keeps cookies only while you browse, and wipes them as soon as you close your tabs so sites cannot follow you.</span></div>"
            "<div class='box'><b>Low Memory Mode</b><br><span class='m'>Reduces internal compiler cache to keep the browser light on older computers and phones.</span></div>"
            "<div class='box'><b>Reader View</b><br><span class='m'>Extracts the text and headings from articles, hiding headers and sidebars.</span></div>"
            "<div class='box'><b>Zap Element (Ctrl+E)</b><br><span class='m'>Click on any banner or clutter on a website to erase it permanently on that site.</span></div>"
            "<div class='box'><b>Clear Cache</b><br><span class='m'>Frees memory immediately without losing your open tabs.</span></div>"
            "</div></div>"
            "<div class='c'><h2>Shortcuts</h2><p class='m'>"
            "<code>Ctrl+L</code> Address Bar &middot; <code>Ctrl+T</code> New Tab &middot; <code>Ctrl+W</code> Close Tab &middot; "
            "<code>Ctrl+E</code> Zap Element &middot; <code>Ctrl+Shift+N</code> Toggle Incognito &middot; "
            "<code>Ctrl+P</code> Search Tabs &amp; Favorites &middot; <code>Ctrl+F</code> Find in Page &middot; <code>Ctrl+,</code> Settings &middot; <code>Ctrl++/-/0</code> Zoom</p></div>";
    } else if (path == "/zapper.settings") {
        auto zaps = list_zapped_elements(app->db);
        std::map<std::string, std::vector<std::string>> grp;
        for (const auto& z : zaps) grp[z.domain].push_back(z.selector);
        std::string zap_blocks;
        if (grp.empty()) zap_blocks = "<div class='c'><p class='m'>No hidden elements yet. Use <b>Zap Element</b> (<code>Ctrl+E</code> or right-click) to remove clutter from any website.</p></div>";
        else for (const auto& kv : grp) {
            std::string ed = html_escape(kv.first), rows;
            for (const auto& sel : kv.second) {
                std::string es = html_escape(sel);
                rows += "<label class='row' style='cursor:pointer'><span style='display:flex;align-items:center;gap:10px;min-width:0'><input type='checkbox' checked data-d='" + ed + "' data-s='" + es + "' onchange=\"if(!this.checked)send('zap_remove',{domain:this.dataset.d,selector:this.dataset.s})\"><code style='word-break:break-all'>" + es + "</code></span><span class='m'>Hidden</span></label>";
            }
            zap_blocks += "<div class='c'><div style='display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:8px'><h3 style='margin:0'>" + ed + "</h3><button class='sec' data-d='" + ed + "' onclick=\"send('zap_clear_domain',{domain:this.dataset.d})\">Restore Site</button></div>" + rows + "</div>";
        }
        body = "<div class='c'><div style='display:flex;justify-content:space-between;align-items:center;gap:10px'><h2 style='margin:0'>Hidden Site Elements (" + std::to_string(zaps.size()) + ")</h2><button class='sec' onclick=\"send('zap_clear_all')\">Restore All</button></div><p class='m'>Uncheck any rule below to show it again on that site (reload page after):</p></div>" + zap_blocks;
    } else if (path == "/adblock.settings") {
        auto wl = get_adblock_whitelist(app->db);
        std::string wl_rows;
        if (wl.empty()) wl_rows = "<p class='m'>No whitelisted domains. Adblock is active everywhere.</p>";
        else for (const auto& d : wl) {
            std::string ed = html_escape(d);
            wl_rows += "<div class='row'><span>" + ed + "</span><button class='sec' data-d='" + ed + "' onclick=\"send('adblock_wl_remove',{domain:this.dataset.d})\">Remove</button></div>";
        }
        body =
            "<div class='c'><div style='display:flex;justify-content:space-between;align-items:center;gap:10px;margin-bottom:10px'>"
            "<h2 style='margin:0'>Adblock Settings</h2>"
            "<button class='" + std::string(app->config.adblock_enabled ? "sec" : "") + "' onclick=\"send('adblock_toggle')\">" +
            (app->config.adblock_enabled ? "Adblock: ACTIVE" : "Adblock: OFF") + "</button></div>"
            "<p class='m'>Blocks ads, banner popups, and trackers before they load.</p></div>"
            "<div class='c'><h3>Allowed Websites (Bypass Adblock)</h3>"
            "<form style='display:flex;gap:8px;margin-bottom:12px' onsubmit=\"event.preventDefault();send('adblock_wl_add',{domain:wld.value});\">"
            "<input id='wld' type='text' placeholder='example.com'><button type='submit'>Allow Site</button></form>" + wl_rows + "</div>";
    } else {
        body =
            "<div class='c'><h1 style='margin-bottom:6px'>Sasy-Browser v1.5.1</h1>"
            "<p class='m'>Ultra-lightweight, privacy-first desktop web browser for Linux. Happy 2027! 🎉</p>"
            "<div class='grid' style='margin-top:14px'>"
            "<div class='box'><b>Engine</b><br><span class='m'>Dual-Engine: Pure GTK3 Reader (~60M) &amp; WebKit2GTK</span></div>"
            "<div class='box'><b>Language &amp; Storage</b><br><span class='m'>C++17 &middot; Local SQLite3</span></div>"
            "<div class='box'><b>License &amp; Author</b><br><span class='m'>GPL-3.0-or-later &middot; Sasy-Dev</span></div>"
            "<div class='box'><b>Source Code</b><br><span class='m'>github.com/Sasy-Dev/sasy-browser</span></div>"
            "</div></div>"
            "<div class='c'><h2>Sections</h2><div class='grid'>"
            "<a class='box' style='text-decoration:none;color:inherit' href='info://sasy.browser/helps'><b>Settings Guide</b><br><span class='m'>Clear guide to settings &amp; shortcuts</span></a>"
            "<a class='box' style='text-decoration:none;color:inherit' href='info://sasy.browser/zapper.settings'><b>Hidden Elements</b><br><span class='m'>View and restore zapped elements</span></a>"
            "<a class='box' style='text-decoration:none;color:inherit' href='info://sasy.browser/adblock.settings'><b>Adblock Settings</b><br><span class='m'>Adblock toggle &amp; allowed websites</span></a>"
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
           "<a href='info://sasy.browser/helps' class='" + std::string(nav_cls("/helps")) + "'>Settings Guide</a>"
           "<a href='info://sasy.browser/zapper.settings' class='" + std::string(nav_cls("/zapper.settings")) + "'>Hidden Elements</a>"
           "<a href='info://sasy.browser/adblock.settings' class='" + std::string(nav_cls("/adblock.settings")) + "'>Adblock Settings</a></div>"
           "<div class='w'>" + body + "</div>"
           "<script>function send(a,p){var s=['action='+encodeURIComponent(a)];if(p)Object.keys(p).forEach(function(k){"
           "s.push(encodeURIComponent(k)+'='+encodeURIComponent(p[k]));});window.webkit.messageHandlers.sasy.postMessage(s.join('&'));}</script>"
           "</body></html>";
}
