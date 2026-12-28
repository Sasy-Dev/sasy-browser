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
.topbar { display: flex; align-items: center; justify-content: space-between; gap: 12px; padding: 12px 24px; background: var(--surface); border-bottom: 1px solid var(--border); flex-wrap: wrap; }
.brand { font-size: 16px; font-weight: 700; color: var(--text); text-decoration: none; }
.nav a { color: var(--muted); text-decoration: none; margin-left: 4px; font-size: 13px; padding: 6px 12px; border-radius: 999px; }
.nav a:hover, .nav a.active { color: var(--text); background: var(--surface-2); }
.wrap { max-width: 860px; margin: 28px auto; padding: 0 20px; }
.card { background: var(--surface); border: 1px solid var(--border); border-radius: 18px; padding: 22px; margin-bottom: 16px; box-shadow: var(--shadow); }
.home-stage { min-height: 100vh; display: flex; flex-direction: column; align-items: center; justify-content: center; padding: 24px; }
.home-search { display: flex; align-items: center; gap: 10px; width: 100%; max-width: 620px; background: var(--surface); border: 1px solid var(--border); border-radius: 999px; padding: 7px 7px 7px 18px; box-shadow: var(--shadow); }
.home-search:focus-within { border-color: var(--accent); box-shadow: 0 0 0 3px var(--accent-glow), var(--shadow); }
.home-search svg { width: 19px; height: 19px; color: var(--muted); flex-shrink: 0; }
.home-search input { border: none; background: transparent; padding: 9px 4px; font-size: 15px; box-shadow: none; flex: 1; min-width: 0; }
.home-search input:focus { border: none; box-shadow: none; }
.home-search button { padding: 10px 22px; font-size: 13px; }
.home-grid { display: grid; grid-template-columns: repeat(3, minmax(118px, 1fr)); gap: 14px; width: 100%; max-width: 490px; margin-top: 30px; }
.home-btn { display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 10px; text-decoration: none; color: var(--text); background: var(--surface); border: 1px solid var(--border); border-radius: 18px; padding: 18px 12px; box-shadow: var(--shadow); transition: transform 0.16s, border-color 0.16s, background 0.16s; }
.home-btn:hover { transform: translateY(-2px); border-color: var(--accent); background: var(--surface-2); }
.home-icon { width: 44px; height: 44px; border-radius: 50%; background: var(--surface-2); border: 1px solid var(--border); display: flex; align-items: center; justify-content: center; color: var(--accent); }
.home-btn:hover .home-icon { background: var(--accent-glow); border-color: var(--accent); }
.home-icon svg { width: 20px; height: 20px; }
.home-btn span { font-size: 13px; font-weight: 600; }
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
.check { display: flex; align-items: center; gap: 10px; margin-top: 11px; color: var(--text); font-size: 13px; }
.check input { width: auto; }
.avatar { width: 58px; height: 58px; border-radius: 50%; border: 1px solid var(--border); display: flex; align-items: center; justify-content: center; font-size: 24px; font-weight: 700; color: #ffffff; flex-shrink: 0; }
.ram-grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(150px, 1fr)); gap: 10px; margin: 12px 0; }
.ram-box { background: var(--surface-2); border: 1px solid var(--border); border-radius: 14px; padding: 14px; text-align: center; }
.ram-box strong { display: block; font-size: 22px; }
.ram-box span { font-size: 11px; color: var(--muted); }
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
    <a href="sasy://home" class="{{N_HOME}}">Home</a>
    <a href="sasy://search" class="{{N_SEARCH}}">Search</a>
    <a href="sasy://bookmarks" class="{{N_BM}}">Bookmarks</a>
    <a href="sasy://history" class="{{N_HIST}}">History</a>
    <a href="sasy://downloads" class="{{N_DL}}">Downloads</a>
    <a href="sasy://passwords" class="{{N_PASS}}">Passwords</a>
    <a href="sasy://settings" class="{{N_SET}}">Settings</a>
    <a href="sasy://account" class="{{N_ACC}}">Account</a>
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
    replace_all(page, "{{N_HOME}}", active == "home" ? "active" : "");
    replace_all(page, "{{N_SEARCH}}", active == "search" ? "active" : "");
    replace_all(page, "{{N_BM}}", active == "bookmarks" ? "active" : "");
    replace_all(page, "{{N_HIST}}", active == "history" ? "active" : "");
    replace_all(page, "{{N_DL}}", active == "downloads" ? "active" : "");
    replace_all(page, "{{N_PASS}}", active == "passwords" ? "active" : "");
    replace_all(page, "{{N_SET}}", active == "settings" ? "active" : "");
    replace_all(page, "{{N_ACC}}", active == "account" ? "active" : "");
    replace_all(page, "{{BODY}}", body_html);
    replace_all(page, "{{JS}}", extra_js);
    return page;
}

