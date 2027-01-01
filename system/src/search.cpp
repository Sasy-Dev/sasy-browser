#include "search.hpp"
#include "config.hpp"
#include "utils.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

static constexpr int MAX_INDEX_ENTRIES = 10000;

static void add_seed_entries(SearchIndex& idx) {
    const gint64 now = g_get_real_time() / 1000000;
    auto seed = [&](const char* url, const char* title, const char* snippet, const char* keywords) {
        idx.entries.push_back({url, title, snippet, keywords, 1, now});
    };

    seed("https://www.youtube.com", "YouTube",
         "Watch, upload, and share videos, music, tutorials, and live streams worldwide.",
         "youtube video music streaming watch clips channels");
    seed("https://en.wikipedia.org", "Wikipedia",
         "Free online encyclopedia maintained by volunteers across languages and topics.",
         "encyclopedia wiki knowledge reference articles history science");
    seed("https://github.com", "GitHub",
         "Code hosting platform for version control, open-source repositories, and collaboration.",
         "code git programming open source software repository");
    seed("https://en.cppreference.com", "cppreference",
         "Complete reference for the C and C++ programming languages and standard library.",
         "cpp c++ programming documentation stl standard library");
    seed("https://developer.mozilla.org", "MDN Web Docs",
         "Documentation and learning resources for HTML, CSS, JavaScript, and web APIs.",
         "web html css javascript api frontend docs");
    seed("https://stackoverflow.com", "Stack Overflow",
         "Question and answer community for developers and software engineers.",
         "programming qa help debugging code developer");
    seed("https://news.ycombinator.com", "Hacker News",
         "Technology, startup, and computer science news aggregator.",
         "tech news startups science programming");
    seed("https://archive.org", "Internet Archive",
         "Non-profit digital library offering free books, movies, software, and the Wayback Machine.",
         "archive library books history wayback free");
    seed("https://www.gutenberg.org", "Project Gutenberg",
         "Over 70,000 free eBooks to read online or download.",
         "books ebooks literature reading free");
    seed("https://www.openstreetmap.org", "OpenStreetMap",
         "Collaborative free editable map of the world.",
         "maps navigation geography world open");
    seed("https://wiki.archlinux.org", "ArchWiki",
         "Comprehensive Linux documentation, guides, and troubleshooting maintained by the Arch community.",
         "arch linux wiki documentation terminal packages");
    seed("https://docs.python.org/3/", "Python Documentation",
         "Official tutorials, library reference, and guides for Python 3.",
         "python programming docs tutorial scripting");
    seed("https://doc.rust-lang.org/book/", "The Rust Programming Language",
         "Official book for learning systems programming in Rust.",
         "rust programming systems memory book");
    seed("https://www.gnu.org", "GNU Operating System",
         "Free software project promoting user freedom and open computing tools.",
         "gnu linux free software gcc open source");
    seed("https://www.debian.org", "Debian",
         "Free and universal Linux operating system built by volunteers.",
         "debian linux os server apt packages");
    seed("https://arxiv.org", "arXiv",
         "Open-access archive for scholarly research papers in physics, math, and computer science.",
         "science research papers physics math ai cs");
    seed("https://www.bbc.com/news", "BBC News",
         "International news coverage, science, business, and technology reporting.",
         "news world international headlines media");
}

static std::vector<std::string> split_tsv(const std::string& line) {
    std::vector<std::string> cols;
    std::string cur;
    for (char c : line) {
        if (c == '\t') { cols.push_back(unescape_tsv_field(cur)); cur.clear(); }
        else cur.push_back(c);
    }
    cols.push_back(unescape_tsv_field(cur));
    return cols;
}

static std::vector<std::string> tokenize(const std::string& input) {
    std::string low = to_lower(input);
    std::vector<std::string> tokens;
    std::string cur;
    for (char c : low) {
        if (std::isalnum(static_cast<unsigned char>(c))) cur.push_back(c);
        else if (!cur.empty()) { tokens.push_back(cur); cur.clear(); }
    }
    if (!cur.empty()) tokens.push_back(cur);
    return tokens;
}

