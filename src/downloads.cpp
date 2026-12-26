#include "notify.hpp"
#include "downloads.hpp"
#include "utils.hpp"

#include <libsoup/soup.h>
#include <sys/stat.h>
#include <algorithm>
#include <cstdio>

static constexpr gssize kChunkSize = 32 * 1024;
static constexpr gint64 kDbSyncStep = 512 * 1024;
static constexpr const char* kDownloadUA = "Mozilla/5.0 (X11; Linux x86_64) Sasy-Browser/1.0";

static SoupSession* get_download_session() {
    static SoupSession* session = nullptr;
    if (!session) {
        session = soup_session_new();
        soup_session_set_user_agent(session, kDownloadUA);
        soup_session_set_timeout(session, 30);
    }
    return session;
}

static std::string detect_download_dir() {
    const char* xdg_dl = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    if (xdg_dl && *xdg_dl) { g_mkdir_with_parents(xdg_dl, 0755); return xdg_dl; }
    const char* home = g_get_home_dir();
    std::string fallback = std::string(home ? home : ".") + "/Downloads";
    g_mkdir_with_parents(fallback.c_str(), 0755);
    return fallback;
}

static std::string sanitize_filename(std::string name) {
    name = trim(url_decode(name));
    size_t q = name.find_first_of("?#");
    if (q != std::string::npos) name = name.substr(0, q);
    for (char& c : name) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|' ||
            static_cast<unsigned char>(c) < 0x20) c = '_';
    }
    name = trim(name);
    if (name.empty() || name == "." || name == "..") return "download.bin";
    if (name.size() > 140) name.resize(140);
    return name;
}

static std::string filename_from_url(const std::string& url) {
    size_t scheme = url.find("://");
    size_t path_start = (scheme == std::string::npos) ? 0 : url.find('/', scheme + 3);
    if (path_start == std::string::npos) return "download.html";
    std::string path = url.substr(path_start);
    size_t q = path.find_first_of("?#");
    if (q != std::string::npos) path = path.substr(0, q);
    size_t slash = path.rfind('/');
    std::string leaf = (slash == std::string::npos) ? path : path.substr(slash + 1);
    return sanitize_filename(leaf.empty() ? "download.html" : leaf);
}

static std::string unique_path(const std::string& dir, const std::string& filename) {
    std::string candidate = dir + "/" + filename;
    if (!g_file_test(candidate.c_str(), G_FILE_TEST_EXISTS)) return candidate;
    std::string stem = filename, ext;
    size_t dot = filename.rfind('.');
    if (dot != std::string::npos && dot > 0) { stem = filename.substr(0, dot); ext = filename.substr(dot); }
    for (int i = 1; i < 9999; ++i) {
        std::string next = dir + "/" + stem + " (" + std::to_string(i) + ")" + ext;
        if (!g_file_test(next.c_str(), G_FILE_TEST_EXISTS)) return next;
    }
    return candidate;
}

static DownloadItem* find_item(DownloadManager& dm, int id) {
    for (DownloadItem* it : dm.items) if (it->id == id) return it;
    return nullptr;
}