static std::string render_home_page(const BrowserConfig& c) {
    (void)c;
    std::string body = R"HTML(
<style>
body {
  margin: 0;
  padding: 0;
  min-height: 100vh;
  /* Sfondo a gradiente continuo gemello identico a quello dell'immagine */
  background: radial-gradient(circle at 50% 36%, #52b2dd 0%, #297da8 42%, #19608d 75%, #134e76 100%) no-repeat fixed center !important;
  background-color: #1a6390 !important;
  color: #ffffff !important;
  overflow-x: hidden;
}
.home-stage {
  min-height: 100vh;
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  padding: 20px 24px 40px;
  box-sizing: border-box;
}
.home-logo-wrap {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  margin-bottom: 22px;
}
.home-logo-img {
  width: min(340px, 80vw);
  height: auto;
  aspect-ratio: 1 / 1;
  object-fit: contain;
  /* Maschera radiale soft: sfuma gli angoli dell'immagine a zero per eliminare ogni stacco */
  -webkit-mask-image: radial-gradient(circle at center, black 55%, rgba(0,0,0,0.85) 75%, transparent 98%);
  mask-image: radial-gradient(circle at center, black 55%, rgba(0,0,0,0.85) 75%, transparent 98%);
  filter: drop-shadow(0 14px 34px rgba(10, 45, 70, 0.45));
}
.home-search {
  display: flex;
  align-items: center;
  gap: 12px;
  width: 100%;
  max-width: 620px;
  background: rgba(14, 58, 86, 0.65) !important;
  backdrop-filter: blur(18px);
  -webkit-backdrop-filter: blur(18px);
  border: 1px solid rgba(135, 220, 255, 0.38) !important;
  border-radius: 999px;
  padding: 8px 8px 8px 20px;
  box-shadow: 0 12px 36px rgba(8, 38, 60, 0.4);
  transition: all 0.2s ease;
}
.home-search:focus-within {
  border-color: #8be0ff !important;
  box-shadow: 0 0 0 3px rgba(139, 224, 255, 0.3), 0 14px 40px rgba(8, 38, 60, 0.55);
}
.home-search svg {
  width: 20px;
  height: 20px;
  color: #8be0ff !important;
  flex-shrink: 0;
}
.home-search input {
  border: none !important;
  background: transparent !important;
  padding: 8px 0;
  font-size: 15px;
  color: #ffffff !important;
  box-shadow: none !important;
  flex: 1;
}
.home-search input::placeholder {
  color: rgba(220, 245, 255, 0.7) !important;
}
.home-search button {
  padding: 10px 24px;
  font-size: 13px;
  font-weight: 700;
  border-radius: 999px;
  border: none;
  background: #4ec3f7 !important;
  color: #082d42 !important;
  box-shadow: 0 4px 14px rgba(78, 195, 247, 0.4);
  cursor: pointer;
  transition: transform 0.15s ease, background 0.15s ease;
}
.home-search button:hover {
  background: #81d4fa !important;
  transform: scale(1.03);
}
.home-grid {
  display: grid;
  grid-template-columns: repeat(3, minmax(118px, 1fr));
  gap: 14px;
  width: 100%;
  max-width: 490px;
  margin-top: 26px;
}
.home-btn {
  display: flex;
  flex-direction: column;
  align-items: center;
  justify-content: center;
  gap: 10px;
  text-decoration: none;
  color: #f0faff !important;
  background: rgba(14, 58, 86, 0.55) !important;
  backdrop-filter: blur(14px);
  -webkit-backdrop-filter: blur(14px);
  border: 1px solid rgba(135, 220, 255, 0.24) !important;
  border-radius: 18px;
  padding: 16px 12px;
  box-shadow: 0 8px 26px rgba(8, 38, 60, 0.3);
  transition: transform 0.16s ease, border-color 0.16s ease, background 0.16s ease;
}
.home-btn:hover {
  transform: translateY(-3px);
  background: rgba(22, 85, 124, 0.82) !important;
  border-color: #8be0ff !important;
  box-shadow: 0 12px 30px rgba(8, 38, 60, 0.5);
}
.home-icon {
  width: 42px;
  height: 42px;
  border-radius: 50%;
  background: rgba(26, 96, 138, 0.5);
  border: 1px solid rgba(135, 220, 255, 0.32);
  display: flex;
  align-items: center;
  justify-content: center;
  color: #7fe4ff;
}
.home-btn:hover .home-icon {
  background: rgba(78, 195, 247, 0.35);
  border-color: #7fe4ff;
}
.home-icon svg { width: 20px; height: 20px; }
.home-btn span { font-size: 13px; font-weight: 600; letter-spacing: 0.1px; }

@media (max-width: 480px) {
  .home-grid { grid-template-columns: repeat(2, 1fr); }
  .home-logo-img { width: 240px; }
}
</style>
<div class="home-stage">
  <div class="home-logo-wrap">
    <img class="home-logo-img" src="sasy://logo.png" alt="Sasy-Browser">
  </div>

  <form class="home-search" onsubmit="event.preventDefault();var q=document.getElementById('q').value.trim();if(q)send('navigate',{url:q});">
    <svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round">
      <circle cx="11" cy="11" r="7"></circle><line x1="20" y1="20" x2="16.2" y2="16.2"></line>
    </svg>
    <input id="q" type="text" placeholder="Search the web or type a URL..." autofocus>
    <button type="submit">Search</button>
  </form>

  <div class="home-grid">
    <a class="home-btn" href="sasy://search">
      <div class="home-icon"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="11" cy="11" r="7"></circle><line x1="20" y1="20" x2="16.2" y2="16.2"></line></svg></div>
      <span>Search</span>
    </a>
    <a class="home-btn" href="sasy://bookmarks">
      <div class="home-icon"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><polygon points="12 2 15.1 8.3 22 9.3 17 14.1 18.2 21 12 17.7 5.8 21 7 14.1 2 9.3 8.9 8.3 12 2"></polygon></svg></div>
      <span>Bookmarks</span>
    </a>
    <a class="home-btn" href="sasy://history">
      <div class="home-icon"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="9"></circle><polyline points="12 7 12 12 15.5 14"></polyline></svg></div>
      <span>History</span>
    </a>
    <a class="home-btn" href="sasy://downloads">
      <div class="home-icon"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"></path><polyline points="7 10 12 15 17 10"></polyline><line x1="12" y1="15" x2="12" y2="3"></line></svg></div>
      <span>Downloads</span>
    </a>
    <a class="home-btn" href="sasy://settings">
      <div class="home-icon"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="3"></circle><path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 1 1-4 0v-.09a1.65 1.65 0 0 0-1-1.51 1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 1 1 0-4h.09a1.65 1.65 0 0 0 1.51-1 1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 1 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.66.08 1.24.51 1.51 1H21a2 2 0 1 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z"></path></svg></div>
      <span>Settings</span>
    </a>
    <a class="home-btn" href="sasy://account">
      <div class="home-icon"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2"></path><circle cx="12" cy="7" r="4"></circle></svg></div>
      <span>Account</span>
    </a>
  </div>
</div>)HTML";
    return wrap_page(c, "New Tab", "home", body, "", true);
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
    if (list.empty()) {
        items = "<p class=\"muted\">No bookmarks matched.</p>";
    } else {
        for (const auto& b : list) {
            std::string eu = html_escape(b.url);
            items += "<div class=\"item\"><a class=\"item-title\" href=\"" + eu + "\">" + html_escape(b.title) + "</a>"
                     "<div class=\"item-url\">" + eu + "</div><div class=\"meta\"><span>" +
                     html_escape(format_timestamp(b.created_at)) + "</span><div class=\"actions\">"
                     "<button type=\"button\" class=\"secondary small\" data-u=\"" + eu + "\" onclick=\"send('open_ext',{url:this.dataset.u})\">Open Ext</button>"
                     "<button type=\"button\" class=\"secondary small\" data-u=\"" + eu + "\" onclick=\"send('bookmark_remove',{url:this.dataset.u})\">Remove</button>"
                     "</div></div></div>";
        }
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
    if (list.empty()) {
        items = "<p class=\"muted\">No history entries matched.</p>";
    } else {
        for (const auto& h : list) {
            std::string eu = html_escape(h.url);
            items += "<div class=\"item\"><a class=\"item-title\" href=\"" + eu + "\">" + html_escape(h.title) + "</a>"
                     "<div class=\"item-url\">" + eu + "</div><div class=\"meta\"><span>" +
                     html_escape(format_timestamp(h.visited_at)) + " &middot; Visits: " + std::to_string(h.visits) +
                     "</span><button type=\"button\" class=\"secondary small\" data-u=\"" + eu +
                     "\" onclick=\"send('history_remove',{url:this.dataset.u})\">Remove</button></div></div>";
        }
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
    if (dm.items.empty()) {
        items = "<p class=\"muted\">No downloads yet. Files save to <code>" + html_escape(dm.download_dir) + "</code>.</p>";
    } else {
        for (const auto* d : dm.items) {
            int pct = (d->total_bytes > 0) ? static_cast<int>((d->received_bytes * 100) / d->total_bytes) : 0;
            std::string sid = std::to_string(d->id);
            items += "<div class=\"item\"><div class=\"item-title\" style=\"color:var(--text)\">" + html_escape(d->filename) + "</div>"
                     "<div class=\"item-url\">" + html_escape(d->dest_path) + "</div>";
            if (d->status == DownloadStatus::Running || d->status == DownloadStatus::Paused) {
                items += "<div class=\"bar-bg\"><div class=\"bar-fill\" style=\"width:" + std::to_string(pct) + "%\"></div></div>";
            }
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
            items += "<button type=\"button\" class=\"secondary small\" onclick=\"send('dl_remove',{id:'" + sid + "'})\">Remove</button></div></div></div>";
            items += "<button type=\"button\" class=\"danger small\" onclick=\"send('dl_delete_file',{id:'" + sid + "'})\">Delete File</button>";
        }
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

static std::string render_settings_page(const BrowserConfig& c, const std::string& config_path) {
    MemoryStats mem = get_memory_stats();
    std::string body = R"HTML(
<div class="wrap">
  <div class="card">
    <h2 style="margin-top:0">Memory & Privacy</h2>
    <p class="muted">Config: <code>{{CFG}}</code></p>
    <div class="ram-grid">
      <div class="ram-box"><strong>{{TOT}} MB</strong><span>Total PSS</span></div>
      <div class="ram-box"><strong>{{UI}} MB</strong><span>UI Process</span></div>
      <div class="ram-box"><strong>{{WK}} MB</strong><span>WebKit ({{HLP}})</span></div>
    </div>
    <div class="row">
      <button type="button" onclick="send('trim_ram')">Trim RAM Now</button>
      <button type="button" class="secondary" onclick="send('clear_cookies')">Clear All Cookies</button>
      <a href="sasy://cookies"><button type="button" class="secondary">Manage Cookies by Domain</button></a>
      <a href="sasy://ai"><button type="button" class="secondary">Local AI</button></a>
      <a href="sasy://extensions"><button type="button" class="secondary">Extensions</button></a>
      <a href="sasy://permissions"><button type="button" class="secondary">Permissions</button></a>
      <a href="sasy://backup"><button type="button" class="secondary">Backup / Restore</button></a>
      <button type="button" class="secondary" onclick="location.reload()">Refresh</button>
    </div>
  </div>
  <div class="card">
    <h2 style="margin-top:0">Settings</h2>
    <label>Search Engine</label>
    <select id="se">
      <option value="mysearch" {{S_MS}}>MySearch (JSON Multi-Provider + SQLite)</option>
      <option value="duckduckgo" {{S_DDG}}>DuckDuckGo</option>
      <option value="google" {{S_G}}>Google</option>
      <option value="brave" {{S_BR}}>Brave Search</option>
      <option value="custom" {{S_CU}}>Custom (%s)</option>
    </select>
    <label>Custom Search Template</label><input id="cs" type="text" value="{{CS}}">
    <label>SearXNG JSON URL (optional, e.g. http://localhost:8888)</label><input id="sx" type="text" value="{{SX}}" placeholder="https://your-searxng-instance">
    <label>Home Page</label><input id="hu" type="text" value="{{HU}}">
    <label>Theme</label>
    <select id="th"><option value="black" {{T_B}}>Black (Chrome Dark)</option><option value="white" {{T_W}}>White (Chrome Light)</option></select>
    <label>Overscan Buffer</label>
    <select id="op">
      <option value="400" {{B4}}>400 px</option><option value="800" {{B8}}>800 px</option>
      <option value="1400" {{B14}}>1400 px</option><option value="2000" {{B20}}>2000 px</option>
    </select>
    <label>Auto-Mini Domains</label><input id="md" type="text" value="{{MD}}">
    <label>Auto-WebKit Domains</label><input id="wd" type="text" value="{{WD}}">
    <label class="check"><input id="ae" type="checkbox" {{C_AE}}>Auto-Engine per domain</label>
    <label class="check"><input id="mi" type="checkbox" {{C_MI}}>Load inline images in MiniEngine (max 12/page)</label>
    <label class="check"><input id="ts" type="checkbox" {{C_TS}}>Tab Sleeping</label>
    <label class="check"><input id="ab" type="checkbox" {{C_AB}}>Native Ad & Tracker Blocker</label>
    <label class="check"><input id="vc" type="checkbox" {{C_VC}}>Viewport Culling + Image Unloading</label>
    <label class="check"><input id="lm" type="checkbox" {{C_LM}}>Default to MiniEngine (Low-RAM)</label>
    <label class="check"><input id="js" type="checkbox" {{C_JS}}>Enable JS on external WebKit sites</label>
    <label class="check"><input id="nj" type="checkbox" {{C_NJ}}>Low-RAM JS (No JIT, applies on next WebKit launch)</label>
    <label class="check"><input id="ym" type="checkbox" {{C_YM}}>Redirect YouTube to m.youtube.com (saves RAM)</label>
    <label class="check"><input id="am" type="checkbox" {{C_AM}}>Auto-open YouTube videos in mpv</label>
    <div class="row"><button type="button" onclick="saveS()">Save Settings</button></div>
  </div>
</div>)HTML";
    replace_all(body, "{{CFG}}", html_escape(config_path));
    replace_all(body, "{{TOT}}", std::to_string(mem.total_mb));
    replace_all(body, "{{UI}}", std::to_string(mem.ui_mb));
    replace_all(body, "{{WK}}", std::to_string(mem.webkit_mb));
    replace_all(body, "{{HLP}}", std::to_string(mem.helper_count));
    replace_all(body, "{{S_MS}}", c.search_engine == "mysearch" ? "selected" : "");
    replace_all(body, "{{S_DDG}}", c.search_engine == "duckduckgo" ? "selected" : "");
    replace_all(body, "{{S_G}}", c.search_engine == "google" ? "selected" : "");
    replace_all(body, "{{S_BR}}", c.search_engine == "brave" ? "selected" : "");
    replace_all(body, "{{S_CU}}", c.search_engine == "custom" ? "selected" : "");
    replace_all(body, "{{CS}}", html_escape(c.custom_search));
    replace_all(body, "{{SX}}", html_escape(c.searxng_url));
    replace_all(body, "{{HU}}", html_escape(c.home_url));
    replace_all(body, "{{T_B}}", !is_light_theme(c) ? "selected" : "");
    replace_all(body, "{{T_W}}", is_light_theme(c) ? "selected" : "");
    replace_all(body, "{{B4}}", c.overscan_px <= 500 ? "selected" : "");
    replace_all(body, "{{B8}}", (c.overscan_px > 500 && c.overscan_px <= 1100) ? "selected" : "");
    replace_all(body, "{{B14}}", (c.overscan_px > 1100 && c.overscan_px <= 1700) ? "selected" : "");
    replace_all(body, "{{B20}}", c.overscan_px > 1700 ? "selected" : "");
    replace_all(body, "{{MD}}", html_escape(c.mini_domains));
    replace_all(body, "{{WD}}", html_escape(c.web_domains));
    replace_all(body, "{{C_AE}}", c.auto_engine ? "checked" : "");
    replace_all(body, "{{C_MI}}", c.mini_images ? "checked" : "");
    replace_all(body, "{{C_TS}}", c.tab_sleeping ? "checked" : "");
    replace_all(body, "{{C_AB}}", c.adblock_enabled ? "checked" : "");
    replace_all(body, "{{C_VC}}", c.viewport_culling ? "checked" : "");
    replace_all(body, "{{C_LM}}", c.lite_mode ? "checked" : "");
    replace_all(body, "{{C_JS}}", c.js_enabled ? "checked" : "");
    replace_all(body, "{{C_NJ}}", c.low_ram_jit ? "checked" : "");
    replace_all(body, "{{C_YM}}", c.youtube_mobile ? "checked" : "");
    replace_all(body, "{{C_AM}}", c.auto_mpv_youtube ? "checked" : "");

    return wrap_page(c, "Settings", "settings", body, R"JS(
function saveS(){send('save_settings',{
  search_engine:se.value,custom_search:cs.value,searxng_url:sx.value,home_url:hu.value,theme:th.value,overscan_px:op.value,
  mini_domains:md.value,web_domains:wd.value,auto_engine:ae.checked?'1':'0',mini_images:mi.checked?'1':'0',
  tab_sleeping:ts.checked?'1':'0',adblock_enabled:ab.checked?'1':'0',viewport_culling:vc.checked?'1':'0',
  lite_mode:lm.checked?'1':'0',js_enabled:js.checked?'1':'0',low_ram_jit:nj.checked?'1':'0',youtube_mobile:ym.checked?'1':'0',auto_mpv_youtube:am.checked?'1':'0'
});}
)JS");
}

static std::string render_account_page(const BrowserConfig& c) {
    bool has_pin = !c.pin_hash.empty();
    std::string init = html_escape(first_utf8_upper(c.account_name));
    if (!c.signed_in) {
        std::string b = "<div class=\"wrap\"><div class=\"card\" style=\"max-width:420px;margin:40px auto;text-align:center\">"
                        "<div class=\"avatar\" style=\"background:" + c.avatar_color + ";margin:0 auto 12px\">" + init + "</div>"
                        "<h2>" + html_escape(c.account_name) + "</h2>" +
                        (has_pin ? "<input id=\"lp\" type=\"password\" placeholder=\"Enter PIN\">" : "<input id=\"lp\" type=\"hidden\" value=\"\">") +
                        "<div class=\"row\" style=\"justify-content:center\"><button type=\"button\" onclick=\"send('sign_in',{pin:lp.value})\">Sign In</button></div></div></div>";
        return wrap_page(c, "Sign In", "account", b);
    }
    std::string b = "<div class=\"wrap\"><div class=\"card\"><div style=\"display:flex;align-items:center;gap:14px;margin-bottom:12px\">"
                    "<div class=\"avatar\" style=\"background:" + c.avatar_color + "\">" + init + "</div>"
                    "<div><h2 style=\"margin:0\">" + html_escape(c.account_name) + "</h2><div class=\"muted\">" +
                    html_escape(c.account_email.empty() ? "Local Profile" : c.account_email) + "</div></div></div>"
                    "<label>Name</label><input id=\"an\" value=\"" + html_escape(c.account_name) + "\">"
                    "<label>Email</label><input id=\"ae\" value=\"" + html_escape(c.account_email) + "\">"
                    "<label>Note</label><textarea id=\"ab\" rows=\"2\">" + html_escape(c.account_bio) + "</textarea>"
                    "<div class=\"row\"><button type=\"button\" onclick=\"send('save_account',{name:an.value,email:ae.value,bio:ab.value,avatar_color:'" + c.avatar_color + "'})\">Save</button>"
                    "<button type=\"button\" class=\"secondary\" onclick=\"send('sign_out')\">Sign Out</button>"
                    "<button type=\"button\" class=\"danger\" onclick=\"send('reset_account')\">Reset</button></div></div>"
                    "<div class=\"card\"><h3 style=\"margin-top:0\">PIN Security (" + std::string(has_pin ? "Enabled" : "Off") + ")</h3>"
                    "<input id=\"np\" type=\"password\" placeholder=\"New PIN (min 4 chars)\"><div class=\"row\">"
                    "<button type=\"button\" onclick=\"send('set_pin',{pin:np.value})\">Set PIN</button>" +
                    (has_pin ? "<button type=\"button\" class=\"secondary\" onclick=\"send('clear_pin')\">Remove PIN</button>" : "") + "</div></div></div>";
    return wrap_page(c, "Account", "account", b);
}


static std::string render_passwords_page(const BrowserConfig& c, AppDatabase& db) {
    std::string master = c.pin_hash.empty() ? "default_master_key" : c.pin_hash;
    auto list = list_logins(db, master);
    std::string items;
    if (list.empty()) {
        items = "<p class=\"muted\">No saved logins yet.</p>";
    } else {
        for (const auto& log : list) {
            std::string eo = html_escape(log.origin);
            std::string eu = html_escape(log.username);
            items += "<div class=\"item\"><div class=\"item-title\">" + eo + "</div>"
                     "<div class=\"item-url\">User: <strong>" + eu + "</strong> &middot; Password: <code>••••••••</code></div>"
                     "<div class=\"meta\"><span>Updated: " + format_timestamp(log.updated_at) + "</span>"
                     "<button type=\"button\" class=\"secondary small\" data-o=\"" + eo + "\" data-u=\"" + eu + "\" "
                     "onclick=\"send('delete_password',{origin:this.dataset.o,username:this.dataset.u})\">Delete</button></div></div>";
        }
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
                                 const std::string& raw_uri) {
    std::string r = parse_internal_route(raw_uri);
    if (r == "home") return render_home_page(c);
    if (r == "search") return render_search_page(c, idx, live, raw_uri);
    if (r == "bookmarks") return render_bookmarks_page(c, ud, raw_uri);
    if (r == "history") return render_history_page(c, ud, raw_uri);
    if (r == "downloads") return render_downloads_page(c, dm);
    if (r == "settings") return render_settings_page(c, config_path);
    if (r == "account") return render_account_page(c);
    if (r == "passwords") return render_passwords_page(c, const_cast<AppDatabase&>(*ud.db));
    return wrap_page(c, "Not Found", "", "<div class=\"wrap\"><div class=\"card\"><h2>Not Found</h2><a href=\"sasy://home\"><button type=\"button\">Home</button></a></div></div>");
}