static void reload_index_cache(SearchIndex& idx) {
    idx.entries.clear();
    if (!idx.db || !idx.db->handle) return;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(idx.db->handle,
            "SELECT url, title, snippet, keywords, visits, last_seen FROM search_index "
            "ORDER BY visits DESC, last_seen DESC;", -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            idx.entries.push_back({
                db_col_text(stmt, 0), db_col_text(stmt, 1), db_col_text(stmt, 2),
                db_col_text(stmt, 3), sqlite3_column_int(stmt, 4), sqlite3_column_int64(stmt, 5)
            });
        }
        sqlite3_finalize(stmt);
    }
}

void save_search_index(const SearchIndex& idx) {
    if (!idx.db || !idx.db->handle) return;
    db_exec(*idx.db, "BEGIN;");
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(idx.db->handle,
            "INSERT INTO search_index(url,title,snippet,keywords,visits,last_seen) VALUES(?,?,?,?,?,?) "
            "ON CONFLICT(url) DO UPDATE SET title=excluded.title, "
            "snippet=CASE WHEN excluded.snippet<>'' THEN excluded.snippet ELSE search_index.snippet END, "
            "keywords=CASE WHEN excluded.keywords<>'' THEN excluded.keywords ELSE search_index.keywords END, "
            "visits=MAX(search_index.visits, excluded.visits), "
            "last_seen=MAX(search_index.last_seen, excluded.last_seen);",
            -1, &stmt, nullptr) == SQLITE_OK) {
        for (const auto& e : idx.entries) {
            sqlite3_reset(stmt);
            sqlite3_bind_text(stmt, 1, e.url.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 2, e.title.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 3, e.snippet.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(stmt, 4, e.keywords.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 5, e.visits);
            sqlite3_bind_int64(stmt, 6, e.last_seen);
            sqlite3_step(stmt);
        }
        sqlite3_finalize(stmt);
    }
    if (sqlite3_prepare_v2(idx.db->handle,
            "DELETE FROM search_index WHERE url NOT IN ("
            "SELECT url FROM search_index ORDER BY visits DESC, last_seen DESC LIMIT ?);",
            -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int(stmt, 1, MAX_INDEX_ENTRIES);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    db_exec(*idx.db, "COMMIT;");
}

void load_search_index(SearchIndex& idx, AppDatabase& db) {
    idx.db = &db;
    idx.file_path = db.path;
    idx.entries.clear();

    if (db_count_rows(db, "search_index") == 0) {
        std::string legacy = get_config_dir() + "/search_index.tsv";
        gchar* contents = nullptr;
        gsize len = 0;
        if (g_file_get_contents(legacy.c_str(), &contents, &len, nullptr)) {
            std::stringstream ss(std::string(contents, len));
            g_free(contents);
            std::string line;
            while (std::getline(ss, line)) {
                auto cols = split_tsv(line);
                if (cols.size() < 4 || cols[0].empty()) continue;
                SearchEntry e;
                e.url = cols[0]; e.title = cols[1]; e.snippet = cols[2]; e.keywords = cols[3];
                if (cols.size() >= 5) e.visits = std::max(0, std::atoi(cols[4].c_str()));
                if (cols.size() >= 6) e.last_seen = g_ascii_strtoll(cols[5].c_str(), nullptr, 10);
                idx.entries.push_back(std::move(e));
            }
        }
        if (idx.entries.empty()) add_seed_entries(idx);
        save_search_index(idx);
    }
    reload_index_cache(idx);
}

void upsert_search_entry(SearchIndex& idx,
                         const std::string& raw_url,
                         const std::string& raw_title,
                         const std::string& raw_snippet,
                         const std::string& raw_keywords,
                         bool increment_visits) {
    std::string url = trim(raw_url);
    if ((!starts_with(url, "http://") && !starts_with(url, "https://")) || !idx.db || !idx.db->handle) return;
    std::string title = trim(raw_title);
    if (title.empty()) title = url;
    std::string snippet = trim(raw_snippet);
    std::string keywords = trim(raw_keywords);
    gint64 now = g_get_real_time() / 1000000;

    sqlite3_stmt* stmt = nullptr;
    const char* sql = increment_visits
        ? "INSERT INTO search_index(url,title,snippet,keywords,visits,last_seen) VALUES(?,?,?,?,1,?) "
          "ON CONFLICT(url) DO UPDATE SET title=excluded.title, "
          "snippet=CASE WHEN excluded.snippet<>'' THEN excluded.snippet ELSE search_index.snippet END, "
          "keywords=CASE WHEN excluded.keywords<>'' THEN excluded.keywords ELSE search_index.keywords END, "
          "visits=search_index.visits+1, last_seen=excluded.last_seen;"
        : "INSERT INTO search_index(url,title,snippet,keywords,visits,last_seen) VALUES(?,?,?,?,0,?) "
          "ON CONFLICT(url) DO UPDATE SET title=excluded.title, "
          "snippet=CASE WHEN excluded.snippet<>'' THEN excluded.snippet ELSE search_index.snippet END, "
          "keywords=CASE WHEN excluded.keywords<>'' THEN excluded.keywords ELSE search_index.keywords END, "
          "last_seen=excluded.last_seen;";

    if (sqlite3_prepare_v2(idx.db->handle, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, title.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, snippet.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, keywords.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 5, now);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    reload_index_cache(idx);
}

bool remove_search_entry(SearchIndex& idx, const std::string& url) {
    if (!idx.db || !idx.db->handle) return false;
    sqlite3_stmt* stmt = nullptr;
    int changes = 0;
    if (sqlite3_prepare_v2(idx.db->handle, "DELETE FROM search_index WHERE url=?;", -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, url.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        changes = sqlite3_changes(idx.db->handle);
        sqlite3_finalize(stmt);
    }
    reload_index_cache(idx);
    return changes > 0;
}

void clear_search_index(SearchIndex& idx) {
    if (!idx.db || !idx.db->handle) return;
    db_exec(*idx.db, "DELETE FROM search_index;");
    idx.entries.clear();
}

std::vector<SearchResult> run_search(const SearchIndex& idx, const std::string& raw_query) {
    std::string query = trim(raw_query);
    std::string low_query = to_lower(query);
    std::vector<SearchResult> results;

    if (query.empty()) {
        for (const auto& e : idx.entries) results.push_back({e, e.visits});
        return results;
    }

    auto tokens = tokenize(query);
    if (tokens.empty()) return results;

    for (const auto& e : idx.entries) {
        std::string lt = to_lower(e.title);
        std::string lu = to_lower(e.url);
        std::string ls = to_lower(e.snippet);
        std::string lk = to_lower(e.keywords);

        int score = 0;
        if (lt.find(low_query) != std::string::npos) score += 30;
        if (lu.find(low_query) != std::string::npos) score += 18;
        if (ls.find(low_query) != std::string::npos) score += 14;
        if (lk.find(low_query) != std::string::npos) score += 14;

        for (const auto& tok : tokens) {
            size_t tpos = lt.find(tok);
            if (tpos != std::string::npos) {
                score += 12;
                if (tpos == 0 || !std::isalnum(static_cast<unsigned char>(lt[tpos - 1]))) score += 6;
            }
            if (lu.find(tok) != std::string::npos) score += 7;
            if (lk.find(tok) != std::string::npos) score += 6;
            if (ls.find(tok) != std::string::npos) score += 4;
        }
        if (score > 0) {
            score += std::min(e.visits, 20);
            results.push_back({e, score});
        }
    }

    std::sort(results.begin(), results.end(), [](const SearchResult& a, const SearchResult& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.entry.visits != b.entry.visits) return a.entry.visits > b.entry.visits;
        return a.entry.last_seen > b.entry.last_seen;
    });
    return results;
}
