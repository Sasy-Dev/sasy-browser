#pragma once

#include <string>

struct BrowserConfig {
    std::string home_url = "sasy://home";
    std::string search_engine = "mysearch";
    std::string custom_search = "https://duckduckgo.com/?q=%s";
    std::string searxng_url;
    std::string ai_endpoint = "http://127.0.0.1:11434/v1/chat/completions";
    std::string ai_model = "qwen2.5:1.5b";
    std::string theme = "black";
    bool js_enabled = true;
    bool viewport_culling = true;
    int overscan_px = 400;
    bool tab_sleeping = true;
    bool adblock_enabled = true;
    bool lite_mode = true;
    bool auto_engine = true;
    bool mini_images = true;
    bool low_ram_jit = true;
    bool youtube_mobile = true;
    bool auto_mpv_youtube = false;
    std::string mini_domains = "wikipedia.org,news.ycombinator.com,cppreference.com,wiki.archlinux.org,bbc.com,gutenberg.org,gnu.org,debian.org,arxiv.org";
    std::string web_domains = "youtube.com,instagram.com,x.com,twitter.com,facebook.com,reddit.com,discord.com,tiktok.com,twitch.tv,spotify.com,web.whatsapp.com,docs.google.com,github.com";

    std::string account_name = "Guest";
    std::string account_email;
    std::string account_bio;
    std::string avatar_color = "#333333";
    std::string pin_salt;
    std::string pin_hash;
    bool signed_in = true;
};

std::string get_config_dir();
std::string get_config_file_path();
void load_config(BrowserConfig& config, std::string& out_path);
void save_config(const BrowserConfig& config, const std::string& path);

bool is_light_theme(const BrowserConfig& config);
std::string search_engine_label(const BrowserConfig& config);
std::string build_search_url(const BrowserConfig& config, const std::string& query);
std::string normalize_url(const std::string& raw, const BrowserConfig& config);

std::string extract_domain(const std::string& uri);
int get_domain_engine_rule(const BrowserConfig& config, const std::string& uri);
void set_domain_engine_rule(BrowserConfig& config, const std::string& uri, bool use_mini);
