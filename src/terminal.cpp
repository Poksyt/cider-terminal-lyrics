// Terminal size, ANSI colour codes and drawing plain text.
#include "terminal.hpp"

namespace cider {

bool g_basic_ansi = false;
#ifdef _WIN32
std::optional<TermSize> terminal_size_from_handle(HANDLE h) {
    TermSize out;
    if (h == nullptr || h == INVALID_HANDLE_VALUE) return std::nullopt;
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (GetConsoleScreenBufferInfo(h, &info)) {
        const int view_cols = static_cast<int>(info.srWindow.Right - info.srWindow.Left + 1);
        const int view_rows = static_cast<int>(info.srWindow.Bottom - info.srWindow.Top + 1);
        if (view_cols > 0) out.cols = view_cols;
        if (view_rows > 0) out.rows = view_rows;
    } else
        return std::nullopt;
    out.cols = std::clamp(out.cols, 1, 512);
    out.rows = std::clamp(out.rows, 1, 256);
    return out;
}
#endif
TermSize terminal_size() {
    TermSize out;
#ifdef _WIN32
    if (auto live = terminal_size_from_handle(GetStdHandle(STD_OUTPUT_HANDLE))) return *live;
    HANDLE conout =
        CreateFileW(L"CONOUT$", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (conout != INVALID_HANDLE_VALUE) {
        auto live = terminal_size_from_handle(conout);
        CloseHandle(conout);
        if (live) out = *live;
    }
#else
    winsize ws{};
    int fds[] = {STDOUT_FILENO, STDERR_FILENO, STDIN_FILENO};
    for (int fd : fds) {
        if (ioctl(fd, TIOCGWINSZ, &ws) == 0 && ws.ws_col && ws.ws_row) {
            out.cols = ws.ws_col;
            out.rows = ws.ws_row;
            break;
        }
    }
    out.cols = std::clamp(out.cols, 1, 512);
    out.rows = std::clamp(out.rows, 1, 256);
#endif
    return out;
}
std::string ansi_style(const CellStyle& s, bool use_terminal_background, int bg_r, int bg_g, int bg_b) {
    char buffer[48];
    if (s.has_bg) {
        use_terminal_background = false;
        bg_r = s.br;
        bg_g = s.bg;
        bg_b = s.bb;
    }
    if (g_basic_ansi) {
        const int bright = std::max({s.r, s.g, s.b}) >= 160 ? 60 : 0;
        const int fg = (s.r >= 96 ? 1 : 0) | (s.g >= 96 ? 2 : 0) | (s.b >= 96 ? 4 : 0);
        const int bg = (bg_r >= 96 ? 1 : 0) | (bg_g >= 96 ? 2 : 0) | (bg_b >= 96 ? 4 : 0);
        std::snprintf(buffer, sizeof(buffer), "\x1b[%d;%d;%dm", s.bold ? 1 : 22, 30 + bright + fg,
                      use_terminal_background ? 49 : 40 + bg);
        return buffer;
    }
    if (use_terminal_background)
        std::snprintf(buffer, sizeof(buffer), "\x1b[%d;38;2;%d;%d;%d;49m", s.bold ? 1 : 22, s.r, s.g, s.b);
    else
        std::snprintf(buffer, sizeof(buffer), "\x1b[%d;38;2;%d;%d;%d;48;2;%d;%d;%dm", s.bold ? 1 : 22, s.r, s.g, s.b,
                      bg_r, bg_g, bg_b);
    return std::string(buffer);
}
std::string ansi_blank_style(bool use_terminal_background, int bg_r, int bg_g, int bg_b) {
    if (use_terminal_background) return "\x1b[0m\x1b[49m";
    char buffer[48];
    if (g_basic_ansi)
        std::snprintf(buffer, sizeof(buffer), "\x1b[0;%dm",
                      40 + (bg_r >= 96 ? 1 : 0) + (bg_g >= 96 ? 2 : 0) + (bg_b >= 96 ? 4 : 0));
    else
        std::snprintf(buffer, sizeof(buffer), "\x1b[0;48;2;%d;%d;%dm", bg_r, bg_g, bg_b);
    return std::string(buffer);
}
int draw_text(Screen& screen, int row, int col, const std::string& text, const CellStyle& style, int max_cells) {
    for (const auto& unit : utf8_units(utf8_clip_cells(text, max_cells)))
        col += screen.put(row, col, unit, style);
    return col;
}

} // namespace cider
