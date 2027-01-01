#pragma once

#include "db.hpp"
#include <glib.h>
#include <cstdint>
#include <string>
#include <vector>

struct LoginCredential {
    std::string origin;
    std::string username;
    std::string password;
    int64_t updated_at = 0;

    LoginCredential() = default;
    LoginCredential(std::string o, std::string u, std::string p, int64_t ts)
        : origin(std::move(o)), username(std::move(u)), password(std::move(p)), updated_at(ts) {}
};

void init_password_store(AppDatabase& db);
bool save_login(AppDatabase& db, const std::string& master_key,
                const std::string& origin, const std::string& username, const std::string& password);
bool get_login(AppDatabase& db, const std::string& master_key,
               const std::string& origin, std::string& out_user, std::string& out_pass);
std::vector<LoginCredential> list_logins(AppDatabase& db, const std::string& master_key);
bool delete_login(AppDatabase& db, const std::string& origin, const std::string& username);
void clear_all_logins(AppDatabase& db);
std::string get_origin_from_url(const std::string& url);
std::vector<LoginCredential> get_logins_for_origin(AppDatabase& db, const std::string& master_key, const std::string& origin);
