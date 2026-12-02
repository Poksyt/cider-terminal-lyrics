// Text helpers. Cleaning text for the terminal, splitting UTF8 into characters and measuring how wide text is.
#include "core.hpp"

namespace cider {

std::string trim(std::string s) {
    auto not_space = [](unsigned char c) {
        return !std::isspace(c);
    };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    return s;
}
std::string terminal_text(std::string s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const unsigned char first = static_cast<unsigned char>(s[i]);
        size_t count = first < 0x80                     ? 1
                       : first >= 0xC2 && first <= 0xDF ? 2
                       : first >= 0xE0 && first <= 0xEF ? 3
                       : first >= 0xF0 && first <= 0xF4 ? 4
                                                        : 0;
        uint32_t cp = count == 1 ? first : count == 2 ? first & 31u : count == 3 ? first & 15u : first & 7u;
        bool valid = count != 0 && i + count <= s.size();
        for (size_t j = 1; valid && j < count; ++j) {
            const unsigned char next = static_cast<unsigned char>(s[i + j]);
            valid = (next & 0xC0u) == 0x80u;
            cp = (cp << 6) | (next & 63u);
        }
        valid = valid && !(count == 2 && cp < 0x80) && !(count == 3 && cp < 0x800) && !(count == 4 && cp < 0x10000) &&
                cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF);
        if (!valid) {
            out += "�";
            ++i;
            continue;
        }
        if (cp < 32 || (cp >= 0x7F && cp <= 0x9F) || cp == 0x061C || cp == 0x200E || cp == 0x200F ||
            (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069))
            out += ' ';
        else
            out.append(s, i, count);
        i += count;
    }
    return out;
}
std::string lower_ascii(std::string s) {
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
void append_utf8(std::string& out, unsigned codepoint) {
    if (codepoint <= 0x7F)
        out.push_back(static_cast<char>(codepoint));
    else if (codepoint <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}
std::vector<std::string> utf8_units(const std::string& s) {
    std::vector<std::string> out;
    out.reserve(s.size());
    bool join_next = false, regional = false;
    for (size_t i = 0; i < s.size();) {
        const unsigned char first = static_cast<unsigned char>(s[i]);
        size_t n = first < 0x80                     ? 1
                   : first >= 0xC2 && first <= 0xDF ? 2
                   : first >= 0xE0 && first <= 0xEF ? 3
                   : first >= 0xF0 && first <= 0xF4 ? 4
                                                    : 0;
        std::uint32_t cp = n == 1 ? first : n ? first & ((1u << (7 - n)) - 1) : 0;
        bool valid = n && i + n <= s.size();
        for (size_t k = 1; valid && k < n; ++k) {
            const auto c = static_cast<unsigned char>(s[i + k]);
            valid = (c & 0xC0) == 0x80;
            cp = (cp << 6) | (c & 0x3F);
        }
        valid = valid && !(n == 2 && cp < 0x80) && !(n == 3 && cp < 0x800) && !(n == 4 && cp < 0x10000) &&
                cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF);
        if (!valid) {
            out.push_back("�");
            ++i;
            join_next = false;
            regional = false;
            continue;
        }
        const bool mark = (cp >= 0x300 && cp <= 0x36F) || (cp >= 0x1AB0 && cp <= 0x1AFF) ||
                          (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) ||
                          (cp >= 0xFE20 && cp <= 0xFE2F) || (cp >= 0xFE00 && cp <= 0xFE0F) ||
                          (cp >= 0xE0100 && cp <= 0xE01EF) || (cp >= 0x1F3FB && cp <= 0x1F3FF) || cp == 0x200D;
        const bool flag = cp >= 0x1F1E6 && cp <= 0x1F1FF;
        if (!out.empty() && (mark || join_next || (flag && regional)))
            out.back() += s.substr(i, n);
        else
            out.push_back(s.substr(i, n));
        join_next = cp == 0x200D;
        regional = flag && !regional;
        i += n;
    }
    return out;
}
uint32_t utf8_codepoint(const std::string& u) {
    if (u.empty()) return 0;
    const auto* p = reinterpret_cast<const unsigned char*>(u.data());
    if (p[0] < 0x80) return p[0];
    if ((p[0] & 0xE0) == 0xC0 && u.size() >= 2) return static_cast<uint32_t>(((p[0] & 0x1F) << 6) | (p[1] & 0x3F));
    if ((p[0] & 0xF0) == 0xE0 && u.size() >= 3)
        return static_cast<uint32_t>(((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F));
    if ((p[0] & 0xF8) == 0xF0 && u.size() >= 4)
        return static_cast<uint32_t>(((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) |
                                     (p[3] & 0x3F));
    return p[0];
}
bool cp_in(uint32_t cp, uint32_t a, uint32_t b) {
    return cp >= a && cp <= b;
}
int unicode_cell_width(const std::string& u) {
    uint32_t cp = utf8_codepoint(u);
    if (cp == 0) return 0;
    if (u.find("\xef\xb8\x8f") != std::string::npos || cp_in(cp, 0x1F1E6, 0x1F1FF)) return 2;
    if (cp < 32 || (cp >= 0x7f && cp < 0xa0)) return 0;
    if (cp == 0x200D || cp_in(cp, 0xFE00, 0xFE0F) || cp_in(cp, 0xE0100, 0xE01EF) || cp_in(cp, 0x0300, 0x036F) ||
        cp_in(cp, 0x1AB0, 0x1AFF) || cp_in(cp, 0x1DC0, 0x1DFF) || cp_in(cp, 0x20D0, 0x20FF) ||
        cp_in(cp, 0xFE20, 0xFE2F))
        return 0;
    if (cp_in(cp, 0x1100, 0x115F) || cp == 0x2329 || cp == 0x232A || cp_in(cp, 0x2E80, 0xA4CF) ||
        cp_in(cp, 0xAC00, 0xD7A3) || cp_in(cp, 0xF900, 0xFAFF) || cp_in(cp, 0xFE10, 0xFE19) ||
        cp_in(cp, 0xFE30, 0xFE6F) || cp_in(cp, 0xFF00, 0xFF60) || cp_in(cp, 0xFFE0, 0xFFE6) ||
        cp_in(cp, 0x1F300, 0x1FAFF) || cp_in(cp, 0x20000, 0x3FFFD))
        return 2;
    return 1;
}
int text_cell_width(const std::string& s) {
    int width = 0;
    for (const auto& u : utf8_units(s))
        width += std::max(0, unicode_cell_width(u));
    return width;
}
std::string utf8_clip_cells(const std::string& s, int max_cells) {
    if (max_cells <= 0) return {};
    if (text_cell_width(s) <= max_cells) return s;
    std::string out;
    int used = 0;
    auto units = utf8_units(s);
    for (size_t i = 0; i < units.size(); ++i) {
        int w = std::max(0, unicode_cell_width(units[i]));
        if (used + w > max_cells - 1) { // leave room for the … at the end
            out += "…";
            break;
        }
        out += units[i];
        used += w;
    }
    return out;
}

} // namespace cider
