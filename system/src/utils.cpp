#include "utils.hpp"

#include <glib.h>
#include <unistd.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <sstream>
#include <vector>

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) start++;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) end--;
    return s.substr(start, end - start);
}

std::string to_lower(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool starts_with(const std::string& s, const std::string& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

void replace_all(std::string& target, const std::string& from, const std::string& to) {
    if (from.empty()) return;
    size_t pos = 0;
    while ((pos = target.find(from, pos)) != std::string::npos) {
        target.replace(pos, from.size(), to);
        pos += to.size();
    }
}

std::string html_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += c; break;
        }
    }
    return out;
}

static void append_utf8(std::string& out, gunichar cp) {
    if (cp == 0 || cp > 0x10FFFF) return;
    char buf[8] = {};
    int n = g_unichar_to_utf8(cp, buf);
    out.append(buf, static_cast<size_t>(n));
}

std::string html_unescape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') {
            out.push_back(s[i]);
            continue;
        }
        size_t semi = s.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12) {
            out.push_back('&');
            continue;
        }
        std::string ent = s.substr(i + 1, semi - i - 1);
        if (ent == "amp") out += '&';
        else if (ent == "lt") out += '<';
        else if (ent == "gt") out += '>';
        else if (ent == "quot") out += '"';
        else if (ent == "apos") out += '\'';
        else if (ent == "nbsp") out += ' ';
        else if (ent.size() >= 2 && ent[0] == '#') {
            unsigned long cp = (ent[1] == 'x' || ent[1] == 'X')
                ? std::strtoul(ent.c_str() + 2, nullptr, 16)
                : std::strtoul(ent.c_str() + 1, nullptr, 10);
            if (cp > 0) append_utf8(out, static_cast<gunichar>(cp));
        } else {
            out += '&';
            out += ent;
            out += ';';
        }
        i = semi;
    }
    return out;
}

std::string strip_html_tags(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    bool in_tag = false;
    bool prev_space = false;
    for (char c : s) {
        if (c == '<') {
            in_tag = true;
            if (!prev_space && !out.empty()) {
                out.push_back(' ');
                prev_space = true;
            }
            continue;
        }
        if (c == '>') { in_tag = false; continue; }
        if (in_tag) continue;
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!prev_space && !out.empty()) {
                out.push_back(' ');
                prev_space = true;
            }
        } else {
            out.push_back(c);
            prev_space = false;
        }
    }
    return trim(out);
}

std::string js_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\'': out += "\\'"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '<': out += "\\u003c"; break;
            case '>': out += "\\u003e"; break;
            case '&': out += "\\u0026"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

std::string url_encode(const std::string& s) {
    gchar* enc = g_uri_escape_string(s.c_str(), nullptr, TRUE);
    std::string out = enc ? enc : "";
    g_free(enc);
    return out;
}

std::string url_decode(const std::string& s, bool plus_as_space) {
    std::string tmp = s;
    if (plus_as_space) std::replace(tmp.begin(), tmp.end(), '+', ' ');
    gchar* decoded = g_uri_unescape_string(tmp.c_str(), nullptr);
    if (!decoded) return tmp;
    std::string out = decoded;
    g_free(decoded);
    return out;
}

std::string first_utf8_upper(const std::string& s) {
    if (s.empty() || !g_utf8_validate(s.c_str(), -1, nullptr)) return "U";
    gchar* sub = g_utf8_substring(s.c_str(), 0, 1);
    gchar* up = g_utf8_strup(sub, -1);
    std::string result = up ? up : "U";
    g_free(sub);
    g_free(up);
    return result;
}

std::string escape_tsv_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '\t': out += "\\t"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::string unescape_tsv_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            switch (n) {
                case 't': out += '\t'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case '\\': out += '\\'; break;
                default: out += n; break;
            }
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string compute_pin_hash(const std::string& salt, const std::string& pin) {
    std::string combined = salt + ":" + pin;
    gchar* hash = g_compute_checksum_for_string(G_CHECKSUM_SHA256, combined.c_str(), -1);
    std::string out = hash ? hash : "";
    g_free(hash);
    return out;
}

std::string generate_salt() {
    std::string raw = std::to_string(g_get_real_time()) + "-" +
                      std::to_string(g_random_int()) + "-" +
                      std::to_string(g_random_int());
    gchar* hash = g_compute_checksum_for_string(G_CHECKSUM_SHA256, raw.c_str(), -1);
    std::string out = hash ? std::string(hash).substr(0, 16) : "default_salt";
    g_free(hash);
    return out;
}

std::string safe_color(const std::string& c) {
    if (c.size() == 7 && c[0] == '#') {
        for (size_t i = 1; i < 7; ++i) {
            if (!std::isxdigit(static_cast<unsigned char>(c[i]))) return "#333333";
        }
        return c;
    }
    return "#333333";
}

