#include "extensions.hpp"
#include "config.hpp"
#include "json.hpp"
#include "utils.hpp"

#include <glib.h>
#include <algorithm>
#include <cstdio>
#include <sstream>

static bool is_safe_name(const std::string& name) {
    return !name.empty() && name.find('/') == std::string::npos &&
           name.find('\\') == std::string::npos && name.find("..") == std::string::npos;
}

static bool is_safe_rel_path(const std::string& rel) {
    return !rel.empty() && rel[0] != '/' && rel.find('\\') == std::string::npos &&
           rel.find("..") == std::string::npos;
}

static bool ends_with(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

void init_ext_storage(AppDatabase& db) {
    db_exec(db, "CREATE TABLE IF NOT EXISTS ext_storage ("
                "ext_id TEXT NOT NULL, key TEXT NOT NULL, val TEXT NOT NULL, "
                "PRIMARY KEY (ext_id, key));");
}

void ext_storage_set(AppDatabase& db, const std::string& ext_id, const std::string& key, const std::string& val) {
    if (!db.handle || ext_id.empty() || key.empty()) return;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "INSERT INTO ext_storage(ext_id,key,val) VALUES(?,?,?) "
            "ON CONFLICT(ext_id,key) DO UPDATE SET val=excluded.val;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, ext_id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, key.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, val.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

void ext_storage_remove(AppDatabase& db, const std::string& ext_id, const std::string& key) {
    if (!db.handle || ext_id.empty() || key.empty()) return;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "DELETE FROM ext_storage WHERE ext_id=? AND key=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, ext_id.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, key.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

std::string ext_storage_dump_json(AppDatabase& db) {
    if (!db.handle) return "{}";
    std::string json = "{";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "SELECT ext_id,key,val FROM ext_storage ORDER BY ext_id ASC;", -1, &stmt, nullptr) == SQLITE_OK) {
        std::string cur_ext;
        bool first_ext = true, first_key = true;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            std::string eid = db_col_text(stmt, 0), k = db_col_text(stmt, 1), v = db_col_text(stmt, 2);
            if (eid != cur_ext) {
                if (!cur_ext.empty()) json += "}";
                if (!first_ext) json += ",";
                first_ext = false; first_key = true; cur_ext = eid;
                json += "\"" + json_escape(eid) + "\":{";
            }
            if (!first_key) json += ",";
            first_key = false;
            json += "\"" + json_escape(k) + "\":\"" + json_escape(v) + "\"";
        }
        if (!cur_ext.empty()) json += "}";
        sqlite3_finalize(stmt);
    }
    json += "}";
    return json;
}

std::string get_extensions_dir() {
    std::string dir = get_config_dir() + "/extensions";
    g_mkdir_with_parents(dir.c_str(), 0700);
    return dir;
}

std::vector<ExtensionEntry> list_extensions() {
    std::vector<ExtensionEntry> out;
    std::string dir_path = get_extensions_dir();
    GDir* dir = g_dir_open(dir_path.c_str(), 0, nullptr);
    if (!dir) return out;
    const gchar* name = nullptr;
    while ((name = g_dir_read_name(dir)) != nullptr) {
        std::string f = name;
        std::string full = dir_path + "/" + f;
        if (g_file_test(full.c_str(), G_FILE_TEST_IS_DIR)) {
            std::string mf = full + "/manifest.json";
            gchar* data = nullptr; gsize len = 0;
            if (g_file_get_contents(mf.c_str(), &data, &len, nullptr)) {
                JsonVal root;
                std::string dname = f, ver = "1.0";
                if (parse_json(std::string(data, len), root)) {
                    if (const JsonVal* n = root.get("name")) if (!n->as_str().empty()) dname = n->as_str();
                    if (const JsonVal* v = root.get("version")) if (!v->as_str().empty()) ver = v->as_str();
                }
                g_free(data);
                bool enabled = !g_file_test((full + "/.disabled").c_str(), G_FILE_TEST_EXISTS);
                out.push_back({f, dname, ver, "webext", true, enabled});
            }
        } else if (ends_with(f, ".js")) out.push_back({f, f, "", "js", false, true});
        else if (ends_with(f, ".css")) out.push_back({f, f, "", "css", false, true});
        else if (ends_with(f, ".js.disabled")) out.push_back({f, f, "", "js", false, false});
        else if (ends_with(f, ".css.disabled")) out.push_back({f, f, "", "css", false, false});
    }
    g_dir_close(dir);
    std::sort(out.begin(), out.end(), [](const ExtensionEntry& a, const ExtensionEntry& b) { return a.id < b.id; });
    return out;
}

