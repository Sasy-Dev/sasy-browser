#pragma once

#include <sqlite3.h>
#include <string>

struct AppDatabase {
    sqlite3* handle = nullptr;
    std::string path;
};

bool db_open(AppDatabase& db);
void db_close(AppDatabase& db);
bool db_exec(AppDatabase& db, const char* sql);
std::string db_col_text(sqlite3_stmt* stmt, int col);
int db_count_rows(AppDatabase& db, const char* table_name);