static void db_sync_item(const DownloadManager& dm, const DownloadItem* it) {
    if (!dm.db || !dm.db->handle || !it) return;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(dm.db->handle,
            "UPDATE downloads SET received_bytes=?, total_bytes=?, status=?, error=? WHERE id=?;",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(stmt, 1, it->received_bytes);
        sqlite3_bind_int64(stmt, 2, it->total_bytes);
        sqlite3_bind_int(stmt, 3, static_cast<int>(it->status));
        sqlite3_bind_text(stmt, 4, it->error.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 5, it->id);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

struct StreamCtx {
    DownloadManager* dm = nullptr;
    SoupMessage* msg = nullptr;
    GInputStream* stream = nullptr;
    GCancellable* cancellable = nullptr;
    FILE* file = nullptr;
    char buffer[kChunkSize];
    int item_id = 0;
    gint64 resume_offset = 0;
    gint64 last_db_sync = 0;
};

static void cleanup_stream_ctx(StreamCtx* ctx) {
    if (ctx->file) { std::fclose(ctx->file); ctx->file = nullptr; }
    if (ctx->stream) { g_object_unref(ctx->stream); ctx->stream = nullptr; }
    if (ctx->msg) { g_object_unref(ctx->msg); ctx->msg = nullptr; }
    if (ctx->cancellable) { g_object_unref(ctx->cancellable); ctx->cancellable = nullptr; }
    delete ctx;
}

static void notify_change(DownloadManager* dm, int id) {
    if (dm && dm->alive && dm->on_changed) dm->on_changed(id);
}

static void on_chunk_read(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<StreamCtx*>(user_data);
    GError* err = nullptr;
    gssize n = g_input_stream_read_finish(G_INPUT_STREAM(source), res, &err);

    if (err) {
        bool cancelled = g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED);
        std::string msg = err->message ? err->message : "Read failed";
        g_error_free(err);
        if (ctx->dm && ctx->dm->alive) {
            if (DownloadItem* it = find_item(*ctx->dm, ctx->item_id)) {
                if (!cancelled) { it->status = DownloadStatus::Failed; it->error = msg; }
                if (it->cancellable) { g_object_unref(it->cancellable); it->cancellable = nullptr; }
                db_sync_item(*ctx->dm, it);
            }
            if (!cancelled) notify_change(ctx->dm, ctx->item_id);
        }
        cleanup_stream_ctx(ctx);
        return;
    }

    if (n == 0) {
        if (ctx->dm && ctx->dm->alive) {
            if (DownloadItem* it = find_item(*ctx->dm, ctx->item_id)) {
                it->status = DownloadStatus::Done;
                if (it->cancellable) { g_object_unref(it->cancellable); it->cancellable = nullptr; }
                db_sync_item(*ctx->dm, it);
            }
            notify_change(ctx->dm, ctx->item_id);
        }
        cleanup_stream_ctx(ctx);
        return;
    }

    if (ctx->file) std::fwrite(ctx->buffer, 1, static_cast<size_t>(n), ctx->file);
    if (ctx->dm && ctx->dm->alive) {
        if (DownloadItem* it = find_item(*ctx->dm, ctx->item_id)) {
            it->received_bytes += n;
            if (it->received_bytes - ctx->last_db_sync >= kDbSyncStep) {
                ctx->last_db_sync = it->received_bytes;
                db_sync_item(*ctx->dm, it);
            }
        }
    }

    g_input_stream_read_async(
        ctx->stream, ctx->buffer, kChunkSize, G_PRIORITY_DEFAULT, ctx->cancellable, on_chunk_read, ctx);
}

static void on_headers_ready(GObject* source, GAsyncResult* res, gpointer user_data) {
    auto* ctx = static_cast<StreamCtx*>(user_data);
    GError* err = nullptr;
    GInputStream* stream = soup_session_send_finish(SOUP_SESSION(source), res, &err);

    if (err || !stream) {
        bool cancelled = err && g_error_matches(err, G_IO_ERROR, G_IO_ERROR_CANCELLED);
        std::string msg = err && err->message ? err->message : "Connection failed";
        if (err) g_error_free(err);
        if (!cancelled && ctx->dm && ctx->dm->alive) {
            if (DownloadItem* it = find_item(*ctx->dm, ctx->item_id)) {
                it->status = DownloadStatus::Failed; it->error = msg;
                if (it->cancellable) { g_object_unref(it->cancellable); it->cancellable = nullptr; }
                db_sync_item(*ctx->dm, it);
            }
            notify_change(ctx->dm, ctx->item_id);
        }
        cleanup_stream_ctx(ctx);
        return;
    }

    ctx->stream = stream;
    guint status = soup_message_get_status(ctx->msg);

    if (status == 416 && ctx->resume_offset > 0) {
        if (ctx->dm && ctx->dm->alive) {
            if (DownloadItem* it = find_item(*ctx->dm, ctx->item_id)) {
                it->status = DownloadStatus::Done;
                it->total_bytes = it->received_bytes;
                if (it->cancellable) { g_object_unref(it->cancellable); it->cancellable = nullptr; }
                db_sync_item(*ctx->dm, it);
            }
            notify_change(ctx->dm, ctx->item_id);
        }
        cleanup_stream_ctx(ctx);
        return;
    }

    if (status >= 400) {
        if (ctx->dm && ctx->dm->alive) {
            if (DownloadItem* it = find_item(*ctx->dm, ctx->item_id)) {
                it->status = DownloadStatus::Failed;
                it->error = "HTTP " + std::to_string(status);
                if (it->cancellable) { g_object_unref(it->cancellable); it->cancellable = nullptr; }
                db_sync_item(*ctx->dm, it);
            }
            notify_change(ctx->dm, ctx->item_id);
        }
        cleanup_stream_ctx(ctx);
        return;
    }

    SoupMessageHeaders* hdrs = soup_message_get_response_headers(ctx->msg);
    bool append_mode = (status == 206 && ctx->resume_offset > 0);
    gint64 total = -1;
    if (append_mode && hdrs) {
        goffset start = 0, end = 0, full_len = -1;
        if (soup_message_headers_get_content_range(hdrs, &start, &end, &full_len) && full_len > 0) {
            total = full_len;
        }
    } else if (hdrs) {
        goffset clen = soup_message_headers_get_content_length(hdrs);
        if (clen > 0) total = clen;
    }

    std::string dest_path;
    if (ctx->dm && ctx->dm->alive) {
        if (DownloadItem* it = find_item(*ctx->dm, ctx->item_id)) {
            if (!append_mode) it->received_bytes = 0;
            if (total > 0) it->total_bytes = total;
            dest_path = it->dest_path;
            db_sync_item(*ctx->dm, it);
        }
    }

    ctx->file = dest_path.empty() ? nullptr : std::fopen(dest_path.c_str(), append_mode ? "ab" : "wb");
    if (!ctx->file) {
        if (ctx->dm && ctx->dm->alive) {
            if (DownloadItem* it = find_item(*ctx->dm, ctx->item_id)) {
                it->status = DownloadStatus::Failed; it->error = "Cannot write file";
                if (it->cancellable) { g_object_unref(it->cancellable); it->cancellable = nullptr; }
                db_sync_item(*ctx->dm, it);
            }
            notify_change(ctx->dm, ctx->item_id);
        }
        cleanup_stream_ctx(ctx);
        return;
    }

    g_input_stream_read_async(
        ctx->stream, ctx->buffer, kChunkSize, G_PRIORITY_DEFAULT, ctx->cancellable, on_chunk_read, ctx);
}

static void launch_item_transfer(DownloadManager& dm, DownloadItem* item, gint64 resume_offset) {
    SoupMessage* msg = soup_message_new("GET", item->url.c_str());
    if (!msg) return;

    if (resume_offset > 0) {
        std::string range = "bytes=" + std::to_string(resume_offset) + "-";
        soup_message_headers_append(soup_message_get_request_headers(msg), "Range", range.c_str());
    }

    item->status = DownloadStatus::Running;
    item->error.clear();
    if (item->cancellable) g_object_unref(item->cancellable);
    item->cancellable = g_cancellable_new();
    db_sync_item(dm, item);

    auto* ctx = new StreamCtx();
    ctx->dm = &dm;
    ctx->item_id = item->id;
    ctx->msg = msg;
    ctx->resume_offset = resume_offset;
    ctx->last_db_sync = resume_offset;
    ctx->cancellable = G_CANCELLABLE(g_object_ref(item->cancellable));

    notify_change(&dm, item->id);
    soup_session_send_async(
        get_download_session(), msg, G_PRIORITY_DEFAULT, ctx->cancellable, on_headers_ready, ctx);
}

void init_download_manager(DownloadManager& dm, AppDatabase& db, std::function<void(int id)> on_changed) {
    dm.db = &db;
    dm.download_dir = detect_download_dir();
    dm.on_changed = std::move(on_changed);
    dm.alive = true;
    dm.items.clear();

    if (!db.handle) return;
    db_exec(db, "UPDATE downloads SET status=1 WHERE status=0;"); // Pause interrupted downloads cleanly

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "SELECT id, url, filename, dest_path, received_bytes, total_bytes, status, error "
            "FROM downloads ORDER BY id DESC;", -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            auto* it = new DownloadItem();
            it->id = sqlite3_column_int(stmt, 0);
            it->url = db_col_text(stmt, 1);
            it->filename = db_col_text(stmt, 2);
            it->dest_path = db_col_text(stmt, 3);
            it->received_bytes = sqlite3_column_int64(stmt, 4);
            it->total_bytes = sqlite3_column_int64(stmt, 5);
            int st = sqlite3_column_int(stmt, 6);
            it->status = (st >= 0 && st <= 4) ? static_cast<DownloadStatus>(st) : DownloadStatus::Failed;
            it->error = db_col_text(stmt, 7);
            dm.items.push_back(it);
        }
        sqlite3_finalize(stmt);
    }
}

