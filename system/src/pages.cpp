#include "pages.hpp"
#include "utils.hpp"
#include <set>

static std::string internal_css() {
    return R"CSS(
:root {
  color-scheme: dark;
  --bg: #0b0b0d; --surface: #16161a; --surface-2: #212126; --border: #2e2e36;
  --text: #f1f3f4; --muted: #9aa0a6; --accent: #8ab4f8; --accent-glow: rgba(138,180,248,0.22);
  --accent-text: #0b0b0d; --danger: #f28b82; --ok: #81c995; --shadow: 0 8px 28px rgba(0,0,0,0.45);
}
body.white {
  color-scheme: light;
  --bg: #f4f6f9; --surface: #ffffff; --surface-2: #eef1f5; --border: #d8dde4;
  --text: #202124; --muted: #5f6368; --accent: #1a73e8; --accent-glow: rgba(26,115,232,0.18);
  --accent-text: #ffffff; --danger: #d93025; --ok: #188038; --shadow: 0 8px 24px rgba(32,33,36,0.08);
}
* { box-sizing: border-box; }
body { margin: 0; font-family: "DejaVu Sans", system-ui, sans-serif; background: var(--bg); color: var(--text); line-height: 1.5; }
a { color: var(--accent); }
.topbar { display: flex; align-items: center; justify-content: space-between; gap: 12px; padding: 12px 24px; background: var(--surface); border-bottom: 1px solid var(--border); flex-wrap: wrap; }
.brand { font-size: 16px; font-weight: 700; color: var(--text); text-decoration: none; }
.nav a { color: var(--muted); text-decoration: none; margin-left: 4px; font-size: 13px; padding: 6px 12px; border-radius: 999px; }
.nav a:hover, .nav a.active { color: var(--text); background: var(--surface-2); }
.wrap { max-width: 860px; margin: 28px auto; padding: 0 20px; }
.card { background: var(--surface); border: 1px solid var(--border); border-radius: 18px; padding: 22px; margin-bottom: 16px; box-shadow: var(--shadow); }
.search-row { display: flex; gap: 10px; max-width: 680px; margin: 0 auto; }
input, select, textarea { width: 100%; padding: 10px 16px; border-radius: 22px; border: 1px solid var(--border); background: var(--surface-2); color: var(--text); font-size: 14px; outline: none; }
textarea { border-radius: 14px; }
select { -webkit-appearance: none; appearance: none; padding-right: 34px; cursor: pointer; background-image: linear-gradient(45deg, transparent 50%, var(--text) 50%), linear-gradient(135deg, var(--text) 50%, transparent 50%); background-position: calc(100% - 18px) 50%, calc(100% - 13px) 50%; background-size: 5px 5px, 5px 5px; background-repeat: no-repeat; }
select option { background: var(--surface-2); color: var(--text); }
input:focus, select:focus, textarea:focus { border-color: var(--accent); box-shadow: 0 0 0 3px var(--accent-glow); }
button { padding: 10px 18px; border: none; border-radius: 999px; background: var(--accent); color: var(--accent-text); font-size: 13px; font-weight: 600; cursor: pointer; white-space: nowrap; }
button:hover { opacity: 0.92; }
button.secondary { background: var(--surface-2); color: var(--text); border: 1px solid var(--border); }
button.danger { background: var(--danger); color: #0b0b0d; }
body.white button.danger { color: #ffffff; }
button.small { padding: 5px 12px; font-size: 12px; }
.item { padding: 14px 0; border-bottom: 1px solid var(--border); }
.item:last-child { border-bottom: none; }
.item-title { color: var(--accent); font-size: 16px; font-weight: 600; text-decoration: none; }
.item-title:hover { text-decoration: underline; }
.item-url { color: var(--muted); font-size: 12px; margin: 2px 0 5px; word-break: break-all; }
.item-snippet { margin: 0 0 6px; font-size: 13px; color: var(--text); opacity: 0.92; }
.meta { display: flex; align-items: center; justify-content: space-between; gap: 10px; color: var(--muted); font-size: 12px; flex-wrap: wrap; }
.actions { display: flex; gap: 6px; flex-wrap: wrap; }
.bar-bg { width: 100%; height: 6px; border-radius: 999px; background: var(--surface-2); overflow: hidden; margin: 8px 0; }
.bar-fill { height: 100%; background: var(--accent); border-radius: 999px; }
label { display: block; font-size: 12px; color: var(--muted); margin: 12px 0 5px; }
.row { display: flex; align-items: center; gap: 10px; margin-top: 14px; flex-wrap: wrap; }
.pill { display: inline-block; padding: 4px 11px; border-radius: 999px; border: 1px solid var(--border); background: var(--surface-2); font-size: 11px; color: var(--muted); margin-bottom: 10px; }
.toast { position: fixed; bottom: 20px; right: 20px; background: var(--ok); color: #0b0b0d; padding: 10px 18px; border-radius: 999px; font-size: 13px; font-weight: 600; display: none; box-shadow: var(--shadow); }
.toast.err { background: var(--danger); }
.muted { color: var(--muted); font-size: 13px; }
code { background: var(--surface-2); padding: 2px 6px; border-radius: 6px; font-size: 12px; border: 1px solid var(--border); }
)CSS";
}

static std::string wrap_page(const BrowserConfig& c, const std::string& title,
                             const std::string& active, const std::string& body_html,
                             const std::string& extra_js = "", bool hide_topbar = false) {
    std::string topbar = hide_topbar ? "" : R"HTML(
<div class="topbar">
  <a class="brand" href="sasy://home">Sasy-Browser</a>
  <div class="nav">
    <a href="https://www.bing.com">Bing</a>
    <a href="sasy://search" class="{{N_SEARCH}}">Search</a>
    <a href="sasy://bookmarks" class="{{N_BM}}">Bookmarks</a>
    <a href="sasy://history" class="{{N_HIST}}">History</a>
    <a href="sasy://downloads" class="{{N_DL}}">Downloads</a>
    <a href="sasy://passwords" class="{{N_PASS}}">Passwords</a>
  </div>
</div>)HTML";

    std::string page = R"HTML(<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>{{TITLE}}</title><style>{{CSS}}</style></head><body class="{{THEME}}">{{TOPBAR}}{{BODY}}<div id="toast" class="toast"></div><script>
function send(action,params){var parts=['action='+encodeURIComponent(action)];if(params)Object.keys(params).forEach(function(k){parts.push(encodeURIComponent(k)+'='+encodeURIComponent(params[k]));});window.webkit.messageHandlers.sasy.postMessage(parts.join('&'));}
function showToast(msg,isErr){var t=document.getElementById('toast');t.textContent=msg;t.className='toast'+(isErr?' err':'');t.style.display='block';clearTimeout(window._tt);window._tt=setTimeout(function(){t.style.display='none';},2600);}
{{JS}}</script></body></html>)HTML";

    replace_all(page, "{{TITLE}}", html_escape(title));
    replace_all(page, "{{CSS}}", internal_css());
    replace_all(page, "{{THEME}}", is_light_theme(c) ? "white" : "black");
    replace_all(page, "{{TOPBAR}}", topbar);
    replace_all(page, "{{N_SEARCH}}", active == "search" ? "active" : "");
    replace_all(page, "{{N_BM}}", active == "bookmarks" ? "active" : "");
    replace_all(page, "{{N_HIST}}", active == "history" ? "active" : "");
    replace_all(page, "{{N_DL}}", active == "downloads" ? "active" : "");
    replace_all(page, "{{N_PASS}}", active == "passwords" ? "active" : "");
    replace_all(page, "{{BODY}}", body_html);
    replace_all(page, "{{JS}}", extra_js);
    return page;
}

