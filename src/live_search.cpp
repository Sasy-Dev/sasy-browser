#include "live_search.hpp"
#include "utils.hpp"

#include <libsoup/soup.h>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>

static constexpr const char* kBrowserUA =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Safari/605.1.15";

static SoupSession* get_soup_session() {
    static SoupSession* session = nullptr;
    if (!session) {
        session = soup_session_new();
        soup_session_set_user_agent(session, kBrowserUA);
        soup_session_set_timeout(session, 7);
    }
    return session;
}

// --- Minimal standalone JSON parser ---
struct JsonVal {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    std::string str;
    double num = 0.0;
    bool b = false;
    std::vector<JsonVal> arr;
    std::map<std::string, JsonVal> obj;

    const JsonVal* get(const std::string& k) const {
        if (type != Obj) return nullptr;
        auto it = obj.find(k);
        return (it == obj.end()) ? nullptr : &it->second;
    }
    std::string as_str() const { return (type == Str) ? str : ""; }
    int as_int() const { return (type == Num) ? static_cast<int>(num) : 0; }
};

struct JsonParser {
    const std::string& s;
    size_t i = 0;

    void skip_ws() { while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) i++; }

    static void append_utf8(std::string& out, unsigned int cp) {
        char buf[8] = {};
        int n = g_unichar_to_utf8(static_cast<gunichar>(cp), buf);
        if (n > 0) out.append(buf, static_cast<size_t>(n));
    }

    bool parse_str(std::string& out) {
        if (i >= s.size() || s[i] != '"') return false;
        i++;
        out.clear();
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"') return true;
            if (c == '\\' && i < s.size()) {
                char e = s[i++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u':
                        if (i + 4 <= s.size()) {
                            unsigned int cp = static_cast<unsigned int>(std::strtoul(s.substr(i, 4).c_str(), nullptr, 16));
                            i += 4;
                            append_utf8(out, cp);
                        }
                        break;
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_val(JsonVal& v, int depth = 0) {
        if (depth > 24) return false;
        skip_ws();
        if (i >= s.size()) return false;
        char c = s[i];
        if (c == '"') { v.type = JsonVal::Str; return parse_str(v.str); }
        if (c == '{') {
            v.type = JsonVal::Obj;
            i++; skip_ws();
            if (i < s.size() && s[i] == '}') { i++; return true; }
            while (i < s.size()) {
                skip_ws();
                std::string k;
                if (!parse_str(k)) return false;
                skip_ws();
                if (i >= s.size() || s[i] != ':') return false;
                i++;
                JsonVal child;
                if (!parse_val(child, depth + 1)) return false;
                v.obj[std::move(k)] = std::move(child);
                skip_ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == '}') { i++; return true; }
                return false;
            }
            return false;
        }
        if (c == '[') {
            v.type = JsonVal::Arr;
            i++; skip_ws();
            if (i < s.size() && s[i] == ']') { i++; return true; }
            while (i < s.size()) {
                JsonVal child;
                if (!parse_val(child, depth + 1)) return false;
                v.arr.push_back(std::move(child));
                skip_ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == ']') { i++; return true; }
                return false;
            }
            return false;
        }
        if (s.compare(i, 4, "true") == 0) { v.type = JsonVal::Bool; v.b = true; i += 4; return true; }
        if (s.compare(i, 5, "false") == 0) { v.type = JsonVal::Bool; v.b = false; i += 5; return true; }
        if (s.compare(i, 4, "null") == 0) { v.type = JsonVal::Null; i += 4; return true; }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            char* endp = nullptr;
            v.num = std::strtod(s.c_str() + i, &endp);
            if (endp == s.c_str() + i) return false;
            v.type = JsonVal::Num;
            i = static_cast<size_t>(endp - s.c_str());
            return true;
        }
        return false;
    }
};

static bool parse_json(const std::string& raw, JsonVal& out) {
    JsonParser p{raw, 0};
    return p.parse_val(out);
}

