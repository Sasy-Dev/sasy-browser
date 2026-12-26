#include "local_ai.hpp"
#include "utils.hpp"

#include <glib.h>
#include <libsoup/soup.h>
#include <cctype>
#include <cstdlib>

static SoupSession* get_ai_session() {
    static SoupSession* s = nullptr;
    if (!s) {
        s = soup_session_new();
        soup_session_set_timeout(s, 60);
    }
    return s;
}

static std::string hash_key(const std::string& model, const std::string& prompt, const std::string& ctx) {
    std::string combined = model + "|" + to_lower(trim(prompt)) + "|" + ctx.substr(0, 600);
    gchar* h = g_compute_checksum_for_string(G_CHECKSUM_SHA256, combined.c_str(), -1);
    std::string out = h ? h : combined;
    g_free(h);
    return out;
}

static void append_utf8_cp(std::string& out, unsigned int cp) {
    char buf[8] = {};
    int n = g_unichar_to_utf8(static_cast<gunichar>(cp), buf);
    if (n > 0) out.append(buf, static_cast<size_t>(n));
}

static std::string extract_json_content(const std::string& raw) {
    size_t pos = raw.find("\"message\"");
    if (pos == std::string::npos) pos = 0;
    pos = raw.find("\"content\"", pos);
    if (pos == std::string::npos) return "";
    pos = raw.find(':', pos + 9);
    if (pos == std::string::npos) return "";
    pos++;
    while (pos < raw.size() && std::isspace(static_cast<unsigned char>(raw[pos]))) pos++;
    if (pos >= raw.size() || raw[pos] != '"') return "";
    pos++;

    std::string out;
    while (pos < raw.size()) {
        char c = raw[pos++];
        if (c == '"') break;
        if (c == '\\' && pos < raw.size()) {
            char e = raw[pos++];
            switch (e) {
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'u':
                    if (pos + 4 <= raw.size()) {
                        unsigned int cp = static_cast<unsigned int>(std::strtoul(raw.substr(pos, 4).c_str(), nullptr, 16));
                        pos += 4;
                        append_utf8_cp(out, cp);
                    }
                    break;
                default: out.push_back(e); break;
            }
        } else {
            out.push_back(c);
        }
    }
    return trim(out);
}

void init_local_ai(AppDatabase& db) {
    db_exec(db, "CREATE TABLE IF NOT EXISTS ai_cache ("
                "prompt_key TEXT PRIMARY KEY, "
                "prompt TEXT NOT NULL, "
                "answer TEXT NOT NULL, "
                "created_at INTEGER NOT NULL DEFAULT 0);");
}

int ai_cache_count(AppDatabase& db) { return db_count_rows(db, "ai_cache"); }
void clear_ai_cache(AppDatabase& db) { db_exec(db, "DELETE FROM ai_cache;"); }

bool get_cached_ai_answer(AppDatabase& db, const std::string& prompt_key, std::string& out_answer) {
    if (!db.handle || prompt_key.empty()) return false;
    bool found = false;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "SELECT answer FROM ai_cache WHERE prompt_key=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, prompt_key.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_ROW) { out_answer = db_col_text(stmt, 0); found = true; }
        sqlite3_finalize(stmt);
    }
    return found;
}

void save_cached_ai_answer(AppDatabase& db, const std::string& prompt_key, const std::string& prompt, const std::string& answer) {
    if (!db.handle || prompt_key.empty() || answer.empty()) return;
    gint64 now = g_get_real_time() / 1000000;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "INSERT INTO ai_cache(prompt_key,prompt,answer,created_at) VALUES(?,?,?,?) "
            "ON CONFLICT(prompt_key) DO UPDATE SET answer=excluded.answer, created_at=excluded.created_at;",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, prompt_key.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, prompt.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, answer.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 4, now);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

struct AiReqCtx {
    AppDatabase* db = nullptr;
    std::string key;
    std::string prompt;
    SoupMessage* msg = nullptr;
    AiCallback cb;
};

static void on_ai_done(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<AiReqCtx*>(user_data);
    AiResponse resp;
    GError* err = nullptr;
    GBytes* bytes = soup_session_send_and_read_finish(SOUP_SESSION(source), res, &err);
    guint status = ctx->msg ? soup_message_get_status(ctx->msg) : 0;
    if (err) {
        resp.error = std::string(err->message ? err->message : "Connection failed") +
                     " (start Ollama or llama-server locally)";
        g_error_free(err);
    } else if (bytes) {
        gsize sz = 0;
        const char* data = static_cast<const char*>(g_bytes_get_data(bytes, &sz));
        if (data && sz > 0 && status < 400) {
            resp.text = extract_json_content(std::string(data, sz));
            if (resp.text.empty()) resp.error = "Empty or unexpected response from local AI server.";
            else if (ctx->db) save_cached_ai_answer(*ctx->db, ctx->key, ctx->prompt, resp.text);
        } else {
            resp.error = "Local AI HTTP " + std::to_string(status);
        }
        g_bytes_unref(bytes);
    }
    if (ctx->msg) g_object_unref(ctx->msg);
    if (ctx->cb) ctx->cb(resp);
    delete ctx;
}

void ask_local_ai_async(AppDatabase& db, const std::string& endpoint, const std::string& model,
                        const std::string& raw_prompt, const std::string& page_context, AiCallback callback) {
    std::string prompt = trim(raw_prompt);
    if (prompt.empty()) { if (callback) callback({"", "Empty prompt.", false}); return; }

    std::string key = hash_key(model, prompt, page_context);
    std::string cached;
    if (get_cached_ai_answer(db, key, cached)) {
        if (callback) callback({cached, "", true});
        return;
    }

    std::string url = trim(endpoint);
    if (url.empty()) url = "http://127.0.0.1:11434/v1/chat/completions";
    SoupMessage* msg = soup_message_new("POST", url.c_str());
    if (!msg) { if (callback) callback({"", "Invalid AI endpoint URL.", false}); return; }

    std::string user_msg = page_context.empty()
        ? prompt
        : ("Page context:\n" + page_context.substr(0, 3500) + "\n\nQuestion:\n" + prompt);

    std::string payload =
        "{\"model\":\"" + json_escape(model.empty() ? "qwen2.5:1.5b" : model) +
        "\",\"messages\":[{\"role\":\"system\",\"content\":\"You are a concise, helpful local browser assistant.\"},"
        "{\"role\":\"user\",\"content\":\"" + json_escape(user_msg) + "\"}],\"stream\":false}";

    GBytes* body = g_bytes_new(payload.data(), payload.size());
    soup_message_set_request_body_from_bytes(msg, "application/json", body);
    g_bytes_unref(body);

    auto* ctx = new AiReqCtx{&db, key, prompt, msg, std::move(callback)};
    soup_session_send_and_read_async(get_ai_session(), msg, G_PRIORITY_DEFAULT, nullptr, on_ai_done, ctx);
}
