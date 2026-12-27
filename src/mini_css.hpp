#pragma once

#include <string>
#include <vector>

struct MiniStyleProps {
    std::string color;
    std::string bg_color;
    bool hidden = false;
    bool is_flex_or_grid = false;
    bool flex_column = false;
    bool is_card = false;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool set_bold = false;
    bool set_italic = false;
    bool set_underline = false;
};

struct MiniCssRule {
    std::string selector;
    MiniStyleProps props;
};

struct MiniCssSheet {
    std::vector<MiniCssRule> rules;
};

void parse_css_declarations(const std::string& decls, MiniStyleProps& out);
void parse_css_stylesheet(const std::string& css_text, MiniCssSheet& sheet);
MiniStyleProps compute_element_style(const MiniCssSheet& sheet,
                                     const std::string& tag,
                                     const std::string& id_attr,
                                     const std::string& class_attr,
                                     const std::string& inline_style);
std::string props_to_inline_css(const MiniStyleProps& p);