static std::string extract_attr(const std::string& tag, const std::string& attr_name) {
    std::string low = to_lower(tag);
    std::string needle = to_lower(attr_name) + "=";
    size_t pos = low.find(needle);
    if (pos == std::string::npos) return "";
    pos += needle.size();
    if (pos >= tag.size()) return "";
    char quote = tag[pos];
    if (quote == '"' || quote == '\'') {
        size_t end = tag.find(quote, pos + 1);
        if (end == std::string::npos) return "";
        return html_unescape(tag.substr(pos + 1, end - pos - 1));
    }
    size_t end = tag.find_first_of(" \t\r\n>", pos);
    return html_unescape(tag.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
}

static std::string unwrap_ddg_url(std::string href) {
    href = trim(href);
    if (starts_with(href, "//")) href = "https:" + href;
    if (href.find("duckduckgo.com/l/") != std::string::npos) {
        std::string t = extract_query_param(href, "uddg");
        if (!t.empty()) return t;
    }
    return href;
}

static std::string extract_next_form_params(const std::string& html) {
    size_t next_pos = html.find("value=\"Next\"");
    if (next_pos == std::string::npos) next_pos = html.find("value='Next'");
    if (next_pos == std::string::npos) return "";
    size_t form_start = html.rfind("<form", next_pos);
    size_t form_end = html.find("</form>", next_pos);
    if (form_start == std::string::npos || form_end == std::string::npos) return "";
    std::string form = html.substr(form_start, form_end - form_start);
    std::string params;
    size_t pos = 0;
    while ((pos = form.find("<input", pos)) != std::string::npos) {
        size_t tag_end = form.find('>', pos);
        if (tag_end == std::string::npos) break;
        std::string tag = form.substr(pos, tag_end - pos + 1);
        if (to_lower(extract_attr(tag, "type")) == "hidden") {
            std::string name = extract_attr(tag, "name");
            std::string val = extract_attr(tag, "value");
            if (!name.empty()) {
                if (!params.empty()) params += '&';
                params += url_encode(name) + "=" + url_encode(val);
            }
        }
        pos = tag_end + 1;
    }
    return params;
}

static void parse_ddg_html(const std::string& html, LiveSearchResponse& out) {
    out.source = "Web (DuckDuckGo)";
    const gint64 now = g_get_real_time() / 1000000;
    size_t search_pos = 0;
    while (true) {
        size_t cls_pos = html.find("result__a", search_pos);
        if (cls_pos == std::string::npos) break;
        size_t a_start = html.rfind("<a", cls_pos);
        size_t a_tag_end = html.find('>', cls_pos);
        if (a_start == std::string::npos || a_tag_end == std::string::npos || a_start > cls_pos) {
            search_pos = cls_pos + 9; continue;
        }
        size_t a_close = html.find("</a>", a_tag_end);
        if (a_close == std::string::npos) break;

        std::string href = unwrap_ddg_url(extract_attr(html.substr(a_start, a_tag_end - a_start + 1), "href"));
        std::string title = html_unescape(strip_html_tags(html.substr(a_tag_end + 1, a_close - a_tag_end - 1)));
        size_t next_cls = html.find("result__a", a_close + 4);
        size_t block_end = (next_cls == std::string::npos) ? html.size() : next_cls;
        std::string snippet;
        size_t snip_cls = html.find("result__snippet", a_close + 4);
        if (snip_cls != std::string::npos && snip_cls < block_end) {
            size_t snip_gt = html.find('>', snip_cls);
            if (snip_gt != std::string::npos && snip_gt < block_end) {
                size_t snip_end = html.find("</a>", snip_gt);
                if (snip_end == std::string::npos || snip_end > block_end) snip_end = html.find("</div>", snip_gt);
                if (snip_end != std::string::npos && snip_end <= block_end)
                    snippet = html_unescape(strip_html_tags(html.substr(snip_gt + 1, snip_end - snip_gt - 1)));
            }
        }
        if ((starts_with(href, "http://") || starts_with(href, "https://")) && !title.empty()) {
            out.results.push_back({href, title, snippet, "", 0, now});
        }
        search_pos = a_close + 4;
    }
    std::string next_p = extract_next_form_params(html);
    if (!next_p.empty()) out.next_params = "ddg:" + next_p;
}

static void parse_searxng_json(const std::string& raw, int page_num, LiveSearchResponse& out) {
    JsonVal root;
    if (!parse_json(raw, root)) return;
    const JsonVal* arr = root.get("results");
    if (!arr || arr->type != JsonVal::Arr) return;
    out.source = "SearXNG JSON";
    const gint64 now = g_get_real_time() / 1000000;
    for (const auto& item : arr->arr) {
        std::string u = item.get("url") ? item.get("url")->as_str() : "";
        std::string t = item.get("title") ? item.get("title")->as_str() : "";
        std::string c = item.get("content") ? item.get("content")->as_str() : "";
        if ((starts_with(u, "http://") || starts_with(u, "https://")) && !t.empty()) {
            out.results.push_back({u, t, c, "", 0, now});
        }
    }
    if (!out.results.empty()) out.next_params = "searx:" + std::to_string(page_num + 1);
}

static void parse_wikipedia_json(const std::string& raw, LiveSearchResponse& out) {
    JsonVal root;
    if (!parse_json(raw, root)) return;
    const JsonVal* query_obj = root.get("query");
    if (!query_obj) return;
    const JsonVal* arr = query_obj->get("search");
    if (!arr || arr->type != JsonVal::Arr) return;
    out.source = "Wikipedia JSON API";
    const gint64 now = g_get_real_time() / 1000000;
    for (const auto& item : arr->arr) {
        std::string title = item.get("title") ? item.get("title")->as_str() : "";
        std::string snip = item.get("snippet") ? strip_html_tags(html_unescape(item.get("snippet")->as_str())) : "";
        if (!title.empty()) {
            std::string slug = title;
            std::replace(slug.begin(), slug.end(), ' ', '_');
            out.results.push_back({"https://en.wikipedia.org/wiki/" + url_encode(slug),
                                   title + " - Wikipedia", snip, "", 0, now});
        }
    }
    if (const JsonVal* cont = root.get("continue")) {
        if (const JsonVal* sroff = cont->get("sroffset")) {
            if (sroff->as_int() > 0) out.next_params = "wiki:" + std::to_string(sroff->as_int());
        }
    }
}

struct LiveSearchCtx {
    std::string query;
    std::string searxng_url;
    int stage = 0; // 0 = searxng, 1 = ddg html, 2 = wikipedia json
    int page_num = 1;
    int wiki_offset = 0;
    SoupMessage* msg = nullptr;
    LiveSearchCallback callback;
};

static void dispatch_stage(LiveSearchCtx* ctx);

static void on_stage_finished(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<LiveSearchCtx*>(user_data);
    LiveSearchResponse resp;

    GError* err = nullptr;
    GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
    guint status = ctx->msg ? soup_message_get_status(ctx->msg) : 0;
    if (err) {
        resp.error = err->message ? err->message : "Network error";
        g_error_free(err);
    } else if (bytes) {
        gsize sz = 0;
        const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &sz));
        if (data && sz > 0 && status == 200) {
            std::string body(data, sz);
            if (ctx->stage == 0) parse_searxng_json(body, ctx->page_num, resp);
            else if (ctx->stage == 1) parse_ddg_html(body, resp);
            else parse_wikipedia_json(body, resp);
        }
        g_bytes_unref(bytes);
    }
    if (ctx->msg) { g_object_unref(ctx->msg); ctx->msg = nullptr; }

    if (!resp.results.empty() || ctx->stage >= 2 || ctx->query.empty()) {
        ctx->callback(resp);
        delete ctx;
        return;
    }

    ctx->stage++;
    dispatch_stage(ctx);
}

