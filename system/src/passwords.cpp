#include "config.hpp"
#include <sys/stat.h>
#include "passwords.hpp"
#include "utils.hpp"

#include <glib.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <cstring>
#include <vector>

static constexpr int kSaltLen = 16;
static constexpr int kIvLen = 12;
static constexpr int kTagLen = 16;
static constexpr int kKeyLen = 32;
static constexpr int kPbkdf2Iter = 100000;

static std::string legacy_xor(const std::string& data, const std::string& key) {
    if (key.empty() || data.empty()) return data;
    std::string out = data;
    for (size_t i = 0; i < data.size(); ++i) out[i] = data[i] ^ key[i % key.size()];
    return out;
}

static bool derive_key(const std::string& master_key, const unsigned char* salt, unsigned char* out_key) {
    const std::string secret = master_key.empty() ? "default_master_key" : master_key;
    return PKCS5_PBKDF2_HMAC(
               secret.c_str(), static_cast<int>(secret.size()),
               salt, kSaltLen, kPbkdf2Iter, EVP_sha256(), kKeyLen, out_key) == 1;
}

static std::string encrypt_aes_gcm(const std::string& plain, const std::string& master_key) {
    unsigned char salt[kSaltLen], iv[kIvLen], tag[kTagLen], key[kKeyLen];
    if (RAND_bytes(salt, kSaltLen) != 1 || RAND_bytes(iv, kIvLen) != 1) return "";
    if (!derive_key(master_key, salt, key)) return "";

    std::vector<unsigned char> ct(plain.size() + 16);
    int len = 0, total = 0;
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    bool ok = ctx &&
              EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
              EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kIvLen, nullptr) == 1 &&
              EVP_EncryptInit_ex(ctx, nullptr, nullptr, key, iv) == 1 &&
              (plain.empty() || EVP_EncryptUpdate(ctx, ct.data(), &len,
                  reinterpret_cast<const unsigned char*>(plain.data()), static_cast<int>(plain.size())) == 1);
    total = len;
    if (ok) {
        ok = EVP_EncryptFinal_ex(ctx, ct.data() + total, &len) == 1;
        total += len;
    }
    if (ok) ok = EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, kTagLen, tag) == 1;
    if (ctx) EVP_CIPHER_CTX_free(ctx);
    OPENSSL_cleanse(key, kKeyLen);
    if (!ok) return "";

    std::vector<unsigned char> blob;
    blob.reserve(kSaltLen + kIvLen + kTagLen + static_cast<size_t>(total));
    blob.insert(blob.end(), salt, salt + kSaltLen);
    blob.insert(blob.end(), iv, iv + kIvLen);
    blob.insert(blob.end(), tag, tag + kTagLen);
    blob.insert(blob.end(), ct.begin(), ct.begin() + total);

    gchar* b64 = g_base64_encode(blob.data(), blob.size());
    std::string out = b64 ? (std::string("v2:") + b64) : "";
    g_free(b64);
    return out;
}

static bool decrypt_aes_gcm(const std::string& encoded, const std::string& master_key, std::string& out_plain) {
    gsize raw_len = 0;
    guchar* raw = nullptr;
    if (!starts_with(encoded, "v2:")) {
        raw = g_base64_decode(encoded.c_str(), &raw_len);
        if (!raw) return false;
        out_plain = legacy_xor(std::string(reinterpret_cast<char*>(raw), raw_len), master_key);
        g_free(raw);
        return true;
    }

    raw = g_base64_decode(encoded.c_str() + 3, &raw_len);
    if (!raw || raw_len < static_cast<gsize>(kSaltLen + kIvLen + kTagLen)) {
        if (raw) g_free(raw);
        return false;
    }

    const unsigned char* salt = raw;
    const unsigned char* iv = raw + kSaltLen;
    unsigned char tag[kTagLen];
    std::memcpy(tag, raw + kSaltLen + kIvLen, kTagLen);
    const unsigned char* ct = raw + kSaltLen + kIvLen + kTagLen;
    int ct_len = static_cast<int>(raw_len - kSaltLen - kIvLen - kTagLen);

    unsigned char key[kKeyLen];
    if (!derive_key(master_key, salt, key)) { g_free(raw); return false; }

    std::vector<unsigned char> pt(static_cast<size_t>(ct_len) + 1);
    int len = 0, total = 0;
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    bool ok = ctx &&
              EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
              EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kIvLen, nullptr) == 1 &&
              EVP_DecryptInit_ex(ctx, nullptr, nullptr, key, iv) == 1 &&
              (ct_len == 0 || EVP_DecryptUpdate(ctx, pt.data(), &len, ct, ct_len) == 1);
    total = len;
    if (ok) ok = EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, kTagLen, tag) == 1;
    if (ok) {
        ok = EVP_DecryptFinal_ex(ctx, pt.data() + total, &len) > 0;
        total += len;
    }
    if (ctx) EVP_CIPHER_CTX_free(ctx);
    OPENSSL_cleanse(key, kKeyLen);
    g_free(raw);
    if (!ok) return false;

    out_plain.assign(reinterpret_cast<char*>(pt.data()), static_cast<size_t>(total));
    return true;
}