bool save_extension_file(const std::string& raw_name, const std::string& content) {
    std::string name = trim(raw_name);
    if (!is_safe_name(name) || (!ends_with(name, ".js") && !ends_with(name, ".css"))) return false;
    std::string full = get_extensions_dir() + "/" + name;
    return g_file_set_contents(full.c_str(), content.c_str(), static_cast<gssize>(content.size()), nullptr) != FALSE;
}

bool toggle_extension_entry(const std::string& id) {
    if (!is_safe_name(id)) return false;
    std::string dir = get_extensions_dir();
    std::string full = dir + "/" + id;
    if (g_file_test(full.c_str(), G_FILE_TEST_IS_DIR)) {
        std::string marker = full + "/.disabled";
        if (g_file_test(marker.c_str(), G_FILE_TEST_EXISTS)) return std::remove(marker.c_str()) == 0;
        return g_file_set_contents(marker.c_str(), "1", 1, nullptr) != FALSE;
    }
    std::string dst;
    if (ends_with(id, ".disabled")) dst = dir + "/" + id.substr(0, id.size() - 9);
    else if (ends_with(id, ".js") || ends_with(id, ".css")) dst = full + ".disabled";
    else return false;
    return std::rename(full.c_str(), dst.c_str()) == 0;
}

static void remove_dir_recursive(const std::string& path) {
    GDir* d = g_dir_open(path.c_str(), 0, nullptr);
    if (d) {
        const gchar* n = nullptr;
        while ((n = g_dir_read_name(d)) != nullptr) {
            std::string sub = path + "/" + n;
            if (g_file_test(sub.c_str(), G_FILE_TEST_IS_DIR)) remove_dir_recursive(sub);
            else std::remove(sub.c_str());
        }
        g_dir_close(d);
    }
    std::remove(path.c_str());
}

bool delete_extension_entry(const std::string& id) {
    if (!is_safe_name(id)) return false;
    std::string full = get_extensions_dir() + "/" + id;
    if (g_file_test(full.c_str(), G_FILE_TEST_IS_DIR)) { remove_dir_recursive(full); return true; }
    return std::remove(full.c_str()) == 0;
}

static std::vector<std::string> convert_match_patterns(const std::vector<std::string>& raw_matches) {
    std::vector<std::string> out;
    for (const auto& m : raw_matches) {
        std::string s = trim(m);
        if (s == "<all_urls>" || s == "*") { out.push_back("http://*/*"); out.push_back("https://*/*"); }
        else if (starts_with(s, "*://")) { out.push_back("http://" + s.substr(4)); out.push_back("https://" + s.substr(4)); }
        else if (starts_with(s, "http://") || starts_with(s, "https://")) out.push_back(s);
    }
    if (out.empty()) { out.push_back("http://*/*"); out.push_back("https://*/*"); }
    return out;
}

static void inject_style(WebKitUserContentManager* ucm, const char* css, const std::vector<std::string>& allow) {
    std::vector<const gchar*> ptrs;
    for (const auto& a : allow) ptrs.push_back(a.c_str());
    ptrs.push_back(nullptr);
    WebKitUserStyleSheet* ss = webkit_user_style_sheet_new(
        css, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_STYLE_LEVEL_USER, ptrs.data(), nullptr);
    webkit_user_content_manager_add_style_sheet(ucm, ss);
    webkit_user_style_sheet_unref(ss);
}

static void inject_script(WebKitUserContentManager* ucm, const char* js, bool at_start, const std::vector<std::string>& allow) {
    std::vector<const gchar*> ptrs;
    for (const auto& a : allow) ptrs.push_back(a.c_str());
    ptrs.push_back(nullptr);
    WebKitUserScript* sc = webkit_user_script_new(
        js, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME,
        at_start ? WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START : WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END,
        ptrs.data(), nullptr);
    webkit_user_content_manager_add_script(ucm, sc);
    webkit_user_script_unref(sc);
}

