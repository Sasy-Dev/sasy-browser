#include "json.hpp"

#include <glib.h>
#include <cctype>
#include <cstdlib>

const JsonVal* JsonVal::get(const std::string& k) const {
    if (type != Obj) return nullptr;
    auto it = obj.find(k);
    return (it == obj.end()) ? nullptr : &it->second;
}

std::string JsonVal::as_str(const std::string& fallback) const {
    return (type == Str) ? str : fallback;
}

int JsonVal::as_int(int fallback) const {
    return (type == Num) ? static_cast<int>(num) : fallback;
}

bool JsonVal::as_bool(bool fallback) const {
    return (type == Bool) ? b : fallback;
}

namespace {
struct JsonParser {
    const std::string& s;
    size_t i = 0;

    void skip_ws() { while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) i++; }

    static void append_utf8(std::string& out, unsigned int cp) {
        char buf[8] = {};
        int n = g_unichar_to_utf8(static_cast<gunichar>(cp), buf);
        if (n > 0) out.append(buf, static_cast<size_t>(n));
    }

    bool parse_str(std::string& out) {
        if (i >= s.size() || s[i] != '"') return false;
        i++;
        out.clear();
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"') return true;
            if (c == '\\' && i < s.size()) {
                char e = s[i++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u':
                        if (i + 4 <= s.size()) {
                            unsigned int cp = static_cast<unsigned int>(std::strtoul(s.substr(i, 4).c_str(), nullptr, 16));
                            i += 4;
                            append_utf8(out, cp);
                        }
                        break;
                    default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parse_val(JsonVal& v, int depth = 0) {
        if (depth > 28) return false;
        skip_ws();
        if (i >= s.size()) return false;
        char c = s[i];
        if (c == '"') { v.type = JsonVal::Str; return parse_str(v.str); }
        if (c == '{') {
            v.type = JsonVal::Obj;
            i++; skip_ws();
            if (i < s.size() && s[i] == '}') { i++; return true; }
            while (i < s.size()) {
                skip_ws();
                std::string k;
                if (!parse_str(k)) return false;
                skip_ws();
                if (i >= s.size() || s[i] != ':') return false;
                i++;
                JsonVal child;
                if (!parse_val(child, depth + 1)) return false;
                v.obj[std::move(k)] = std::move(child);
                skip_ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == '}') { i++; return true; }
                return false;
            }
            return false;
        }
        if (c == '[') {
            v.type = JsonVal::Arr;
            i++; skip_ws();
            if (i < s.size() && s[i] == ']') { i++; return true; }
            while (i < s.size()) {
                JsonVal child;
                if (!parse_val(child, depth + 1)) return false;
                v.arr.push_back(std::move(child));
                skip_ws();
                if (i < s.size() && s[i] == ',') { i++; continue; }
                if (i < s.size() && s[i] == ']') { i++; return true; }
                return false;
            }
            return false;
        }
        if (s.compare(i, 4, "true") == 0) { v.type = JsonVal::Bool; v.b = true; i += 4; return true; }
        if (s.compare(i, 5, "false") == 0) { v.type = JsonVal::Bool; v.b = false; i += 5; return true; }
        if (s.compare(i, 4, "null") == 0) { v.type = JsonVal::Null; i += 4; return true; }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            char* endp = nullptr;
            v.num = std::strtod(s.c_str() + i, &endp);
            if (endp == s.c_str() + i) return false;
            v.type = JsonVal::Num;
            i = static_cast<size_t>(endp - s.c_str());
            return true;
        }
        return false;
    }
};
} // namespace

bool parse_json(const std::string& raw, JsonVal& out) {
    JsonParser p{raw, 0};
    return p.parse_val(out);
}
