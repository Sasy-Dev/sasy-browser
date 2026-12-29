#pragma once

#include "mini_engine.hpp"
#include <libsoup/soup.h>
#include <string>

SoupSession* get_mini_session(bool incognito);
std::string ensure_utf8(const std::string& raw);
std::string resolve_url(const std::string& base, const std::string& ref);
std::string get_tag_attr(const std::string& tag_body, const std::string& attr_name);
bool has_bool_attr(const std::string& tag_body, const std::string& attr_name);
void insert_widget_at_end(MiniView* mv, GtkWidget* w);
void mini_append_inline_styled(MiniView* mv, const std::string& text,
                               const std::string& base_tag, const std::string& inline_css);

void render_html_into_mini(MiniView* mv, const std::string& base_url, const std::string& raw_html,
                           std::string& out_title, std::string& out_snippet);