static std::string render_home_page(const BrowserConfig& c) {
    std::string body = R"HTML(
<style>
body { margin: 0; padding: 0; min-height: 100vh; display: flex; flex-direction: column; align-items: center; justify-content: center; background: var(--bg) !important; color: var(--text) !important; font-family: 'Segoe UI', system-ui, sans-serif; }
.bing-container { width: 100%; max-width: 680px; padding: 0 24px; display: flex; flex-direction: column; align-items: center; text-align: center; }
.bing-logo { display: flex; align-items: center; gap: 12px; margin-bottom: 28px; }
.bing-logo svg { width: 42px; height: 42px; }
.bing-logo span { font-size: 38px; font-weight: 700; letter-spacing: -0.6px; background: linear-gradient(135deg, #008272 0%, #0078d4 50%, #2b88d8 100%); -webkit-background-clip: text; -webkit-text-fill-color: transparent; }
.bing-search-box { width: 100%; display: flex; align-items: center; gap: 12px; background: var(--surface) !important; border: 1px solid var(--border) !important; border-radius: 28px; padding: 8px 12px 8px 22px; box-shadow: 0 8px 28px rgba(0,0,0,0.18); }
.bing-search-box:focus-within { border-color: #0078d4 !important; box-shadow: 0 0 0 3px rgba(0,120,212,0.25), 0 8px 28px rgba(0,0,0,0.22); }
.bing-search-box input { border: none !important; background: transparent !important; padding: 8px 0; font-size: 16px; color: var(--text) !important; box-shadow: none !important; flex: 1; outline: none; }
.bing-search-box button { background: #0078d4 !important; color: #ffffff !important; border: none; border-radius: 20px; padding: 10px 22px; font-weight: 600; cursor: pointer; }
.bing-tiles { display: flex; gap: 14px; margin-top: 32px; flex-wrap: wrap; justify-content: center; }
.bing-tile { display: flex; flex-direction: column; align-items: center; gap: 8px; text-decoration: none; color: var(--text); padding: 12px 16px; background: var(--surface); border: 1px solid var(--border); border-radius: 16px; width: 84px; }
.bing-tile:hover { transform: translateY(-2px); background: var(--surface-2); border-color: #0078d4; }
.bing-tile-icon { width: 38px; height: 38px; border-radius: 50%; background: var(--surface-2); display: flex; align-items: center; justify-content: center; font-size: 18px; color: #0078d4; }
.bing-tile span { font-size: 11px; font-weight: 600; }
.bing-badge { margin-top: 24px; font-size: 11px; color: var(--muted); }
</style>
<div class="bing-container">
  <div class="bing-logo">
    <svg viewBox="0 0 48 48" fill="none"><path d="M10 6L24 2L38 10V38L24 46L10 38V6Z" fill="#008272" opacity="0.15"/><path d="M14 11V37L22 41V25L32 31L36 29L22 17L30 11H14Z" fill="#0078d4"/></svg>
    <span>Bing</span>
  </div>
  <form class="bing-search-box" onsubmit="event.preventDefault();var q=document.getElementById('bq').value.trim();if(q)send('navigate',{url:q});">
    <input id="bq" type="text" placeholder="Search the web or type URL..." autofocus><button type="submit">Search</button>
  </form>
  <div class="bing-tiles">
    <a class="bing-tile" href="sasy://search"><div class="bing-tile-icon">◎</div><span>MySearch</span></a>
    <a class="bing-tile" href="sasy://bookmarks"><div class="bing-tile-icon">★</div><span>Bookmarks</span></a>
    <a class="bing-tile" href="sasy://history"><div class="bing-tile-icon">↺</div><span>History</span></a>
    <a class="bing-tile" href="sasy://downloads"><div class="bing-tile-icon">↓</div><span>Downloads</span></a>
    <a class="bing-tile" href="sasy://adblock"><div class="bing-tile-icon">🛡</div><span>Adblock</span></a>
    <a class="bing-tile" href="sasy://settings"><div class="bing-tile-icon">⚙</div><span>Settings</span></a>
  </div>
  <div class="bing-badge">Sasy-Browser v1.3.0 Client Optimized &middot; Zero RAM Idle</div>
</div>)HTML";
    return wrap_page(c, "Bing", "home", body, "", true);
}

static std::string render_search_page(const BrowserConfig& c, const SearchIndex& idx,
                                      const LiveSearchViewState& live, const std::string& raw_uri) {
    std::string query = trim(extract_query_param(raw_uri, "q"));
    auto local = run_search(idx, query);
    std::set<std::string> seen;
    std::string json = "[";
    size_t count = 0;
    auto push = [&](const SearchEntry& e, const std::string& badge, bool rem) {
        if (seen.count(e.url)) return;
        seen.insert(e.url);
        if (count++ > 0) json += ",";
        json += "{\"url\":\"" + json_escape(e.url) + "\",\"title\":\"" + json_escape(e.title) +
                "\",\"snippet\":\"" + json_escape(e.snippet.empty() ? "No description." : e.snippet) +
                "\",\"badge\":\"" + json_escape(badge) + "\",\"rem\":" + (rem ? "true" : "false") + "}";
    };
    for (const auto& r : local) push(r.entry, "Local | Visits: " + std::to_string(r.entry.visits), true);
    if (!query.empty() && live.query == query) {
        for (const auto& e : live.results) push(e, live.source.empty() ? "Live Web" : live.source, false);
    }
    json += "]";

    std::string more = (!query.empty() && live.query == query && !live.next_params.empty())
        ? "<div class=\"row\" style=\"justify-content:center\"><button type=\"button\" onclick=\"send('search_more')\">Load More Pages</button></div>" : "";
    std::string body = "<div class=\"wrap\"><div class=\"card\"><form class=\"search-row\" style=\"max-width:none\" "
                       "onsubmit=\"event.preventDefault();send('search_local',{q:sq.value.trim()});\">"
                       "<input id=\"sq\" type=\"text\" value=\"" + html_escape(query) + "\" placeholder=\"Search live web + SQLite index...\" autofocus>"
                       "<button type=\"submit\">Search</button></form></div><div class=\"card\"><div id=\"stats\" class=\"pill\">Loading...</div>"
                       "<div id=\"vwrap\"><div id=\"sp-top\"></div><div id=\"vlist\"></div><div id=\"sp-bot\"></div></div>" + more + "</div></div>";

    std::string js = R"JS(
var DATA={{JSON}},CULL={{CULL}},BUF={{BUF}},H=DATA.map(function(){return 118;}),M={},P=false;
function mk(it){var d=document.createElement('div');d.className='item';var a=document.createElement('a');a.className='item-title';a.href=it.url;a.textContent=it.title;var u=document.createElement('div');u.className='item-url';u.textContent=it.url;var p=document.createElement('p');p.className='item-snippet';p.textContent=it.snippet;var m=document.createElement('div');m.className='meta';var s=document.createElement('span');s.textContent=it.badge;m.appendChild(s);if(it.rem){var b=document.createElement('button');b.type='button';b.className='secondary small';b.textContent='Remove';b.onclick=function(){send('index_remove',{url:it.url});};m.appendChild(b);}d.appendChild(a);d.appendChild(u);d.appendChild(p);d.appendChild(m);return d;}
function upd(){P=false;var w=document.getElementById('vwrap'),l=document.getElementById('vlist'),st=document.getElementById('sp-top'),sb=document.getElementById('sp-bot'),pi=document.getElementById('stats');if(!DATA.length){l.innerHTML='<p class="muted">No results found.</p>';pi.textContent='0 results';return;}if(!CULL){l.innerHTML='';var f=document.createDocumentFragment();for(var i=0;i<DATA.length;i++)f.appendChild(mk(DATA[i]));l.appendChild(f);pi.textContent=DATA.length+' results';return;}var top=w.getBoundingClientRect().top+window.scrollY,vt=window.scrollY-BUF-top,vb=window.scrollY+window.innerHeight+BUF-top,off=[0];for(var k=0;k<DATA.length;k++)off.push(off[k]+H[k]);var s=0;while(s<DATA.length&&off[s+1]<vt)s++;var e=s;while(e<DATA.length&&off[e]<=vb)e++;if(e<=s)e=Math.min(DATA.length,s+1);Object.keys(M).forEach(function(key){var x=+key;if(x<s||x>=e){if(M[x].parentNode)M[x].parentNode.removeChild(M[x]);delete M[x];}});var cur=l.firstChild;for(var x=s;x<e;x++){if(!M[x]){M[x]=mk(DATA[x]);l.insertBefore(M[x],cur);}else{if(M[x]!==cur)l.insertBefore(M[x],cur);cur=M[x].nextSibling;}}for(var m=s;m<e;m++)if(M[m]&&M[m].offsetHeight>0)H[m]=M[m].offsetHeight;off=[0];for(var j=0;j<DATA.length;j++)off.push(off[j]+H[j]);st.style.height=off[s]+'px';sb.style.height=Math.max(0,off[DATA.length]-off[e])+'px';pi.textContent=DATA.length+' results | Active DOM: '+(e-s)+' / '+DATA.length;}
window.addEventListener('scroll',function(){if(!P){P=true;requestAnimationFrame(upd);}},{passive:true});upd();
)JS";
    replace_all(js, "{{JSON}}", json);
    replace_all(js, "{{CULL}}", c.viewport_culling ? "true" : "false");
    replace_all(js, "{{BUF}}", std::to_string(c.overscan_px));
    return wrap_page(c, query.empty() ? "MySearch" : (query + " - MySearch"), "search", body, js);
}

static std::string render_bookmarks_page(const BrowserConfig& c, const UserData& ud, const std::string& raw_uri) {
    std::string q = trim(extract_query_param(raw_uri, "q"));
    auto list = search_bookmarks(ud, q);
    std::string items;
    if (list.empty()) items = "<p class=\"muted\">No bookmarks matched.</p>";
    else for (const auto& b : list) {
        std::string eu = html_escape(b.url);
        items += "<div class=\"item\"><a class=\"item-title\" href=\"" + eu + "\">" + html_escape(b.title) + "</a>"
                 "<div class=\"item-url\">" + eu + "</div><div class=\"meta\"><span>" +
                 html_escape(format_timestamp(b.created_at)) + "</span><div class=\"actions\">"
                 "<button type=\"button\" class=\"secondary small\" data-u=\"" + eu + "\" onclick=\"send('open_ext',{url:this.dataset.u})\">Open Ext</button>"
                 "<button type=\"button\" class=\"secondary small\" data-u=\"" + eu + "\" onclick=\"send('bookmark_remove',{url:this.dataset.u})\">Remove</button>"
                 "</div></div></div>";
    }
    std::string body = "<div class=\"wrap\"><div class=\"card\"><div class=\"meta\" style=\"margin-bottom:12px\"><h2 style=\"margin:0\">Bookmarks (" +
                       std::to_string(list.size()) + ")</h2><button type=\"button\" class=\"danger small\" onclick=\"send('bookmarks_clear')\">Clear All</button></div>"
                       "<form class=\"search-row\" style=\"max-width:none;margin-bottom:14px\" onsubmit=\"event.preventDefault();send('search_bookmarks',{q:bq.value.trim()});\">"
                       "<input id=\"bq\" type=\"text\" value=\"" + html_escape(q) + "\" placeholder=\"Filter bookmarks...\"><button type=\"submit\">Filter</button></form>" +
                       items + "</div><div class=\"card\"><h3 style=\"margin-top:0\">Add Bookmark</h3>"
                       "<label>URL</label><input id=\"bu\" type=\"text\" placeholder=\"https://example.com\">"
                       "<label>Title</label><input id=\"bt\" type=\"text\" placeholder=\"My Site\">"
                       "<div class=\"row\"><button type=\"button\" onclick=\"send('bookmark_add',{url:bu.value,title:bt.value})\">Save Bookmark</button></div></div></div>";
    return wrap_page(c, "Bookmarks", "bookmarks", body);
}

static std::string render_history_page(const BrowserConfig& c, const UserData& ud, const std::string& raw_uri) {
    std::string q = trim(extract_query_param(raw_uri, "q"));
    auto list = search_history(ud, q);
    std::string items;
    if (list.empty()) items = "<p class=\"muted\">No history entries matched.</p>";
    else for (const auto& h : list) {
        std::string eu = html_escape(h.url);
        items += "<div class=\"item\"><a class=\"item-title\" href=\"" + eu + "\">" + html_escape(h.title) + "</a>"
                 "<div class=\"item-url\">" + eu + "</div><div class=\"meta\"><span>" +
                 html_escape(format_timestamp(h.visited_at)) + " &middot; Visits: " + std::to_string(h.visits) +
                 "</span><button type=\"button\" class=\"secondary small\" data-u=\"" + eu +
                 "\" onclick=\"send('history_remove',{url:this.dataset.u})\">Remove</button></div></div>";
    }
    std::string body = "<div class=\"wrap\"><div class=\"card\"><div class=\"meta\" style=\"margin-bottom:12px\"><h2 style=\"margin:0\">History (" +
                       std::to_string(list.size()) + ")</h2><button type=\"button\" class=\"danger small\" onclick=\"send('history_clear')\">Clear History</button></div>"
                       "<form class=\"search-row\" style=\"max-width:none;margin-bottom:14px\" onsubmit=\"event.preventDefault();send('search_history',{q:hq.value.trim()});\">"
                       "<input id=\"hq\" type=\"text\" value=\"" + html_escape(q) + "\" placeholder=\"Search history...\"><button type=\"submit\">Filter</button></form>" +
                       items + "</div></div>";
    return wrap_page(c, "History", "history", body);
}

static std::string render_downloads_page(const BrowserConfig& c, const DownloadManager& dm) {
    std::string items;
    if (dm.items.empty()) items = "<p class=\"muted\">No downloads yet. Files save to <code>" + html_escape(dm.download_dir) + "</code>.</p>";
    else for (const auto* d : dm.items) {
        int pct = (d->total_bytes > 0) ? static_cast<int>((d->received_bytes * 100) / d->total_bytes) : 0;
        std::string sid = std::to_string(d->id);
        items += "<div class=\"item\"><div class=\"item-title\" style=\"color:var(--text)\">" + html_escape(d->filename) + "</div>"
                 "<div class=\"item-url\">" + html_escape(d->dest_path) + "</div>";
        if (d->status == DownloadStatus::Running || d->status == DownloadStatus::Paused)
            items += "<div class=\"bar-bg\"><div class=\"bar-fill\" style=\"width:" + std::to_string(pct) + "%\"></div></div>";
        items += "<div class=\"meta\"><span>" + download_status_label(d->status) + " &middot; " +
                 format_bytes(d->received_bytes) + (d->total_bytes > 0 ? " / " + format_bytes(d->total_bytes) : "") +
                 (d->error.empty() ? "" : " &middot; " + html_escape(d->error)) + "</span><div class=\"actions\">";
        if (d->status == DownloadStatus::Running) {
            items += "<button type=\"button\" class=\"secondary small\" onclick=\"send('dl_pause',{id:'" + sid + "'})\">Pause</button>";
            items += "<button type=\"button\" class=\"secondary small\" onclick=\"send('dl_cancel',{id:'" + sid + "'})\">Cancel</button>";
        } else if (d->status == DownloadStatus::Paused || d->status == DownloadStatus::Failed || d->status == DownloadStatus::Cancelled) {
            items += "<button type=\"button\" class=\"small\" onclick=\"send('dl_resume',{id:'" + sid + "'})\">Resume</button>";
        } else if (d->status == DownloadStatus::Done) {
            items += "<button type=\"button\" class=\"secondary small\" data-p=\"" + html_escape(d->dest_path) +
                     "\" onclick=\"send('dl_open',{path:this.dataset.p})\">Open</button>";
        }
        items += "<button type=\"button\" class=\"secondary small\" onclick=\"send('dl_remove',{id:'" + sid + "'})\">Remove</button>"
                 "<button type=\"button\" class=\"danger small\" onclick=\"send('dl_delete_file',{id:'" + sid + "'})\">Delete File</button></div></div></div>";
    }
    std::string body = "<div class=\"wrap\"><div class=\"card\"><h2 style=\"margin-top:0\">Downloads</h2>"
                       "<p class=\"muted\">Folder: <code>" + html_escape(dm.download_dir) + "</code></p>"
                       "<form class=\"search-row\" style=\"max-width:none\" onsubmit=\"event.preventDefault();send('dl_start',{url:du.value});\">"
                       "<input id=\"du\" type=\"text\" placeholder=\"Paste file URL (https://...) to download...\"><button type=\"submit\">Download</button></form></div>"
                       "<div class=\"card\"><div class=\"meta\" style=\"margin-bottom:10px\"><strong>Queue (" + std::to_string(dm.items.size()) + ")</strong>"
                       "<div class=\"actions\"><button type=\"button\" class=\"secondary small\" onclick=\"location.reload()\">Refresh</button>"
                       "<button type=\"button\" class=\"danger small\" onclick=\"send('dl_clear')\">Clear Finished</button><button type=\"button\" class=\"secondary small\" onclick=\"send('dl_open_folder')\">Open Folder</button></div></div>" + items + "</div></div>";
    return wrap_page(c, "Downloads", "downloads", body);
}

static std::string render_settings_page(const BrowserConfig& c, const std::string&) {
    return wrap_page(c, "Settings", "settings",
        "<div class=\"wrap\"><div class=\"card\"><h2 style=\"margin-top:0\">Settings Overlay</h2>"
        "<p class=\"muted\">Click the <strong>⋮</strong> button (or press <code>Ctrl+,</code>) to open the live Settings panel directly over your current webpage.</p>"
        "<div class=\"row\"><a href=\"https://www.bing.com\"><button type=\"button\">Back to Bing</button></a>"
        "<a href=\"sasy://adblock\"><button type=\"button\" class=\"secondary\">Adblock</button></a>"
        "<a href=\"sasy://extensions\"><button type=\"button\" class=\"secondary\">Extensions</button></a>"
        "<a href=\"sasy://cookies\"><button type=\"button\" class=\"secondary\">Cookies</button></a>"
        "<a href=\"sasy://backup\"><button type=\"button\" class=\"secondary\">Backup</button></a></div></div></div>");
}

static std::string render_passwords_page(const BrowserConfig& c, AppDatabase& db) {
    std::string master = c.pin_hash.empty() ? "default_master_key" : c.pin_hash;
    auto list = list_logins(db, master);
    std::string items;
    if (list.empty()) items = "<p class=\"muted\">No saved logins yet.</p>";
    else for (const auto& log : list) {
        std::string eo = html_escape(log.origin), eu = html_escape(log.username);
        items += "<div class=\"item\"><div class=\"item-title\">" + eo + "</div>"
                 "<div class=\"item-url\">User: <strong>" + eu + "</strong> &middot; Password: <code>••••••••</code></div>"
                 "<div class=\"meta\"><span>Updated: " + format_timestamp(log.updated_at) + "</span>"
                 "<button type=\"button\" class=\"secondary small\" data-o=\"" + eo + "\" data-u=\"" + eu + "\" "
                 "onclick=\"send('delete_password',{origin:this.dataset.o,username:this.dataset.u})\">Delete</button></div></div>";
    }
    std::string body = "<div class=\"wrap\"><div class=\"card\"><div class=\"meta\" style=\"margin-bottom:12px\">"
                       "<h2 style=\"margin:0\">Saved Logins (" + std::to_string(list.size()) + ")</h2>"
                       "<button type=\"button\" class=\"danger small\" onclick=\"send('clear_passwords')\">Clear All</button></div>" +
                       items + "</div><div class=\"card\"><h3 style=\"margin-top:0\">Save a Login Manually</h3>"
                       "<label>Origin URL (e.g. https://github.com)</label><input id=\"po\" placeholder=\"https://example.com\">"
                       "<label>Username / Email</label><input id=\"pu\" placeholder=\"user@example.com\">"
                       "<label>Password</label><input id=\"pp\" type=\"password\" placeholder=\"••••••••\">"
                       "<div class=\"row\"><button type=\"button\" onclick=\"send('save_password',{origin:po.value,username:pu.value,password:pp.value})\">Save Login</button></div></div></div>";
    return wrap_page(c, "Saved Passwords", "passwords", body);
}

static std::string render_adblock_page(const BrowserConfig& c, AppDatabase& db, size_t el_count) {
    auto wl = get_adblock_whitelist(db);
    std::string wl_items;
    if (wl.empty()) wl_items = "<p class=\"muted\">No whitelisted domains. Adblock is active everywhere.</p>";
    else for (const auto& d : wl) {
        std::string ed = html_escape(d);
        wl_items += "<div class=\"item\"><div class=\"meta\"><strong>" + ed + "</strong>"
                    "<button type=\"button\" class=\"secondary small\" data-d=\"" + ed + "\" onclick=\"send('adblock_wl_remove',{domain:this.dataset.d})\">Remove</button></div></div>";
    }
    std::string body =
        "<div class=\"wrap\"><div class=\"card\"><div class=\"meta\" style=\"margin-bottom:10px\">"
        "<h2 style=\"margin:0\">Adblock &amp; Privacy Dashboard</h2>"
        "<button type=\"button\" class=\"" + std::string(c.adblock_enabled ? "secondary" : "") + "\" onclick=\"send('adblock_toggle')\">" +
        (c.adblock_enabled ? "Adblock: ACTIVE" : "Adblock: DISABLED") + "</button></div>"
        "<p class=\"muted\">Native compiled WebKit filter rules active: <strong>" +
        std::to_string(24 + el_count) + "</strong> (includes EasyList + built-in tracker protection).</p></div>"
        "<div class=\"card\"><h3 style=\"margin-top:0\">Whitelist Domains (Bypass Adblock)</h3>"
        "<form class=\"search-row\" style=\"max-width:none;margin-bottom:12px\" onsubmit=\"event.preventDefault();send('adblock_wl_add',{domain:wld.value});\">"
        "<input id=\"wld\" type=\"text\" placeholder=\"example.com\"><button type=\"submit\">Whitelist Domain</button></form>" +
        wl_items + "</div></div>";
    return wrap_page(c, "Adblock Dashboard", "adblock", body);
}

std::string parse_internal_route(const std::string& uri) {
    if (!starts_with(uri, "sasy://")) return "home";
    std::string rest = uri.substr(std::string("sasy://").size());
    size_t cut = rest.find_first_of("/?#");
    if (cut != std::string::npos) rest = rest.substr(0, cut);
    return rest.empty() ? "home" : rest;
}

std::string render_internal_page(const BrowserConfig& c, const SearchIndex& idx,
                                 const UserData& ud, const DownloadManager& dm,
                                 const LiveSearchViewState& live, const std::string& config_path,
                                 const std::string& raw_uri, size_t easylist_rule_count) {
    std::string r = parse_internal_route(raw_uri);
    if (r == "home") return render_home_page(c);
    if (r == "search") return render_search_page(c, idx, live, raw_uri);
    if (r == "bookmarks") return render_bookmarks_page(c, ud, raw_uri);
    if (r == "history") return render_history_page(c, ud, raw_uri);
    if (r == "downloads") return render_downloads_page(c, dm);
    if (r == "adblock") return render_adblock_page(c, const_cast<AppDatabase&>(*ud.db), easylist_rule_count);
    if (r == "settings") return render_settings_page(c, config_path);
    if (r == "passwords") return render_passwords_page(c, const_cast<AppDatabase&>(*ud.db));
    return wrap_page(c, "Not Found", "", "<div class=\"wrap\"><div class=\"card\"><h2>Not Found</h2><a href=\"sasy://home\"><button type=\"button\">Home</button></a></div></div>");
}