static void dispatch_stage(LiveSearchCtx* ctx) {
    if (ctx->stage == 0) {
        if (!starts_with(ctx->searxng_url, "http://") && !starts_with(ctx->searxng_url, "https://")) {
            ctx->stage = 1;
        } else {
            std::string base = ctx->searxng_url;
            while (!base.empty() && base.back() == '/') base.pop_back();
            std::string url = base + "/search?q=" + url_encode(ctx->query) +
                              "&format=json&pageno=" + std::to_string(ctx->page_num);
            ctx->msg = soup_message_new("GET", url.c_str());
            soup_session_send_and_read_async(get_soup_session(), ctx->msg, G_PRIORITY_DEFAULT, nullptr, on_stage_finished, ctx);
            return;
        }
    }
    if (ctx->stage == 1) {
        std::string url = "https://html.duckduckgo.com/html/?q=" + url_encode(ctx->query);
        ctx->msg = soup_message_new("GET", url.c_str());
        soup_session_send_and_read_async(get_soup_session(), ctx->msg, G_PRIORITY_DEFAULT, nullptr, on_stage_finished, ctx);
        return;
    }
    std::string wiki_url = "https://en.wikipedia.org/w/api.php?action=query&list=search&srlimit=50&format=json&sroffset=" +
                           std::to_string(ctx->wiki_offset) + "&srsearch=" + url_encode(ctx->query);
    ctx->msg = soup_message_new("GET", wiki_url.c_str());
    soup_session_send_and_read_async(get_soup_session(), ctx->msg, G_PRIORITY_DEFAULT, nullptr, on_stage_finished, ctx);
}

void fetch_live_search_async(const std::string& query,
                             const std::string& next_params,
                             const std::string& searxng_url,
                             LiveSearchCallback callback) {
    auto* ctx = new LiveSearchCtx();
    ctx->query = trim(query);
    ctx->searxng_url = trim(searxng_url);
    ctx->callback = std::move(callback);

    if (starts_with(next_params, "searx:")) {
        ctx->stage = 0;
        ctx->page_num = std::max(1, std::atoi(next_params.substr(6).c_str()));
        dispatch_stage(ctx);
        return;
    }
    if (starts_with(next_params, "ddg:")) {
        ctx->stage = 1;
        std::string body_str = next_params.substr(4);
        ctx->msg = soup_message_new("POST", "https://html.duckduckgo.com/html/");
        GBytes* body = g_bytes_new(body_str.data(), body_str.size());
        soup_message_set_request_body_from_bytes(ctx->msg, "application/x-www-form-urlencoded", body);
        g_bytes_unref(body);
        soup_session_send_and_read_async(get_soup_session(), ctx->msg, G_PRIORITY_DEFAULT, nullptr, on_stage_finished, ctx);
        return;
    }
    if (starts_with(next_params, "wiki:")) {
        ctx->stage = 2;
        ctx->wiki_offset = std::max(0, std::atoi(next_params.substr(5).c_str()));
        dispatch_stage(ctx);
        return;
    }

    dispatch_stage(ctx);
}