void free_download_manager(DownloadManager& dm) {
    dm.alive = false;
    for (DownloadItem* it : dm.items) {
        if (it->status == DownloadStatus::Running) {
            it->status = DownloadStatus::Paused;
            db_sync_item(dm, it);
        }
        if (it->cancellable) {
            g_cancellable_cancel(it->cancellable);
            g_object_unref(it->cancellable);
            it->cancellable = nullptr;
        }
        delete it;
    }
    dm.items.clear();
}

int start_download(DownloadManager& dm, const std::string& raw_url, const std::string& suggested_name) {
    std::string url = trim(raw_url);
    if ((!starts_with(url, "http://") && !starts_with(url, "https://")) || !dm.db || !dm.db->handle) return -1;

    std::string fname = suggested_name.empty() ? filename_from_url(url) : sanitize_filename(suggested_name);
    std::string dest = unique_path(dm.download_dir, fname);
    size_t slash = dest.rfind('/');
    if (slash != std::string::npos) fname = dest.substr(slash + 1);

    int new_id = 0;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(dm.db->handle,
            "INSERT INTO downloads(url,filename,dest_path,received_bytes,total_bytes,status,error) "
            "VALUES(?,?,?,0,-1,0,'');", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, fname.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, dest.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) == SQLITE_DONE) new_id = static_cast<int>(sqlite3_last_insert_rowid(dm.db->handle));
        sqlite3_finalize(stmt);
    }
    if (new_id <= 0) return -1;

    auto* item = new DownloadItem();
    item->id = new_id;
    item->url = url;
    item->filename = fname;
    item->dest_path = dest;
    dm.items.insert(dm.items.begin(), item);

    launch_item_transfer(dm, item, 0);
    return new_id;
}

