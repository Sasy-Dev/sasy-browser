#pragma once

#include "db.hpp"
#include <gio/gio.h>
#include <functional>
#include <string>
#include <vector>

enum class DownloadStatus {
    Running = 0,
    Paused = 1,
    Done = 2,
    Failed = 3,
    Cancelled = 4
};

struct DownloadItem {
    int id = 0;
    std::string url;
    std::string filename;
    std::string dest_path;
    gint64 received_bytes = 0;
    gint64 total_bytes = -1;
    DownloadStatus status = DownloadStatus::Running;
    std::string error;
    GCancellable* cancellable = nullptr;
};

struct DownloadManager {
    AppDatabase* db = nullptr;
    std::string download_dir;
    std::vector<DownloadItem*> items;
    bool alive = true;
    std::function<void(int id)> on_changed;
};

void init_download_manager(DownloadManager& dm, AppDatabase& db, std::function<void(int id)> on_changed);
void free_download_manager(DownloadManager& dm);

int start_download(DownloadManager& dm, const std::string& url, const std::string& suggested_name = "");
void pause_download(DownloadManager& dm, int id);
void resume_download(DownloadManager& dm, int id);
void cancel_download(DownloadManager& dm, int id);
void remove_download(DownloadManager& dm, int id);
void clear_finished_downloads(DownloadManager& dm);

std::string format_bytes(gint64 bytes);
std::string download_status_label(DownloadStatus st);
void open_externally(const std::string& target, bool is_url);
bool is_youtube_video_url(const std::string& url);
void play_in_mpv(const std::string& url);
bool delete_download_file(DownloadManager& dm, int id);
