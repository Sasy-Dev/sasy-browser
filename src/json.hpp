#pragma once

#include <map>
#include <string>
#include <vector>

struct JsonVal {
    enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
    std::string str;
    double num = 0.0;
    bool b = false;
    std::vector<JsonVal> arr;
    std::map<std::string, JsonVal> obj;

    const JsonVal* get(const std::string& k) const;
    std::string as_str(const std::string& fallback = "") const;
    int as_int(int fallback = 0) const;
    bool as_bool(bool fallback = false) const;
};

bool parse_json(const std::string& raw, JsonVal& out);
