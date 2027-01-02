#pragma once

#include <string>

struct BrowserConfig {
    std::string home_url = "https://www.bing.com";
    std::string search_engine = "bing";
    std::string bing_partner_id = "SASYBR1";
    std::string custom_search = "https://www.bing.com/search?q=%s";
    std::string theme = "black";
    bool mini_mode = false;
    bool disable_js = false;
    bool block_images = false;
    bool zero_cookies = false;
    bool check_updates = true;
    bool adblock_enabled = true;
    bool restore_session = true;

    // Kept silently for compatibility with existing encrypted passwords
    std::string pin_salt;
    std::string pin_hash;

    // Legacy compatibility fields (unused in UI)
    bool js_enabled = true;
    bool ai_search_summary = false;
    std::string searxng_url;
    std::string ai_endpoint;
    std::string ai_model;
    bool viewport_culling = true;
    int overscan_px = 400;
    bool tab_sleeping = false;
    bool lite_mode = false;
    bool mini_images = true;
    bool low_ram_jit = true;
    std::string mini_domains;
    std::string web_domains;
};

std::string get_config_dir();
std::string get_config_file_path();
std::string get_user_data_dir();
void load_config(BrowserConfig& config, std::string& out_path);
void save_config(const BrowserConfig& config, const std::string& path);

bool is_light_theme(const BrowserConfig& config);
std::string search_engine_label(const BrowserConfig& config);
std::string build_search_url(const BrowserConfig& config, const std::string& query);
std::string normalize_url(const std::string& raw, const BrowserConfig& config);
std::string extract_domain(const std::string& uri);
