#pragma once

#include "db.hpp"
#include <functional>
#include <string>

struct AiResponse {
    std::string text;
    std::string error;
    bool from_cache = false;
};

using AiCallback = std::function<void(const AiResponse&)>;

void init_local_ai(AppDatabase& db);
int ai_cache_count(AppDatabase& db);
void clear_ai_cache(AppDatabase& db);
bool get_cached_ai_answer(AppDatabase& db, const std::string& prompt_key, std::string& out_answer);
void save_cached_ai_answer(AppDatabase& db, const std::string& prompt_key, const std::string& prompt, const std::string& answer);

void ask_local_ai_async(AppDatabase& db,
                        const std::string& endpoint,
                        const std::string& model,
                        const std::string& prompt,
                        const std::string& page_context,
                        AiCallback callback);
