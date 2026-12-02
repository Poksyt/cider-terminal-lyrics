#pragma once
// The big block fonts (3x5 and 5x7) for the focus view.
#include "core.hpp"

namespace cider {

std::array<std::string, 5> block_pattern(char input);
std::vector<std::string> font_pattern(char input, const Config& config);
// Turns a character into one the big font can draw (Ä, Ö and Å have their own letters). Returns 0 if it can't.
char big_font_glyph_char(const std::string& text);
bool big_font_safe_glyph(const TimedGlyph& glyph);
std::vector<TimedGlyph> sanitize_big_font_glyphs(const std::vector<TimedGlyph>& input);
std::vector<std::vector<TimedGlyph>> wrap_glyphs(std::vector<TimedGlyph> glyphs, size_t max_chars, size_t max_lines);

} // namespace cider
