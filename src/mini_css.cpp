#include "mini_css.hpp"
#include "utils.hpp"

#include <gdk/gdk.h>
#include <cstdlib>
#include <sstream>

static constexpr size_t kMaxCssRules = 450;

static std::string extract_valid_color(const std::string& val) {
    std::string v = trim(val);
    if (v.empty() || v.find("url(") != std::string::npos || v.find("gradient(") != std::string::npos) return "";
    size_t imp = to_lower(v).find("!important");
    if (imp != std::string::npos) v = trim(v.substr(0, imp));
    GdkRGBA rgba{};
    if (gdk_rgba_parse(&rgba, v.c_str())) return v;
    // Try first space-separated token (e.g. "1px solid #ccc")
    std::stringstream ss(v);
    std::string tok;
    while (ss >> tok) {
        if (gdk_rgba_parse(&rgba, tok.c_str())) return tok;
    }
    return "";
}

void parse_css_declarations(const std::string& decls, MiniStyleProps& out) {
    std::stringstream ss(decls);
    std::string decl;
    while (std::getline(ss, decl, ';')) {
        size_t col = decl.find(':');
        if (col == std::string::npos) continue;
        std::string prop = to_lower(trim(decl.substr(0, col)));
        std::string val = to_lower(trim(decl.substr(col + 1)));
        size_t imp = val.find("!important");
        if (imp != std::string::npos) val = trim(val.substr(0, imp));
        if (val.empty()) continue;

        if (prop == "display") {
            if (val == "none") out.hidden = true;
            else if (val == "flex" || val == "inline-flex" || val == "grid" || val == "inline-grid") {
                out.is_flex_or_grid = true;
                out.hidden = false;
            } else {
                out.hidden = false;
                out.is_flex_or_grid = false;
            }
        } else if (prop == "visibility") {
            if (val == "hidden" || val == "collapse") out.hidden = true;
            else if (val == "visible") out.hidden = false;
        } else if (prop == "flex-direction") {
            out.flex_column = (val.find("column") != std::string::npos);
        } else if (prop == "color") {
            std::string c = extract_valid_color(val);
            if (!c.empty()) out.color = c;
        } else if (prop == "background-color" || prop == "background") {
            std::string c = extract_valid_color(val);
            if (!c.empty() && c != "transparent") { out.bg_color = c; out.is_card = true; }
        } else if (prop == "border" || prop == "border-radius" || prop == "box-shadow") {
            if (val != "none" && val != "0" && val != "0px") out.is_card = true;
        } else if (prop == "font-weight") {
            out.set_bold = true;
            out.bold = (val == "bold" || val == "bolder" || std::atoi(val.c_str()) >= 600);
        } else if (prop == "font-style") {
            out.set_italic = true;
            out.italic = (val == "italic" || val == "oblique");
        } else if (prop == "text-decoration") {
            out.set_underline = true;
            out.underline = (val.find("underline") != std::string::npos);
        }
    }
}

void parse_css_stylesheet(const std::string& raw_css, MiniCssSheet& sheet) {
    // Strip /* ... */ comments
    std::string css;
    css.reserve(raw_css.size());
    for (size_t i = 0; i < raw_css.size(); ++i) {
        if (i + 1 < raw_css.size() && raw_css[i] == '/' && raw_css[i + 1] == '*') {
            size_t end = raw_css.find("*/", i + 2);
            if (end == std::string::npos) break;
            i = end + 1;
        } else {
            css.push_back(raw_css[i]);
        }
    }

    size_t pos = 0;
    while (pos < css.size() && sheet.rules.size() < kMaxCssRules) {
        size_t open = css.find('{', pos);
        if (open == std::string::npos) break;
        std::string sel_part = trim(css.substr(pos, open - pos));

        // Skip @media / @keyframes nested blocks safely
        if (!sel_part.empty() && sel_part[0] == '@') {
            int depth = 1;
            size_t k = open + 1;
            while (k < css.size() && depth > 0) {
                if (css[k] == '{') depth++;
                else if (css[k] == '}') depth--;
                k++;
            }
            pos = k;
            continue;
        }

        size_t close = css.find('}', open + 1);
        if (close == std::string::npos) break;
        std::string decls = css.substr(open + 1, close - open - 1);
        pos = close + 1;

        MiniStyleProps parsed;
        parse_css_declarations(decls, parsed);

        std::stringstream ss(sel_part);
        std::string single;
        while (std::getline(ss, single, ',') && sheet.rules.size() < kMaxCssRules) {
            std::string s = to_lower(trim(single));
            // Keep simple single selectors: tag, .class, #id
            if (!s.empty() && s.find(' ') == std::string::npos &&
                s.find('>') == std::string::npos && s.find(':') == std::string::npos) {
                sheet.rules.push_back({s, parsed});
            }
        }
    }
}

static void merge_props(MiniStyleProps& dst, const MiniStyleProps& src) {
    if (!src.color.empty()) dst.color = src.color;
    if (!src.bg_color.empty()) dst.bg_color = src.bg_color;
    if (src.hidden) dst.hidden = true;
    if (src.is_flex_or_grid) dst.is_flex_or_grid = true;
    if (src.flex_column) dst.flex_column = true;
    if (src.is_card) dst.is_card = true;
    if (src.set_bold) { dst.set_bold = true; dst.bold = src.bold; }
    if (src.set_italic) { dst.set_italic = true; dst.italic = src.italic; }
    if (src.set_underline) { dst.set_underline = true; dst.underline = src.underline; }
}

MiniStyleProps compute_element_style(const MiniCssSheet& sheet,
                                     const std::string& tag,
                                     const std::string& id_attr,
                                     const std::string& class_attr,
                                     const std::string& inline_style) {
    MiniStyleProps out;
    std::string ltag = to_lower(trim(tag));
    std::string lid = id_attr.empty() ? "" : ("#" + to_lower(trim(id_attr)));

    std::vector<std::string> classes;
    std::stringstream ss(class_attr);
    std::string cls;
    while (ss >> cls) classes.push_back("." + to_lower(cls));

    for (const auto& r : sheet.rules) {
        if (r.selector == ltag) merge_props(out, r.props);
    }
    for (const auto& r : sheet.rules) {
        for (const auto& c : classes) {
            if (r.selector == c) merge_props(out, r.props);
        }
    }
    if (!lid.empty()) {
        for (const auto& r : sheet.rules) {
            if (r.selector == lid) merge_props(out, r.props);
        }
    }
    if (!inline_style.empty()) parse_css_declarations(inline_style, out);
    return out;
}

std::string props_to_inline_css(const MiniStyleProps& p) {
    std::string css;
    if (!p.color.empty()) css += "color:" + p.color + ";";
    if (!p.bg_color.empty()) css += "background-color:" + p.bg_color + ";";
    if (p.set_bold && p.bold) css += "font-weight:bold;";
    if (p.set_italic && p.italic) css += "font-style:italic;";
    if (p.set_underline && p.underline) css += "text-decoration:underline;";
    return css;
}
