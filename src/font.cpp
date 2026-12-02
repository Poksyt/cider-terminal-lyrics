// Pictures of the big font letters. Each string is one row and a 1 means that block is filled.
#include "font.hpp"

namespace cider {

std::array<std::string, 5> block_pattern(char input) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(input)));
    switch (c) {
        case 'A': return {"010", "101", "111", "101", "101"};
        case 'B': return {"110", "101", "110", "101", "110"};
        case 'C': return {"011", "100", "100", "100", "011"};
        case 'D': return {"110", "101", "101", "101", "110"};
        case 'E': return {"111", "100", "110", "100", "111"};
        case 'F': return {"111", "100", "110", "100", "100"};
        case 'G': return {"011", "100", "101", "101", "011"};
        case 'H': return {"101", "101", "111", "101", "101"};
        case 'I': return {"111", "010", "010", "010", "111"};
        case 'J': return {"001", "001", "001", "101", "010"};
        case 'K': return {"101", "101", "110", "101", "101"};
        case 'L': return {"100", "100", "100", "100", "111"};
        case 'M': return {"101", "111", "111", "101", "101"};
        case 'N': return {"101", "111", "111", "111", "101"};
        case 'O': return {"010", "101", "101", "101", "010"};
        case 'P': return {"110", "101", "110", "100", "100"};
        case 'Q': return {"010", "101", "101", "011", "001"};
        case 'R': return {"110", "101", "110", "101", "101"};
        case 'S': return {"011", "100", "010", "001", "110"};
        case 'T': return {"111", "010", "010", "010", "010"};
        case 'U': return {"101", "101", "101", "101", "111"};
        case 'V': return {"101", "101", "101", "101", "010"};
        case 'W': return {"101", "101", "111", "111", "101"};
        case 'X': return {"101", "101", "010", "101", "101"};
        case 'Y': return {"101", "101", "010", "010", "010"};
        case 'Z': return {"111", "001", "010", "100", "111"};
        case '0': return {"111", "101", "101", "101", "111"};
        case '1': return {"010", "110", "010", "010", "111"};
        case '2': return {"110", "001", "010", "100", "111"};
        case '3': return {"110", "001", "010", "001", "110"};
        case '4': return {"101", "101", "111", "001", "001"};
        case '5': return {"111", "100", "110", "001", "110"};
        case '6': return {"011", "100", "110", "101", "010"};
        case '7': return {"111", "001", "010", "010", "010"};
        case '8': return {"010", "101", "010", "101", "010"};
        case '9': return {"010", "101", "011", "001", "110"};
        case ' ': return {"000", "000", "000", "000", "000"};
        case '.': return {"000", "000", "000", "000", "010"};
        case ',': return {"000", "000", "000", "010", "100"};
        case '\'': return {"010", "010", "000", "000", "000"};
        case '"': return {"101", "101", "000", "000", "000"};
        case '`': return {"100", "010", "000", "000", "000"};
        case '!': return {"010", "010", "010", "000", "010"};
        case '?': return {"110", "001", "010", "000", "010"};
        case '-': return {"000", "000", "111", "000", "000"};
        case '\x01': return {"000", "000", "111", "000", "000"};
        case '\x02': return {"000", "000", "000", "000", "111"};
        case '\x03': return {"101", "000", "010", "111", "101"};
        case '\x04': return {"101", "000", "111", "101", "111"};
        case '\x05': return {"010", "000", "010", "111", "101"};
        case '+': return {"000", "010", "111", "010", "000"};
        case '=': return {"000", "111", "000", "111", "000"};
        case '_': return {"000", "000", "000", "000", "111"};
        case '*': return {"101", "010", "111", "010", "101"};
        case '#': return {"101", "111", "101", "111", "101"};
        case '%': return {"101", "001", "010", "100", "101"};
        case '@': return {"111", "101", "111", "100", "111"};
        case '$': return {"011", "110", "010", "011", "110"};
        case '^': return {"010", "101", "000", "000", "000"};
        case '~': return {"000", "011", "110", "000", "000"};
        case ':': return {"000", "010", "000", "010", "000"};
        case ';': return {"000", "010", "000", "010", "100"};
        case '/': return {"001", "001", "010", "100", "100"};
        case '\\': return {"100", "100", "010", "001", "001"};
        case '&': return {"010", "101", "010", "101", "011"};
        case '(': return {"010", "100", "100", "100", "010"};
        case ')': return {"010", "001", "001", "001", "010"};
        case '[': return {"110", "100", "100", "100", "110"};
        case ']': return {"011", "001", "001", "001", "011"};
        case '{': return {"011", "010", "110", "010", "011"};
        case '}': return {"110", "010", "011", "010", "110"};
        case '<': return {"001", "010", "100", "010", "001"};
        case '>': return {"100", "010", "001", "010", "100"};
        case '|': return {"010", "010", "010", "010", "010"};
        default: return {"000", "000", "000", "000", "000"};
    }
}
std::vector<std::string> font_pattern(char input, const Config& config) {
    if (config.big_font_style == "3x5") {
        const auto pattern = block_pattern(input);
        return {pattern.begin(), pattern.end()};
    }
    switch (static_cast<char>(std::toupper(static_cast<unsigned char>(input)))) {
        case 'A': return {"01110", "10001", "10001", "11111", "10001", "10001", "10001"};
        case 'B': return {"11110", "10001", "10001", "11110", "10001", "10001", "11110"};
        case 'C': return {"01111", "10000", "10000", "10000", "10000", "10000", "01111"};
        case 'D': return {"11110", "10001", "10001", "10001", "10001", "10001", "11110"};
        case 'E': return {"11111", "10000", "10000", "11110", "10000", "10000", "11111"};
        case 'F': return {"11111", "10000", "10000", "11110", "10000", "10000", "10000"};
        case 'G': return {"01111", "10000", "10000", "10111", "10001", "10001", "01111"};
        case 'H': return {"10001", "10001", "10001", "11111", "10001", "10001", "10001"};
        case 'I': return {"11111", "00100", "00100", "00100", "00100", "00100", "11111"};
        case 'J': return {"00111", "00010", "00010", "00010", "10010", "10010", "01100"};
        case 'K': return {"10001", "10010", "10100", "11000", "10100", "10010", "10001"};
        case 'L': return {"10000", "10000", "10000", "10000", "10000", "10000", "11111"};
        case 'M': return {"10001", "11011", "10101", "10101", "10001", "10001", "10001"};
        case 'N': return {"10001", "11001", "11001", "10101", "10011", "10011", "10001"};
        case 'O': return {"01110", "10001", "10001", "10001", "10001", "10001", "01110"};
        case 'P': return {"11110", "10001", "10001", "11110", "10000", "10000", "10000"};
        case 'Q': return {"01110", "10001", "10001", "10001", "10101", "10010", "01101"};
        case 'R': return {"11110", "10001", "10001", "11110", "10100", "10010", "10001"};
        case 'S': return {"01111", "10000", "10000", "01110", "00001", "00001", "11110"};
        case 'T': return {"11111", "00100", "00100", "00100", "00100", "00100", "00100"};
        case 'U': return {"10001", "10001", "10001", "10001", "10001", "10001", "01110"};
        case 'V': return {"10001", "10001", "10001", "10001", "10001", "01010", "00100"};
        case 'W': return {"10001", "10001", "10001", "10101", "10101", "11011", "10001"};
        case 'X': return {"10001", "10001", "01010", "00100", "01010", "10001", "10001"};
        case 'Y': return {"10001", "10001", "01010", "00100", "00100", "00100", "00100"};
        case 'Z': return {"11111", "00001", "00010", "00100", "01000", "10000", "11111"};
        case '0': return {"01110", "10001", "10011", "10101", "11001", "10001", "01110"};
        case '1': return {"00100", "01100", "00100", "00100", "00100", "00100", "01110"};
        case '2': return {"01110", "10001", "00001", "00010", "00100", "01000", "11111"};
        case '3': return {"11110", "00001", "00001", "01110", "00001", "00001", "11110"};
        case '4': return {"00010", "00110", "01010", "10010", "11111", "00010", "00010"};
        case '5': return {"11111", "10000", "10000", "11110", "00001", "00001", "11110"};
        case '6': return {"01110", "10000", "10000", "11110", "10001", "10001", "01110"};
        case '7': return {"11111", "00001", "00010", "00100", "01000", "01000", "01000"};
        case '8': return {"01110", "10001", "10001", "01110", "10001", "10001", "01110"};
        case '9': return {"01110", "10001", "10001", "01111", "00001", "00001", "01110"};
        case '"': return {"01010", "01010", "01010", "00000", "00000", "00000", "00000"};
        case '\x01': return {"00000", "00000", "00000", "11111", "00000", "00000", "00000"};
        case '\x02': return {"00000", "00000", "00000", "00000", "00000", "00000", "10101"};
        case '\x03': return {"01010", "00000", "01110", "10001", "11111", "10001", "10001"};
        case '\x04': return {"01010", "00000", "01110", "10001", "10001", "10001", "01110"};
        case '\x05': return {"00100", "01010", "00100", "01110", "10001", "11111", "10001"};
        default: {
            const auto punctuation_pattern = block_pattern(input);
            std::vector<std::string> result(7, std::string(5, '0'));
            for (size_t y = 0; y < punctuation_pattern.size(); ++y)
                result[y + 1].replace(1, 3, punctuation_pattern[y]);
            return result;
        }
    }
}
char big_font_glyph_char(const std::string& text) {
    if (text.empty()) return 0;
    const uint32_t cp = utf8_codepoint(text);
    if (cp == 0x00C4 || cp == 0x00E4 || ((cp == 'A' || cp == 'a') && text.find("\xCC\x88", 1) != std::string::npos))
        return '\x03';
    if (cp == 0x00D6 || cp == 0x00F6 || ((cp == 'O' || cp == 'o') && text.find("\xCC\x88", 1) != std::string::npos))
        return '\x04';
    if (cp == 0x00C5 || cp == 0x00E5 || cp == 0x212B ||
        ((cp == 'A' || cp == 'a') && text.find("\xCC\x8A", 1) != std::string::npos))
        return '\x05';
    if (cp < 128) {
        const unsigned char c = static_cast<unsigned char>(cp);
        return std::isalnum(c) || std::string(" .,\'\"!?-:;/&()+*#%@\\[]{}<>|=_$^~`").find(static_cast<char>(c)) !=
                                      std::string::npos
                   ? static_cast<char>(c)
                   : 0;
    }
    if (cp == 0x00A0 || cp_in(cp, 0x2000, 0x200A) || cp == 0x202F || cp == 0x205F || cp == 0x3000) return ' ';
    if (cp == 0x00AB || cp == 0x00BB || cp == 0x201C || cp == 0x201D || cp == 0x201E || cp == 0x201F || cp == 0x2033)
        return '"';
    if (cp == 0x2018 || cp == 0x2019 || cp == 0x201A || cp == 0x201B || cp == 0x02BC || cp == 0x2032) return '\'';
    if (cp == 0x2014 || cp == 0x2015) return '\x01';
    if (cp_in(cp, 0x2010, 0x2013) || cp == 0x2212 || cp == 0x00AD) return '-';
    if (cp == 0x2026) return '\x02';
    if (cp == 0x00B7 || cp == 0x2024) return '.';
    if (cp == 0x2022) return '*';
    if (cp == 0x00A1) return '!';
    if (cp == 0x00BF) return '?';
    if (cp_in(cp, 0x00C0, 0x00C5) || cp_in(cp, 0x00E0, 0x00E5)) return 'A';
    if (cp == 0x00C7 || cp == 0x00E7) return 'C';
    if (cp_in(cp, 0x00C8, 0x00CB) || cp_in(cp, 0x00E8, 0x00EB)) return 'E';
    if (cp_in(cp, 0x00CC, 0x00CF) || cp_in(cp, 0x00EC, 0x00EF)) return 'I';
    if (cp == 0x00D1 || cp == 0x00F1) return 'N';
    if (cp_in(cp, 0x00D2, 0x00D6) || cp_in(cp, 0x00F2, 0x00F6) || cp == 0x00D8 || cp == 0x00F8) return 'O';
    if (cp_in(cp, 0x00D9, 0x00DC) || cp_in(cp, 0x00F9, 0x00FC)) return 'U';
    if (cp == 0x00DD || cp == 0x00FD || cp == 0x00FF || cp == 0x0178) return 'Y';
    return 0;
}
bool big_font_safe_glyph(const TimedGlyph& glyph) {
    return big_font_glyph_char(glyph.text) != 0;
}
std::vector<TimedGlyph> sanitize_big_font_glyphs(const std::vector<TimedGlyph>& input) {
    std::vector<TimedGlyph> out;
    out.reserve(input.size());
    for (const auto& glyph : input) {
        const char projected = big_font_glyph_char(glyph.text);
        if (projected == ' ') {
            if (!out.empty() && out.back().text != " ") {
                out.push_back(glyph);
                out.back().text = " ";
            }
            continue;
        }
        if (projected) {
            out.push_back(glyph);
            out.back().text.assign(1, projected);
        }
    }
    while (!out.empty() && out.back().text == " ")
        out.pop_back();
    return out;
}
std::vector<std::vector<TimedGlyph>> wrap_glyphs(std::vector<TimedGlyph> glyphs, size_t max_chars, size_t max_lines) {
    std::vector<std::vector<TimedGlyph>> lines;
    if (max_chars < 1) max_chars = 1;
    size_t start = 0;
    while (start < glyphs.size() && lines.size() < max_lines) {
        while (start < glyphs.size() && glyphs[start].text == " ")
            ++start;
        if (start >= glyphs.size()) break;
        size_t hard_end = std::min(glyphs.size(), start + max_chars);
        size_t end = hard_end;
        if (hard_end < glyphs.size()) {
            for (size_t i = hard_end; i > start + 1; --i) {
                if (glyphs[i - 1].text == " ") {
                    end = i - 1;
                    break;
                }
            }
            if (end == start) end = hard_end;
        }
        while (end > start && glyphs[end - 1].text == " ")
            --end;
        lines.emplace_back(glyphs.begin() + static_cast<std::ptrdiff_t>(start),
                           glyphs.begin() + static_cast<std::ptrdiff_t>(end));
        start = (end < hard_end && end < glyphs.size() && glyphs[end].text == " ") ? end + 1 : end;
    }
    return lines;
}

} // namespace cider
