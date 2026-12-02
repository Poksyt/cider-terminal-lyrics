#pragma once
// Everything about the terminal: its size, coloured cells, the screen buffer, sending only the changed cells, and keys.
#include "core.hpp"
#ifndef _WIN32
#include <termios.h>
#endif

namespace cider {

extern bool g_basic_ansi; // true when the terminal only has the 16 basic colours

struct TermSize {
    int cols = 80;
    int rows = 24;
    bool operator==(const TermSize& o) const { return cols == o.cols && rows == o.rows; }
    bool operator!=(const TermSize& o) const { return !(*this == o); }
};
TermSize terminal_size();

class Terminal {
public:
    explicit Terminal(const Config& config)
        : alternate_screen_(config.alternate_screen), use_terminal_background_(config.use_terminal_background),
          background_r_(config.background_r), background_g_(config.background_g), background_b_(config.background_b) {
#ifdef _WIN32
        old_input_cp_ = GetConsoleCP();
        old_output_cp_ = GetConsoleOutputCP();
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
        h_ = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (h_ != INVALID_HANDLE_VALUE && GetConsoleMode(h_, &mode)) {
            old_mode_ = mode;
            ansi_ = SetConsoleMode(h_, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
        }
#else
        const char* term = std::getenv("TERM");
        ansi_ = isatty(STDOUT_FILENO) && !(term && std::string(term) == "dumb");
#endif
        if (config.terminal_mode == "plain") ansi_ = false;
        g_basic_ansi = config.terminal_mode == "basic";
#ifndef _WIN32
        if (config.terminal_mode == "auto") {
            const char* color = std::getenv("COLORTERM");
            g_basic_ansi = !color || (std::string(color) != "truecolor" && std::string(color) != "24bit");
        }
#endif
        if (g_basic_ansi) alternate_screen_ = false;
        if (ansi_) {
            std::string init;
            if (alternate_screen_) init += "\x1b[?1049h";
            init += "\x1b[0m";
            if (use_terminal_background_)
                init += "\x1b[49m";
            else if (g_basic_ansi)
                init += "\x1b[40m";
            else
                init += "\x1b[48;2;" + std::to_string(background_r_) + ';' + std::to_string(background_g_) + ';' +
                        std::to_string(background_b_) + 'm';
            init += "\x1b[?7l\x1b[?25l\x1b[2J\x1b[H";
            std::cout.write(init.data(), static_cast<std::streamsize>(init.size()));
            std::cout.flush();
        }
    }
    ~Terminal() {
        if (ansi_) {
            std::string done = g_basic_ansi ? "\x1b[0m\x1b[?7h\x1b[?25h" : "\x1b[?2026l\x1b[0m\x1b[?7h\x1b[?25h";
            if (alternate_screen_) done += "\x1b[?1049l";
            std::cout.write(done.data(), static_cast<std::streamsize>(done.size()));
            std::cout.flush();
        }
#ifdef _WIN32
        if (h_ != INVALID_HANDLE_VALUE && old_mode_) SetConsoleMode(h_, *old_mode_);
        if (old_input_cp_) SetConsoleCP(old_input_cp_);
        if (old_output_cp_) SetConsoleOutputCP(old_output_cp_);
#endif
    }
    bool ansi() const { return ansi_; }
    void apply_config(const Config& config) {
        if (!ansi_) return;
        if ((config.alternate_screen && !g_basic_ansi) != alternate_screen_) {
            std::string seq;
            if (config.alternate_screen && !g_basic_ansi)
                seq += "\x1b[?1049h";
            else
                seq += "\x1b[?1049l";
            seq += "\x1b[2J\x1b[H\x1b[?25l";
            std::cout.write(seq.data(), static_cast<std::streamsize>(seq.size()));
            std::cout.flush();
            alternate_screen_ = config.alternate_screen && !g_basic_ansi;
        }
        use_terminal_background_ = config.use_terminal_background;
        background_r_ = config.background_r;
        background_g_ = config.background_g;
        background_b_ = config.background_b;
    }

private:
    bool ansi_ = false;
    bool alternate_screen_ = true;
    bool use_terminal_background_ = true;
    int background_r_ = 0, background_g_ = 0, background_b_ = 0;
#ifdef _WIN32
    UINT old_input_cp_ = 0, old_output_cp_ = 0;
    HANDLE h_ = INVALID_HANDLE_VALUE;
    std::optional<DWORD> old_mode_;
#endif
};

struct CellStyle {
    int r = 0, g = 0, b = 0;
    bool bold = false;
    bool has_bg = false;
    int br = 0, bg = 0, bb = 0;
    bool operator==(const CellStyle& o) const {
        return r == o.r && g == o.g && b == o.b && bold == o.bold && has_bg == o.has_bg &&
               (!has_bg || (br == o.br && bg == o.bg && bb == o.bb));
    }
    bool operator!=(const CellStyle& o) const { return !(*this == o); }
};
struct Cell {
    std::string glyph = " ";
    CellStyle style{};
    int width = 1;
    bool continuation = false;
    bool operator==(const Cell& o) const {
        return glyph == o.glyph && style == o.style && width == o.width && continuation == o.continuation;
    }
    bool operator!=(const Cell& o) const { return !(*this == o); }
};
using Rgb = std::array<int, 3>;
inline Rgb mix_rgb(const Rgb& a, const Rgb& b, double t) {
    Rgb out;
    for (size_t i = 0; i < 3; ++i)
        out[i] = static_cast<int>(std::lround(a[i] + (b[i] - a[i]) * std::clamp(t, 0.0, 1.0)));
    return out;
}
inline Rgb accent_rgb(const Config& c) {
    return {c.accent_r, c.accent_g, c.accent_b};
}
inline Rgb base_rgb(const Config& c) {
    return c.use_terminal_background ? Rgb{0, 0, 0} : Rgb{c.background_r, c.background_g, c.background_b};
}
inline CellStyle rgb_style(const Rgb& fg, bool bold = false) {
    CellStyle s;
    s.r = fg[0];
    s.g = fg[1];
    s.b = fg[2];
    s.bold = bold;
    return s;
}
inline CellStyle with_bg(CellStyle s, const Rgb& bg) {
    s.has_bg = true;
    s.br = bg[0];
    s.bg = bg[1];
    s.bb = bg[2];
    return s;
}
class Screen {
public:
    Screen(int cols, int rows)
        : cols_(std::clamp(cols, 1, 512)), rows_(std::clamp(rows, 1, 256)),
          cells_(static_cast<size_t>(cols_) * static_cast<size_t>(rows_)) {}
    int cols() const { return cols_; }
    int rows() const { return rows_; }
    const Cell& at(int row, int col) const { return cells_[index(row, col)]; }
    Cell& at(int row, int col) { return cells_[index(row, col)]; }
    int put(int row, int col, const std::string& glyph, const CellStyle& style) {
        if (row < 1 || row > rows_ || col < 1 || col > cols_ || glyph.empty()) return 0;
        const auto cp = utf8_codepoint(glyph);
        if (cp < 32 || (cp >= 0x7f && cp < 0xa0)) return 0;
        int width = unicode_cell_width(glyph);
        if (width <= 0) {
            int previous = col - 1;
            if (previous > 1 && at(row, previous).continuation) --previous;
            if (previous >= 1) at(row, previous).glyph += glyph;
            return 0;
        }
        width = std::min(width, 2);
        if (col + width - 1 > cols_) return 0;
        for (int x = col; x < col + width; ++x) {
            if (at(row, x).continuation && x > 1) at(row, x - 1) = Cell{};
            if (at(row, x).width == 2 && x < cols_) at(row, x + 1) = Cell{};
            at(row, x) = Cell{};
        }
        Cell& c = at(row, col);
        c.glyph = glyph;
        c.style = style;
        c.width = width;
        c.continuation = false;
        if (width == 2) {
            Cell& next = at(row, col + 1);
            next.glyph.clear();
            next.style = style;
            next.width = 0;
            next.continuation = true;
        }
        return width;
    }
    int put_brighter(int row, int col, const std::string& glyph, const CellStyle& style) {
        if (row < 1 || row > rows_ || col < 1 || col > cols_ || glyph.empty()) return 0;
        const Cell& existing = at(row, col);
        const int old_luma = existing.glyph == " " ? -1 : existing.style.r + existing.style.g + existing.style.b;
        const int new_luma = style.r + style.g + style.b;
        if (old_luma > new_luma) return std::max(1, unicode_cell_width(glyph));
        return put(row, col, glyph, style);
    }

private:
    size_t index(int row, int col) const {
        return static_cast<size_t>(row - 1) * static_cast<size_t>(cols_) + static_cast<size_t>(col - 1);
    }
    int cols_ = 1, rows_ = 1;
    std::vector<Cell> cells_;
};
std::string ansi_style(const CellStyle& s, bool use_terminal_background, int bg_r, int bg_g, int bg_b);
std::string ansi_blank_style(bool use_terminal_background, int bg_r, int bg_g, int bg_b);

class DiffPresenter {
public:
    explicit DiffPresenter(const Config& config) { configure(config); }
    void configure(const Config& config) {
        const bool background_changed = use_terminal_background_ != config.use_terminal_background ||
                                        background_r_ != config.background_r || background_g_ != config.background_g ||
                                        background_b_ != config.background_b;
        sync_ = config.synchronized_output && !g_basic_ansi;
        use_terminal_background_ = config.use_terminal_background;
        background_r_ = config.background_r;
        background_g_ = config.background_g;
        background_b_ = config.background_b;
        if (background_changed) have_previous_ = false;
    }
    void invalidate() { have_previous_ = false; }
    // Returns true if drawing current would redraw any cell in this box (that would erase a picture there).
    bool changed_in(const Screen& current, int top, int left, int rows, int cols) const {
        if (!have_previous_ || current.cols() != previous_.cols() || current.rows() != previous_.rows()) return true;
        for (int y = std::max(1, top); y < std::min(current.rows() + 1, top + rows); ++y)
            for (int x = std::max(1, left); x < std::min(current.cols() + 1, left + cols); ++x)
                if (current.at(y, x) != previous_.at(y, x)) return true;
        return false;
    }
    void present(Screen current) {
        const bool resized =
            !have_previous_ || current.cols() != previous_.cols() || current.rows() != previous_.rows();
        if (resized) previous_ = Screen(current.cols(), current.rows());
        std::string payload;
        const size_t reserve_rows = std::min<size_t>(static_cast<size_t>(std::max(0, current.rows())), 1024);
        const size_t reserve_cols = std::min<size_t>(static_cast<size_t>(std::max(0, current.cols())), 1024);
        payload.reserve(std::min<size_t>(reserve_rows * reserve_cols * 48, 4 * 1024 * 1024));
        if (resized) {
            payload += ansi_blank_style(use_terminal_background_, background_r_, background_g_, background_b_);
            payload += "\x1b[2J";
        }
        bool changed_any = resized;
        for (int row = 1; row <= current.rows(); ++row) {
            int col = 1;
            while (col <= current.cols()) {
                while (col <= current.cols() && current.at(row, col) == previous_.at(row, col))
                    ++col;
                if (col > current.cols()) break;
                int start = col;
                if (current.at(row, start).continuation && start > 1) --start;
                int last_changed = col;
                int scan = col;
                int equal_gap = 0;
                while (scan <= current.cols()) {
                    if (current.at(row, scan) != previous_.at(row, scan)) {
                        last_changed = scan;
                        equal_gap = 0;
                    } else if (++equal_gap > 3) {
                        break;
                    }
                    ++scan;
                }
                int end = last_changed;
                if (end < current.cols() && current.at(row, end + 1).continuation) ++end;
                changed_any = true;
                char cursor[32];
                const int cursor_size = std::snprintf(cursor, sizeof(cursor), "\x1b[%d;%dH", row, start);
                if (cursor_size > 0) payload.append(cursor, static_cast<size_t>(cursor_size));
                bool have_style = false;
                bool blank_mode = false;
                CellStyle style{};
                int c = start;
                while (c <= end) {
                    const Cell& cell = current.at(row, c);
                    if (cell.continuation) {
                        ++c;
                        continue;
                    }
                    if (cell.glyph == " " && !cell.style.has_bg) {
                        if (!blank_mode) {
                            payload +=
                                ansi_blank_style(use_terminal_background_, background_r_, background_g_, background_b_);
                            blank_mode = true;
                            have_style = false;
                        }
                        payload.push_back(' ');
                        ++c;
                        continue;
                    }
                    blank_mode = false;
                    if (!have_style || cell.style != style) {
                        style = cell.style;
                        payload +=
                            ansi_style(style, use_terminal_background_, background_r_, background_g_, background_b_);
                        have_style = true;
                    }
                    payload += cell.glyph;
                    c += std::max(1, cell.width);
                }
                if (have_style || blank_mode) payload += "\x1b[0m";
                col = std::max(scan, end + 1);
            }
        }
        if (changed_any && !payload.empty()) {
            std::string out;
            out.reserve(payload.size() + 20);
            if (sync_) out += "\x1b[?2026h";
            out += payload;
            if (sync_) out += "\x1b[?2026l";
            std::cout.write(out.data(), static_cast<std::streamsize>(out.size()));
            std::cout.flush();
        }
        previous_ = std::move(current);
        have_previous_ = true;
    }

private:
    bool sync_ = true;
    bool use_terminal_background_ = true;
    int background_r_ = 0, background_g_ = 0, background_b_ = 0;
    bool have_previous_ = false;
    Screen previous_{1, 1};
};
int draw_text(Screen& screen, int row, int col, const std::string& text, const CellStyle& style, int max_cells);

enum Key : int {
    KeyNone = 0,
    KeyUp = 1000,
    KeyDown,
    KeyLeft,
    KeyRight,
    KeyPageUp,
    KeyPageDown,
    KeyHome,
    KeyEnd,
    KeyEnter,
    KeyEscape
};
// Reads keys without waiting for them. Puts the console back how it was when the app closes.
class KeyReader {
public:
    KeyReader() {
#ifdef _WIN32
        in_ = GetStdHandle(STD_INPUT_HANDLE);
        ok_ = in_ != INVALID_HANDLE_VALUE && GetConsoleMode(in_, &old_);
        // We only want plain key presses: no line mode, no echo and no mouse. Ctrl+C still works.
        if (ok_) SetConsoleMode(in_, (old_ & ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS | ENABLE_PROCESSED_INPUT);
#else
        ok_ = isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO, &old_) == 0;
        if (ok_) {
            termios raw = old_;
            raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
            raw.c_cc[VMIN] = 0;
            raw.c_cc[VTIME] = 0;
            tcsetattr(STDIN_FILENO, TCSANOW, &raw);
        }
#endif
    }
    ~KeyReader() {
#ifdef _WIN32
        if (ok_) SetConsoleMode(in_, old_);
#else
        if (ok_) tcsetattr(STDIN_FILENO, TCSANOW, &old_);
#endif
    }
    std::vector<int> poll() {
        std::vector<int> keys;
        if (!ok_) return keys;
#ifdef _WIN32
        DWORD pending = 0;
        while (GetNumberOfConsoleInputEvents(in_, &pending) && pending > 0) {
            INPUT_RECORD record{};
            DWORD read = 0;
            if (!ReadConsoleInputW(in_, &record, 1, &read) || read == 0) break;
            if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) continue;
            const auto& k = record.Event.KeyEvent;
            int key = KeyNone;
            switch (k.wVirtualKeyCode) {
                case VK_UP: key = KeyUp; break;
                case VK_DOWN: key = KeyDown; break;
                case VK_LEFT: key = KeyLeft; break;
                case VK_RIGHT: key = KeyRight; break;
                case VK_PRIOR: key = KeyPageUp; break;
                case VK_NEXT: key = KeyPageDown; break;
                case VK_HOME: key = KeyHome; break;
                case VK_END: key = KeyEnd; break;
                case VK_RETURN: key = KeyEnter; break;
                case VK_ESCAPE: key = KeyEscape; break;
                default:
                    if (k.uChar.UnicodeChar >= 32 && k.uChar.UnicodeChar < 127) key = k.uChar.UnicodeChar;
            }
            for (WORD i = 0; key != KeyNone && i < std::max<WORD>(1, k.wRepeatCount); ++i)
                keys.push_back(key);
        }
#else
        char buffer[64];
        const ssize_t count = read(STDIN_FILENO, buffer, sizeof(buffer));
        for (ssize_t i = 0; i < count; ++i) {
            const char c = buffer[i];
            if (c == '\x1b' && i + 2 < count && (buffer[i + 1] == '[' || buffer[i + 1] == 'O')) {
                const char f = buffer[i + 2];
                i += 2;
                if (f >= '0' && f <= '9' && i + 1 < count && buffer[i + 1] == '~') {
                    ++i;
                    keys.push_back(f == '5'               ? KeyPageUp
                                   : f == '6'             ? KeyPageDown
                                   : f == '1' || f == '7' ? KeyHome
                                   : f == '4' || f == '8' ? KeyEnd
                                                          : KeyNone);
                } else
                    keys.push_back(f == 'A'   ? KeyUp
                                   : f == 'B' ? KeyDown
                                   : f == 'C' ? KeyRight
                                   : f == 'D' ? KeyLeft
                                   : f == 'H' ? KeyHome
                                   : f == 'F' ? KeyEnd
                                              : KeyNone);
            } else if (c == '\x1b')
                keys.push_back(KeyEscape);
            else if (c == '\r' || c == '\n')
                keys.push_back(KeyEnter);
            else if (c >= 32 && c < 127)
                keys.push_back(c);
        }
#endif
        return keys;
    }

private:
    bool ok_ = false;
#ifdef _WIN32
    HANDLE in_ = INVALID_HANDLE_VALUE;
    DWORD old_ = 0;
#else
    termios old_{};
#endif
};

} // namespace cider