void pause_download(DownloadManager& dm, int id) {
    if (DownloadItem* it = find_item(dm, id)) {
        if (it->status == DownloadStatus::Running) {
            it->status = DownloadStatus::Paused;
            if (it->cancellable) {
                g_cancellable_cancel(it->cancellable);
                g_object_unref(it->cancellable);
                it->cancellable = nullptr;
            }
            db_sync_item(dm, it);
            notify_change(&dm, id);
        }
    }
}

void resume_download(DownloadManager& dm, int id) {
    if (DownloadItem* it = find_item(dm, id)) {
        if (it->status == DownloadStatus::Paused || it->status == DownloadStatus::Failed ||
            it->status == DownloadStatus::Cancelled) {
            struct stat st{};
            gint64 disk_size = (::stat(it->dest_path.c_str(), &st) == 0 && st.st_size > 0)
                ? static_cast<gint64>(st.st_size) : 0;
            it->received_bytes = disk_size;
            launch_item_transfer(dm, it, disk_size);
        }
    }
}

void cancel_download(DownloadManager& dm, int id) {
    if (DownloadItem* it = find_item(dm, id)) {
        if (it->status == DownloadStatus::Running || it->status == DownloadStatus::Paused) {
            it->status = DownloadStatus::Cancelled;
            if (it->cancellable) {
                g_cancellable_cancel(it->cancellable);
                g_object_unref(it->cancellable);
                it->cancellable = nullptr;
            }
            db_sync_item(dm, it);
            notify_change(&dm, id);
        }
    }
}