std::map<std::string, std::string> parse_kv_payload(const std::string& payload) {
    std::map<std::string, std::string> out;
    std::stringstream ss(payload);
    std::string pair;
    while (std::getline(ss, pair, '&')) {
        size_t eq = pair.find('=');
        if (eq == std::string::npos) continue;
        out[url_decode(pair.substr(0, eq))] = url_decode(pair.substr(eq + 1));
    }
    return out;
}

std::string extract_query_param(const std::string& uri, const std::string& key) {
    size_t qpos = uri.find('?');
    if (qpos == std::string::npos) return "";
    std::string query = uri.substr(qpos + 1);
    size_t hash_pos = query.find('#');
    if (hash_pos != std::string::npos) query = query.substr(0, hash_pos);
    std::stringstream ss(query);
    std::string pair;
    while (std::getline(ss, pair, '&')) {
        size_t eq = pair.find('=');
        if (eq == std::string::npos) continue;
        if (url_decode(pair.substr(0, eq), true) == key) {
            return url_decode(pair.substr(eq + 1), true);
        }
    }
    return "";
}

static int read_proc_pss_kb(int pid, int fallback_rss_kb) {
    std::string path = "/proc/" + std::to_string(pid) + "/smaps_rollup";
    gchar* contents = nullptr;
    gsize len = 0;
    if (!g_file_get_contents(path.c_str(), &contents, &len, nullptr)) {
        return fallback_rss_kb;
    }
    int pss_kb = 0;
    std::stringstream ss(std::string(contents, len));
    g_free(contents);

    std::string line;
    while (std::getline(ss, line)) {
        if (starts_with(line, "Pss:")) {
            size_t p = line.find_first_of("0123456789");
            if (p != std::string::npos) {
                pss_kb = std::atoi(line.c_str() + p);
            }
            break;
        }
    }
    return pss_kb > 0 ? pss_kb : fallback_rss_kb;
}

static bool read_proc_status(const std::string& status_path, int& out_ppid, int& out_rss_kb) {
    gchar* contents = nullptr;
    gsize len = 0;
    if (!g_file_get_contents(status_path.c_str(), &contents, &len, nullptr)) return false;

    out_ppid = -1;
    out_rss_kb = 0;
    std::stringstream ss(std::string(contents, len));
    g_free(contents);

    std::string line;
    while (std::getline(ss, line)) {
        if (starts_with(line, "PPid:")) {
            size_t p = line.find_first_of("0123456789");
            if (p != std::string::npos) out_ppid = std::atoi(line.c_str() + p);
        } else if (starts_with(line, "VmRSS:")) {
            size_t p = line.find_first_of("0123456789");
            if (p != std::string::npos) out_rss_kb = std::atoi(line.c_str() + p);
        }
    }
    return true;
}

MemoryStats get_memory_stats() {
    MemoryStats stats;
    const int my_pid = static_cast<int>(getpid());

    struct ProcInfo { int ppid; int rss_kb; };
    std::map<int, ProcInfo> procs;

    GDir* dir = g_dir_open("/proc", 0, nullptr);
    if (dir) {
        const gchar* name = nullptr;
        while ((name = g_dir_read_name(dir)) != nullptr) {
            if (!std::isdigit(static_cast<unsigned char>(name[0]))) continue;
            int pid = std::atoi(name);
            if (pid <= 0) continue;
            int ppid = -1, rss_kb = 0;
            std::string path = std::string("/proc/") + name + "/status";
            if (read_proc_status(path, ppid, rss_kb)) {
                procs[pid] = {ppid, rss_kb};
            }
        }
        g_dir_close(dir);
    }

    int ui_kb = 0;
    if (procs.count(my_pid)) {
        ui_kb = read_proc_pss_kb(my_pid, procs[my_pid].rss_kb);
    } else {
        int ppid = -1, rss_kb = 0;
        if (read_proc_status("/proc/self/status", ppid, rss_kb)) ui_kb = read_proc_pss_kb(my_pid, rss_kb);
    }
    std::set<int> tree = { my_pid };
    std::vector<int> queue = { my_pid };
    int webkit_kb = 0;
    int helpers = 0;

    for (size_t i = 0; i < queue.size(); ++i) {
        int parent = queue[i];
        for (const auto& kv : procs) {
            if (kv.second.ppid == parent && !tree.count(kv.first)) {
                tree.insert(kv.first);
                queue.push_back(kv.first);
                webkit_kb += read_proc_pss_kb(kv.first, kv.second.rss_kb);
                helpers++;
            }
        }
    }

    stats.ui_mb = ui_kb / 1024;
    stats.webkit_mb = webkit_kb / 1024;
    stats.total_mb = (ui_kb + webkit_kb) / 1024;
    stats.helper_count = helpers;
    return stats;
}

int get_process_rss_mb() {
    return get_memory_stats().ui_mb;
}
