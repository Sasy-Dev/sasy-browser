#pragma once

#include <map>
#include <string>

struct MemoryStats {
    int ui_mb = 0;
    int webkit_mb = 0;
    int total_mb = 0;
    int helper_count = 0;
};

std::string trim(const std::string& s);
std::string to_lower(const std::string& s);
bool starts_with(const std::string& s, const std::string& prefix);
void replace_all(std::string& target, const std::string& from, const std::string& to);

std::string html_escape(const std::string& s);
std::string html_unescape(const std::string& s);
std::string strip_html_tags(const std::string& s);
std::string js_escape(const std::string& s);
std::string json_escape(const std::string& s);
std::string url_encode(const std::string& s);
std::string url_decode(const std::string& s, bool plus_as_space = false);
std::string first_utf8_upper(const std::string& s);

std::string escape_tsv_field(const std::string& s);
std::string unescape_tsv_field(const std::string& s);

std::string compute_pin_hash(const std::string& salt, const std::string& pin);
std::string generate_salt();
std::string safe_color(const std::string& c);

std::map<std::string, std::string> parse_kv_payload(const std::string& payload);
std::string extract_query_param(const std::string& uri, const std::string& key);

MemoryStats get_memory_stats();
int get_process_rss_mb();