void remove_download(DownloadManager& dm, int id) {
    cancel_download(dm, id);
    auto it = std::find_if(dm.items.begin(), dm.items.end(),
                           [&](const DownloadItem* d) { return d->id == id; });
    if (it != dm.items.end()) {
        delete *it;
        dm.items.erase(it);
    }
    if (dm.db && dm.db->handle) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(dm.db->handle, "DELETE FROM downloads WHERE id=?;", -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int(stmt, 1, id);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }
    notify_change(&dm, id);
}

void clear_finished_downloads(DownloadManager& dm) {
    auto it = dm.items.begin();
    while (it != dm.items.end()) {
        if ((*it)->status != DownloadStatus::Running && (*it)->status != DownloadStatus::Paused) {
            delete *it;
            it = dm.items.erase(it);
        } else {
            ++it;
        }
    }
    if (dm.db && dm.db->handle) db_exec(*dm.db, "DELETE FROM downloads WHERE status NOT IN (0,1);");
    notify_change(&dm, 0);
}

std::string format_bytes(gint64 bytes) {
    if (bytes < 0) return "?";
    char buf[48];
    if (bytes < 1024) std::snprintf(buf, sizeof(buf), "%lld B", static_cast<long long>(bytes));
    else if (bytes < 1024 * 1024) std::snprintf(buf, sizeof(buf), "%.1f KB", bytes / 1024.0);
    else if (bytes < 1024LL * 1024 * 1024) std::snprintf(buf, sizeof(buf), "%.2f MB", bytes / (1024.0 * 1024.0));
    else std::snprintf(buf, sizeof(buf), "%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0));
    return buf;
}

std::string download_status_label(DownloadStatus st) {
    switch (st) {
        case DownloadStatus::Running: return "Downloading";
        case DownloadStatus::Paused: return "Paused";
        case DownloadStatus::Done: return "Completed";
        case DownloadStatus::Failed: return "Failed";
        case DownloadStatus::Cancelled: return "Cancelled";
    }
    return "Unknown";
}

void open_externally(const std::string& target, bool) {
    if (target.empty()) return;
    char* argv[] = { const_cast<char*>("xdg-open"), const_cast<char*>(target.c_str()), nullptr };
    g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
}

bool is_youtube_video_url(const std::string& url) {
    std::string low = to_lower(url);
    return low.find("youtube.com/watch") != std::string::npos ||
           low.find("youtube.com/shorts/") != std::string::npos ||
           low.find("youtu.be/") != std::string::npos;
}

void play_in_mpv(const std::string& url) {
    if (url.empty()) return;
    if (gchar* mpv = g_find_program_in_path("mpv")) {
        char* argv[] = { mpv, const_cast<char*>("--ytdl=yes"),
                         const_cast<char*>("--force-window=immediate"),
                         const_cast<char*>(url.c_str()), nullptr };
        g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
        g_free(mpv);
        return;
    }
    if (gchar* vlc = g_find_program_in_path("vlc")) {
        char* argv[] = { vlc, const_cast<char*>(url.c_str()), nullptr };
        g_spawn_async(nullptr, argv, nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
        g_free(vlc);
        return;
    }
    open_externally(url, true);
}

bool delete_download_file(DownloadManager& dm, int id) {
    std::string path;
    if (DownloadItem* it = find_item(dm, id)) {
        path = it->dest_path;
    }
    if (!path.empty() && g_file_test(path.c_str(), G_FILE_TEST_EXISTS)) {
        std::remove(path.c_str());
    }
    remove_download(dm, id);
    return true;
}