std::string get_origin_from_url(const std::string& url) {
    size_t scheme = url.find("://");
    if (scheme == std::string::npos) return "";
    size_t host_end = url.find_first_of("/?#", scheme + 3);
    return to_lower(host_end == std::string::npos ? url : url.substr(0, host_end));
}

static void sync_passwords_json(AppDatabase& db) {
    if (!db.handle || db.path.empty()) return;
    std::string p = get_user_data_dir() + "/passwords.json", j = "[\n";
    sqlite3_stmt* st = nullptr; bool first = true;
    if (sqlite3_prepare_v2(db.handle, "SELECT origin,username,password_enc,updated_at FROM logins ORDER BY origin ASC;", -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            if (!first) j += ",\n"; first = false;
            j += "  {\"origin\":\"" + json_escape(db_col_text(st,0)) + "\",\"username\":\"" + json_escape(db_col_text(st,1)) + "\",\"password_enc\":\"" + json_escape(db_col_text(st,2)) + "\",\"updated_at\":" + std::to_string(sqlite3_column_int64(st,3)) + "}";
        }
        sqlite3_finalize(st);
    }
    j += "\n]\n";
    g_file_set_contents(p.c_str(), j.c_str(), static_cast<gssize>(j.size()), nullptr);
    ::chmod(p.c_str(), 0600);
}
void init_password_store(AppDatabase& db) {
    db_exec(db, "CREATE TABLE IF NOT EXISTS logins ("
                "origin TEXT NOT NULL, username TEXT NOT NULL, password_enc TEXT NOT NULL, "
                "updated_at INTEGER NOT NULL DEFAULT 0, PRIMARY KEY (origin, username));");
}

bool save_login(AppDatabase& db, const std::string& master_key,
                const std::string& origin, const std::string& username, const std::string& password) {
    if (!db.handle || origin.empty() || username.empty()) return false;
    std::string enc = encrypt_aes_gcm(password, master_key);
    if (enc.empty()) return false;
    gint64 now = g_get_real_time() / 1000000;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "INSERT INTO logins(origin,username,password_enc,updated_at) VALUES(?,?,?,?) "
            "ON CONFLICT(origin,username) DO UPDATE SET password_enc=excluded.password_enc,updated_at=excluded.updated_at;",
            -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, origin.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, username.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, enc.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, now);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    if (ok) sync_passwords_json(db);
    sqlite3_finalize(stmt);
    return ok;
}

bool get_login(AppDatabase& db, const std::string& master_key,
               const std::string& origin, std::string& out_user, std::string& out_pass) {
    if (!db.handle || origin.empty()) return false;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "SELECT username,password_enc FROM logins WHERE origin=? ORDER BY updated_at DESC LIMIT 1;",
            -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, origin.c_str(), -1, SQLITE_TRANSIENT);
    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        std::string u = db_col_text(stmt, 0);
        std::string enc = db_col_text(stmt, 1);
        std::string dec;
        if (decrypt_aes_gcm(enc, master_key, dec)) { out_user = std::move(u); out_pass = std::move(dec); found = true; }
    }
    sqlite3_finalize(stmt);
    return found;
}

std::vector<LoginCredential> list_logins(AppDatabase& db, const std::string& master_key) {
    std::vector<LoginCredential> list;
    if (!db.handle) return list;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle,
            "SELECT origin,username,password_enc,updated_at FROM logins ORDER BY origin ASC;",
            -1, &stmt, nullptr) != SQLITE_OK) return list;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        std::string dec;
        decrypt_aes_gcm(db_col_text(stmt, 2), master_key, dec);
        list.emplace_back(db_col_text(stmt, 0), db_col_text(stmt, 1), std::move(dec),
                          static_cast<int64_t>(sqlite3_column_int64(stmt, 3)));
    }
    sqlite3_finalize(stmt);
    return list;
}

bool delete_login(AppDatabase& db, const std::string& origin, const std::string& username) {
    if (!db.handle) return false;
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.handle, "DELETE FROM logins WHERE origin=? AND username=?;", -1, &stmt, nullptr) != SQLITE_OK)
        return false;
    sqlite3_bind_text(stmt, 1, origin.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, username.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_step(stmt);
    int c = sqlite3_changes(db.handle);
    sqlite3_finalize(stmt);
    if (c > 0) sync_passwords_json(db);
    return c > 0;
}

void clear_all_logins(AppDatabase& db) {
    db_exec(db, "DELETE FROM logins;");
    sync_passwords_json(db);
}

std::vector<LoginCredential> get_logins_for_origin(AppDatabase& db, const std::string& master_key, const std::string& origin) {
    std::vector<LoginCredential> list;
    if (!db.handle || origin.empty()) return list;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT username, password_enc, updated_at FROM logins WHERE origin=? ORDER BY updated_at DESC;";
    if (sqlite3_prepare_v2(db.handle, sql, -1, &stmt, nullptr) != SQLITE_OK) return list;
    sqlite3_bind_text(stmt, 1, origin.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        std::string user = db_col_text(stmt, 0);
        std::string enc = db_col_text(stmt, 1);
        gint64 ts = sqlite3_column_int64(stmt, 2);
        std::string pass;
        if (decrypt_aes_gcm(enc, master_key, pass)) {
            list.emplace_back(origin, user, pass, static_cast<int64_t>(ts));
        }
    }
    sqlite3_finalize(stmt);
    return list;
}