void inject_enabled_extensions(WebKitUserContentManager* ucm, AppDatabase& db) {
    if (!ucm) return;
    auto exts = list_extensions();
    bool any_enabled = false;
    for (const auto& e : exts) if (e.enabled) { any_enabled = true; break; }
    if (!any_enabled) return;

    std::vector<std::string> all_web = { "http://*/*", "https://*/*" };
    std::string shim =
        "window.__sasyStore=" + ext_storage_dump_json(db) + ";\n"
        "window.__sasyPost=function(p){try{window.webkit.messageHandlers.sasyext.postMessage(p);}catch(e){}};\n"
        "window.__sasyMakeApi=function(eid,mf){\n"
        "  if(!window.__sasyStore[eid])window.__sasyStore[eid]={};\n"
        "  return {\n"
        "    runtime:{getManifest:function(){return mf||{name:eid,version:'1.0'};},id:eid,sendMessage:function(m,cb){if(cb)cb({});}},\n"
        "    tabs:{create:function(o){if(o&&o.url)window.__sasyPost('a=open&u='+encodeURIComponent(o.url));}},\n"
        "    storage:{local:{\n"
        "      get:function(keys,cb){var st=window.__sasyStore[eid]||{},res={};if(!keys){res=Object.assign({},st);}else if(typeof keys==='string'){if(st[keys]!==undefined)try{res[keys]=JSON.parse(st[keys]);}catch(e){res[keys]=st[keys];}}else if(Array.isArray(keys)){keys.forEach(function(k){if(st[k]!==undefined)try{res[k]=JSON.parse(st[k]);}catch(e){res[k]=st[k];}});}else{Object.keys(keys).forEach(function(k){if(st[k]!==undefined)try{res[k]=JSON.parse(st[k]);}catch(e){res[k]=st[k];}else res[k]=keys[k];});}if(cb)cb(res);return Promise.resolve(res);},\n"
        "      set:function(obj,cb){var st=window.__sasyStore[eid];Object.keys(obj).forEach(function(k){var v=JSON.stringify(obj[k]);st[k]=v;window.__sasyPost('a=set&e='+encodeURIComponent(eid)+'&k='+encodeURIComponent(k)+'&v='+encodeURIComponent(v));});if(cb)cb();return Promise.resolve();},\n"
        "      remove:function(keys,cb){var arr=Array.isArray(keys)?keys:[keys];arr.forEach(function(k){delete window.__sasyStore[eid][k];window.__sasyPost('a=rm&e='+encodeURIComponent(eid)+'&k='+encodeURIComponent(k));});if(cb)cb();return Promise.resolve();}\n"
        "    }}\n"
        "  };\n"
        "};\n"
        "window.chrome=window.__sasyMakeApi('default',{name:'Sasy-Ext'});\n"
        "window.browser=window.chrome;\n"
        "window.GM_getValue=function(k,d){var st=window.__sasyStore['gm']||{};if(st[k]===undefined)return d;try{return JSON.parse(st[k]);}catch(e){return st[k];}};\n"
        "window.GM_setValue=function(k,v){if(!window.__sasyStore['gm'])window.__sasyStore['gm']={};var j=JSON.stringify(v);window.__sasyStore['gm'][k]=j;window.__sasyPost('a=set&e=gm&k='+encodeURIComponent(k)+'&v='+encodeURIComponent(j));};\n"
        "window.GM_deleteValue=function(k){if(window.__sasyStore['gm'])delete window.__sasyStore['gm'][k];window.__sasyPost('a=rm&e=gm&k='+encodeURIComponent(k));};\n"
        "window.GM_addStyle=function(css){var s=document.createElement('style');s.textContent=css;(document.head||document.documentElement).appendChild(s);};\n"
        "window.GM_openInTab=function(u){window.__sasyPost('a=open&u='+encodeURIComponent(u));};\n";
    inject_script(ucm, shim.c_str(), true, all_web);
    // Form submit listener for password capture & save prompt
    std::string form_js =
        "(function(){"
        "if(window.__sasyFormIntercept)return;window.__sasyFormIntercept=true;"
        "document.addEventListener('submit',function(e){"
        "  var form=e.target;"
        "  var pw=form.querySelector('input[type=\"password\"]');"
        "  if(!pw||!pw.value)return;"
        "  var uField=form.querySelector('input[type=\"email\"],input[name*=\"user\" i],input[name*=\"mail\" i],input[name*=\"login\" i],input[autocomplete=\"username\"]');"
        "  var u=uField?uField.value:'';"
        "  if(!u){var t=form.querySelector('input[type=\"text\"]');if(t)u=t.value;}"
        "  if(u&&pw.value){"
        "    var post='action=prompt_save_login&origin='+encodeURIComponent(location.origin)+'&u='+encodeURIComponent(u)+'&p='+encodeURIComponent(pw.value);"
        "    try{window.webkit.messageHandlers.sasy.postMessage(post);}catch(err){}"
        "  }"
        "},true);"
        "})();";
    inject_script(ucm, form_js.c_str(), false, { "http://*/*", "https://*/*" });

    std::string dir = get_extensions_dir();
    for (const auto& ext : exts) {
        if (!ext.enabled) continue;
        std::string full = dir + "/" + ext.id;
        if (!ext.is_dir) {
            gchar* contents = nullptr; gsize len = 0;
            if (!g_file_get_contents(full.c_str(), &contents, &len, nullptr)) continue;
            if (len > 0) {
                std::vector<std::string> raw_matches;
                std::stringstream ss(std::string(contents, std::min<gsize>(len, 2048)));
                std::string line;
                while (std::getline(ss, line)) {
                    size_t mp = line.find("@match");
                    if (mp != std::string::npos) raw_matches.push_back(trim(line.substr(mp + 6)));
                }
                auto allow = convert_match_patterns(raw_matches);
                if (ext.type == "css") inject_style(ucm, contents, allow);
                else inject_script(ucm, contents, false, allow);
            }
            g_free(contents);
            continue;
        }

        gchar* mdata = nullptr; gsize mlen = 0;
        if (!g_file_get_contents((full + "/manifest.json").c_str(), &mdata, &mlen, nullptr)) continue;
        std::string mf_raw(mdata, mlen); g_free(mdata);
        JsonVal root;
        if (!parse_json(mf_raw, root)) continue;
        const JsonVal* cs = root.get("content_scripts");
        if (!cs || cs->type != JsonVal::Arr) continue;

        for (const auto& item : cs->arr) {
            std::vector<std::string> raw_matches;
            if (const JsonVal* m = item.get("matches")) {
                if (m->type == JsonVal::Arr) for (const auto& mv : m->arr) raw_matches.push_back(mv.as_str());
            }
            auto allow = convert_match_patterns(raw_matches);
            bool at_start = (item.get("run_at") && item.get("run_at")->as_str() == "document_start");

            if (const JsonVal* css_arr = item.get("css")) {
                if (css_arr->type == JsonVal::Arr) {
                    for (const auto& cf : css_arr->arr) {
                        std::string rel = cf.as_str();
                        if (!is_safe_rel_path(rel)) continue;
                        gchar* ctxt = nullptr; gsize clen = 0;
                        if (g_file_get_contents((full + "/" + rel).c_str(), &ctxt, &clen, nullptr)) {
                            if (clen > 0) inject_style(ucm, ctxt, allow);
                            g_free(ctxt);
                        }
                    }
                }
            }
            if (const JsonVal* js_arr = item.get("js")) {
                if (js_arr->type == JsonVal::Arr) {
                    for (const auto& jf : js_arr->arr) {
                        std::string rel = jf.as_str();
                        if (!is_safe_rel_path(rel)) continue;
                        gchar* jtxt = nullptr; gsize jlen = 0;
                        if (g_file_get_contents((full + "/" + rel).c_str(), &jtxt, &jlen, nullptr)) {
                            if (jlen > 0) {
                                std::string wrapped = "(function(){const chrome=window.__sasyMakeApi(\"" +
                                    json_escape(ext.id) + "\"," + mf_raw + ");const browser=chrome;\n" +
                                    std::string(jtxt, jlen) + "\n})();";
                                inject_script(ucm, wrapped.c_str(), at_start, allow);
                            }
                            g_free(jtxt);
                        }
                    }
                }
            }
        }
    }
}
