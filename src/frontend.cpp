#ifndef CIDER_APPLICATION_BUILD
#define CIDER_DECLARATIONS_ONLY
#include "backend.cpp"
#undef CIDER_DECLARATIONS_ONLY
#endif
#include <cstdio>
#include <cassert>
#include <future>
#include <complex>
#ifdef _WIN32
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <tlhelp32.h>
#include <wincodec.h>
#include <winhttp.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#else
#include <termios.h>
#include <sys/wait.h>
#include <csignal>
#endif
namespace cider {
bool g_basic_ansi = false;
struct TermSize {
    int cols = 80;
    int rows = 24;
    bool operator==(const TermSize& o) const { return cols == o.cols && rows == o.rows; }
    bool operator!=(const TermSize& o) const { return !(*this == o); }
};
#ifdef _WIN32
std::optional<TermSize> terminal_size_from_handle(HANDLE h) {
    TermSize out;
    if(h == nullptr || h == INVALID_HANDLE_VALUE) return std::nullopt;
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if(GetConsoleScreenBufferInfo(h,&info)) {
        const int view_cols = static_cast<int>(info.srWindow.Right - info.srWindow.Left + 1);
        const int view_rows = static_cast<int>(info.srWindow.Bottom - info.srWindow.Top + 1);
        if(view_cols > 0) out.cols = view_cols;
        if(view_rows > 0) out.rows = view_rows;
    } else return std::nullopt;
    out.cols = std::clamp(out.cols,1,512);
    out.rows = std::clamp(out.rows,1,256);
    return out;
}
#endif
TermSize terminal_size() {
    TermSize out;
#ifdef _WIN32
    if(auto live = terminal_size_from_handle(GetStdHandle(STD_OUTPUT_HANDLE))) return *live;
    HANDLE conout = CreateFileW(L"CONOUT$",GENERIC_READ,FILE_SHARE_READ | FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    if(conout != INVALID_HANDLE_VALUE) { auto live = terminal_size_from_handle(conout); CloseHandle(conout); if(live) out = *live; }
#else
    winsize ws{};
    int fds[] = { STDOUT_FILENO,STDERR_FILENO,STDIN_FILENO };
    for(int fd : fds) {
        if(ioctl(fd,TIOCGWINSZ,&ws) == 0 && ws.ws_col && ws.ws_row) {
            out.cols = ws.ws_col;
            out.rows = ws.ws_row;
            break;
        }
    }
    out.cols = std::clamp(out.cols,1,512);
    out.rows = std::clamp(out.rows,1,256);
#endif
    return out;
}
class Terminal {
public:
    explicit Terminal(const Config& config) : alternate_screen_(config.alternate_screen),use_terminal_background_(config.use_terminal_background),background_r_(config.background_r),background_g_(config.background_g),background_b_(config.background_b) {
#ifdef _WIN32
        old_input_cp_ = GetConsoleCP(); old_output_cp_ = GetConsoleOutputCP();
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
        h_ = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if(h_ != INVALID_HANDLE_VALUE && GetConsoleMode(h_,&mode)) {
            old_mode_ = mode;
            ansi_ = SetConsoleMode(h_,mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
        }
#else
        const char* term = std::getenv("TERM");
        ansi_ = isatty(STDOUT_FILENO) && !(term && std::string(term) == "dumb");
#endif
        if(config.terminal_mode == "plain") ansi_ = false;
        g_basic_ansi = config.terminal_mode == "basic";
#ifndef _WIN32
        if(config.terminal_mode == "auto") { const char* color = std::getenv("COLORTERM"); g_basic_ansi = !color || (std::string(color) != "truecolor" && std::string(color) != "24bit"); }
#endif
        if(g_basic_ansi) alternate_screen_ = false;
        if(ansi_) {
            std::string init;
            if(alternate_screen_) init += "\x1b[?1049h";
            init += "\x1b[0m";
            if(use_terminal_background_) init += "\x1b[49m";
            else if(g_basic_ansi) init += "\x1b[40m";
            else init += "\x1b[48;2;" + std::to_string(background_r_) + ';' + std::to_string(background_g_) + ';' + std::to_string(background_b_) + 'm';
            init += "\x1b[?7l\x1b[?25l\x1b[2J\x1b[H";
            std::cout.write(init.data(),static_cast<std::streamsize>(init.size()));
            std::cout.flush();
        }
    }
    ~Terminal() {
        if(ansi_) {
            std::string done = g_basic_ansi ? "\x1b[0m\x1b[?7h\x1b[?25h" : "\x1b[?2026l\x1b[0m\x1b[?7h\x1b[?25h";
            if(alternate_screen_) done += "\x1b[?1049l";
            std::cout.write(done.data(),static_cast<std::streamsize>(done.size()));
            std::cout.flush();
        }
#ifdef _WIN32
        if(h_ != INVALID_HANDLE_VALUE && old_mode_) SetConsoleMode(h_,*old_mode_);
        if(old_input_cp_) SetConsoleCP(old_input_cp_);
        if(old_output_cp_) SetConsoleOutputCP(old_output_cp_);
#endif
    }
    bool ansi() const { return ansi_; }
    void apply_config(const Config& config) {
        if(!ansi_) return;
        if((config.alternate_screen && !g_basic_ansi) != alternate_screen_) {
            std::string seq;
            if(config.alternate_screen && !g_basic_ansi) seq += "\x1b[?1049h";
            else seq += "\x1b[?1049l";
            seq += "\x1b[2J\x1b[H\x1b[?25l";
            std::cout.write(seq.data(),static_cast<std::streamsize>(seq.size()));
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
    int background_r_ = 0,background_g_ = 0,background_b_ = 0;
#ifdef _WIN32
    UINT old_input_cp_ = 0,old_output_cp_ = 0;
    HANDLE h_ = INVALID_HANDLE_VALUE;
    std::optional<DWORD> old_mode_;
#endif
};
uint32_t utf8_codepoint(const std::string& u) {
    if(u.empty()) return 0;
    const auto* p = reinterpret_cast<const unsigned char*>(u.data());
    if(p[0] < 0x80) return p[0];
    if((p[0] & 0xE0) == 0xC0 && u.size() >= 2) return static_cast<uint32_t>(((p[0] & 0x1F) << 6) | (p[1] & 0x3F));
    if((p[0] & 0xF0) == 0xE0 && u.size() >= 3) return static_cast<uint32_t>(((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F));
    if((p[0] & 0xF8) == 0xF0 && u.size() >= 4) return static_cast<uint32_t>(((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F));
    return p[0];
}
bool cp_in(uint32_t cp,uint32_t a,uint32_t b) { return cp >= a && cp <= b; }
int unicode_cell_width(const std::string& u) {
    uint32_t cp = utf8_codepoint(u);
    if(cp == 0) return 0;
    if(u.find("\xef\xb8\x8f") != std::string::npos || cp_in(cp,0x1F1E6,0x1F1FF)) return 2;
    if(cp < 32 || (cp >= 0x7f && cp < 0xa0)) return 0;
    if(cp == 0x200D || cp_in(cp,0xFE00,0xFE0F) || cp_in(cp,0xE0100,0xE01EF) || cp_in(cp,0x0300,0x036F) || cp_in(cp,0x1AB0,0x1AFF) || cp_in(cp,0x1DC0,0x1DFF) || cp_in(cp,0x20D0,0x20FF) || cp_in(cp,0xFE20,0xFE2F)) return 0;
    if(cp_in(cp,0x1100,0x115F) || cp == 0x2329 || cp == 0x232A || cp_in(cp,0x2E80,0xA4CF) || cp_in(cp,0xAC00,0xD7A3) || cp_in(cp,0xF900,0xFAFF) || cp_in(cp,0xFE10,0xFE19) || cp_in(cp,0xFE30,0xFE6F) || cp_in(cp,0xFF00,0xFF60) || cp_in(cp,0xFFE0,0xFFE6) || cp_in(cp,0x1F300,0x1FAFF) || cp_in(cp,0x20000,0x3FFFD)) return 2;
    return 1;
}
int text_cell_width(const std::string& s) {
    int width = 0;
    for(const auto& u : utf8_units(s)) width += std::max(0,unicode_cell_width(u));
    return width;
}
std::string utf8_clip_cells(const std::string& s,int max_cells) {
    if(max_cells <= 0) return {};
    if(text_cell_width(s) <= max_cells) return s;
    std::string out;
    int used = 0;
    auto units = utf8_units(s);
    for(size_t i = 0; i < units.size(); ++i) {
        int w = std::max(0,unicode_cell_width(units[i]));
        if(used + w > max_cells - 1) { // keep one cell for the ellipsis
            out += "…";
            break;
        }
        out += units[i];
        used += w;
    }
    return out;
}
double smoothstep(double x) {
    x = std::clamp(x,0.0,1.0);
    return x * x * (3.0 - 2.0 * x);
}
double smootherstep(double x) {
    x = std::clamp(x,0.0,1.0);
    return x * x * x * (x * (x * 6.0 - 15.0) + 10.0);
}
double transition_ease(double x,const std::string& mode) {
    x = std::clamp(x,0.0,1.0);
    if(mode == "linear") return x;
    if(mode == "smoothstep") return smoothstep(x);
    if(mode == "smootherstep") return smootherstep(x);
    if(mode == "ease_out_cubic") { const double q = 1.0 - x; return 1.0 - q*q*q; }
    if(mode == "ease_out_quint") { const double q = 1.0 - x; return 1.0 - q*q*q*q*q; }
    return x < 0.5 ? 4.0*x*x*x : 1.0 - std::pow(-2.0*x + 2.0,3.0) / 2.0;
}
struct CellStyle {
    int r = 0,g = 0,b = 0;
    bool bold = false;
    bool has_bg = false;
    int br = 0,bg = 0,bb = 0;
    bool operator==(const CellStyle& o) const { return r == o.r && g == o.g && b == o.b && bold == o.bold && has_bg == o.has_bg && (!has_bg || (br == o.br && bg == o.bg && bb == o.bb)); }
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
enum class ColorRole {
    Focus,Context,Concurrent,BackgroundVocal,Waiting,Transition,Status };
std::array<int,3> role_color(ColorRole role,const Config& config) {
    switch(role) {
        case ColorRole::Focus: return {config.focus_r,config.focus_g,config.focus_b};
        case ColorRole::Context: return {config.context_r,config.context_g,config.context_b};
        case ColorRole::Concurrent: return {config.concurrent_r,config.concurrent_g,config.concurrent_b};
        case ColorRole::BackgroundVocal: return {config.background_vocal_r,config.background_vocal_g,config.background_vocal_b};
        case ColorRole::Waiting: return {config.waiting_r,config.waiting_g,config.waiting_b};
        case ColorRole::Transition: return {config.transition_r,config.transition_g,config.transition_b};
        case ColorRole::Status: return {config.status_r,config.status_g,config.status_b};
    }
    return {255,255,255};
}
CellStyle style_for_alpha(double alpha,ColorRole role,const Config& config) {
    alpha = std::clamp(alpha,0.0,1.0);
    const int steps = std::max(2,config.color_steps);
    alpha = std::round(alpha * (steps - 1)) / static_cast<double>(steps - 1);
    const auto rgb = role_color(role,config);
    CellStyle s;
    s.r = static_cast<int>(std::lround(rgb[0] * alpha + (config.use_terminal_background ? 0 : config.background_r) * (1.0 - alpha)));
    s.g = static_cast<int>(std::lround(rgb[1] * alpha + (config.use_terminal_background ? 0 : config.background_g) * (1.0 - alpha)));
    s.b = static_cast<int>(std::lround(rgb[2] * alpha + (config.use_terminal_background ? 0 : config.background_b) * (1.0 - alpha)));
    // Low threshold: switching weight mid-fade made the letter being sung visibly pop.
    s.bold = config.bold_text && (role == ColorRole::Focus || role == ColorRole::Concurrent) && alpha > 0.2;
    return s;
}
using Rgb = std::array<int,3>;
Rgb mix_rgb(const Rgb& a,const Rgb& b,double t) {
    Rgb out;
    for(size_t i = 0;i < 3;++i) out[i] = static_cast<int>(std::lround(a[i] + (b[i] - a[i]) * std::clamp(t,0.0,1.0)));
    return out;
}
Rgb accent_rgb(const Config& c) { return {c.accent_r,c.accent_g,c.accent_b}; }
Rgb base_rgb(const Config& c) { return c.use_terminal_background ? Rgb{0,0,0} : Rgb{c.background_r,c.background_g,c.background_b}; }
CellStyle rgb_style(const Rgb& fg,bool bold = false) { CellStyle s; s.r = fg[0]; s.g = fg[1]; s.b = fg[2]; s.bold = bold; return s; }
CellStyle with_bg(CellStyle s,const Rgb& bg) { s.has_bg = true; s.br = bg[0]; s.bg = bg[1]; s.bb = bg[2]; return s; }
// Tints a letter toward the accent while it is being sung, keeping its current brightness.
double karaoke_amount(const LyricLine& line,const TimedGlyph& glyph,double t,const Config& config) {
    if(config.karaoke_glow <= 0.0 || !config.letter_by_letter || line.glyphs_are_uniform) return 0.0;
    const double since = t - glyph.onset,hold = std::max(0.08,glyph.duration);
    if(since < 0.0) return 0.0;
    return config.karaoke_glow * smootherstep(since / 0.10) * (1.0 - smootherstep((since - hold) / config.karaoke_glow_fade_seconds));
}
CellStyle glow_style(CellStyle s,double amount,const Config& config) {
    if(amount <= 0.004) return s;
    const double level = std::max({s.r,s.g,s.b}) / 255.0;
    const Rgb glow = mix_rgb(accent_rgb(config),{255,255,255},0.35);
    const Rgb out = mix_rgb({s.r,s.g,s.b},{static_cast<int>(glow[0] * level),static_cast<int>(glow[1] * level),static_cast<int>(glow[2] * level)},amount);
    s.r = out[0]; s.g = out[1]; s.b = out[2];
    return s;
}
class Screen {
public:
    Screen(int cols,int rows) : cols_(std::clamp(cols,1,512)),rows_(std::clamp(rows,1,256)),cells_(static_cast<size_t>(cols_) * static_cast<size_t>(rows_)) {}
    int cols() const { return cols_; }
    int rows() const { return rows_; }
    const Cell& at(int row,int col) const { return cells_[index(row,col)]; }
    Cell& at(int row,int col) { return cells_[index(row,col)]; }
    int put(int row,int col,const std::string& glyph,const CellStyle& style) {
        if(row < 1 || row > rows_ || col < 1 || col > cols_ || glyph.empty()) return 0;
        const auto cp = utf8_codepoint(glyph);
        if(cp < 32 || (cp >= 0x7f && cp < 0xa0)) return 0;
        int width = unicode_cell_width(glyph);
        if(width <= 0) {
            int previous = col - 1;
            if(previous > 1 && at(row,previous).continuation) --previous;
            if(previous >= 1) at(row,previous).glyph += glyph;
            return 0;
        }
        width = std::min(width,2);
        if(col + width - 1 > cols_) return 0;
        for(int x = col;x < col + width;++x) {
            if(at(row,x).continuation && x > 1) at(row,x - 1) = Cell{};
            if(at(row,x).width == 2 && x < cols_) at(row,x + 1) = Cell{};
            at(row,x) = Cell{};
        }
        Cell& c = at(row,col);
        c.glyph = glyph;
        c.style = style;
        c.width = width;
        c.continuation = false;
        if(width == 2) {
            Cell& next = at(row,col + 1);
            next.glyph.clear();
            next.style = style;
            next.width = 0;
            next.continuation = true;
        }
        return width;
    }
    int put_brighter(int row,int col,const std::string& glyph,const CellStyle& style) {
        if(row < 1 || row > rows_ || col < 1 || col > cols_ || glyph.empty()) return 0;
        const Cell& existing = at(row,col);
        const int old_luma = existing.glyph == " " ? -1 : existing.style.r + existing.style.g + existing.style.b;
        const int new_luma = style.r + style.g + style.b;
        if(old_luma > new_luma) return std::max(1,unicode_cell_width(glyph));
        return put(row,col,glyph,style);
    }
private:
    size_t index(int row,int col) const { return static_cast<size_t>(row - 1) * static_cast<size_t>(cols_) + static_cast<size_t>(col - 1); }
    int cols_ = 1,rows_ = 1;
    std::vector<Cell> cells_;
};
std::string ansi_style(const CellStyle& s,bool use_terminal_background,int bg_r,int bg_g,int bg_b) {
    char buffer[48];
    if(s.has_bg) { use_terminal_background = false; bg_r = s.br; bg_g = s.bg; bg_b = s.bb; }
    if(g_basic_ansi) { const int bright = std::max({s.r,s.g,s.b}) >= 160 ? 60 : 0; const int fg = (s.r >= 96 ? 1 : 0) | (s.g >= 96 ? 2 : 0) | (s.b >= 96 ? 4 : 0); const int bg = (bg_r >= 96 ? 1 : 0) | (bg_g >= 96 ? 2 : 0) | (bg_b >= 96 ? 4 : 0); std::snprintf(buffer,sizeof(buffer),"\x1b[%d;%d;%dm",s.bold ? 1 : 22,30 + bright + fg,use_terminal_background ? 49 : 40 + bg); return buffer; }
    if(use_terminal_background) std::snprintf(buffer,sizeof(buffer),"\x1b[%d;38;2;%d;%d;%d;49m",s.bold ? 1 : 22,s.r,s.g,s.b);
    else std::snprintf(buffer,sizeof(buffer),"\x1b[%d;38;2;%d;%d;%d;48;2;%d;%d;%dm",s.bold ? 1 : 22,s.r,s.g,s.b,bg_r,bg_g,bg_b);
    return std::string(buffer);
}
std::string ansi_blank_style(bool use_terminal_background,int bg_r,int bg_g,int bg_b) {
    if(use_terminal_background) return "\x1b[0m\x1b[49m";
    char buffer[48];
    if(g_basic_ansi) std::snprintf(buffer,sizeof(buffer),"\x1b[0;%dm",40 + (bg_r >= 96 ? 1 : 0) + (bg_g >= 96 ? 2 : 0) + (bg_b >= 96 ? 4 : 0));
    else std::snprintf(buffer,sizeof(buffer),"\x1b[0;48;2;%d;%d;%dm",bg_r,bg_g,bg_b);
    return std::string(buffer);
}
std::string selected_song_style(const Config& config) {
    std::string style = config.song_transition_style == "match" ? config.line_transition_style : config.song_transition_style;
    if(style == "burst") style = "explode";
    if(style == "wave") style = "ripple";
    return style;
}
Screen animate_window_frame(const Screen& source,double progress,bool incoming,const Config& config) {
    Screen result(source.cols(),source.rows());
    const double p = transition_ease(std::clamp(progress,0.0,1.0),"ease_out_cubic");
    const std::string style = selected_song_style(config);
    if(style == "none") return incoming ? source : result;
    if(incoming && p >= 1.0) return source;
    if(!incoming && p <= 0.0) return source;
    if((incoming && p <= 0.0) || (!incoming && p >= 1.0)) return result;
    for(int row = 1;row <= source.rows();++row) for(int col = 1;col <= source.cols();++col) {
        const Cell& cell = source.at(row,col);
        if(cell.glyph.empty() || (cell.glyph == " " && !cell.style.has_bg) || cell.continuation) continue;
        const double nx = (col - 0.5) / source.cols(),ny = (row - 0.5) / source.rows();
        double coverage = p;
        if(style == "explode" || style == "grow" || style == "ripple" || style == "curtain") {
            const double threshold = style == "curtain" ? std::abs(nx - 0.5) * 2.0 : style == "grow" ? std::max(std::abs(nx - 0.5) * 2.0,std::abs(ny - 0.5) * 2.0) : std::min(1.0,std::hypot(nx - 0.5,ny - 0.5) * 1.45);
            coverage = smoothstep((p * 1.10 - threshold) / 0.10);
        } else if(style == "swipe_left" || style == "slide_left") coverage = smoothstep((p * 1.08 - nx) / 0.08);
        else if(style == "swipe_right" || style == "slide_right") coverage = smoothstep((p * 1.08 - (1.0 - nx)) / 0.08);
        else if(style == "slide_up") coverage = smoothstep((p * 1.08 - ny) / 0.08);
        else if(style == "slide_down") coverage = smoothstep((p * 1.08 - (1.0 - ny)) / 0.08);
        else if(style == "dissolve") {
            std::uint32_t hash = static_cast<std::uint32_t>(row) * 73856093u ^ static_cast<std::uint32_t>(col) * 19349663u;
            hash ^= hash >> 13; hash *= 1274126177u; hash ^= hash >> 16;
            coverage = smoothstep((p * 1.12 - (hash & 65535u) / 65535.0) / 0.12);
        }
        coverage = std::clamp(coverage * 0.80 + p * 0.20,0.0,1.0);
        const double strength = incoming ? coverage : 1.0 - coverage;
        if(strength < 0.025) continue;
        CellStyle shaded = cell.style;
        shaded.r = static_cast<int>(std::lround(shaded.r * strength + (config.use_terminal_background ? 0 : config.background_r) * (1.0 - strength)));
        shaded.g = static_cast<int>(std::lround(shaded.g * strength + (config.use_terminal_background ? 0 : config.background_g) * (1.0 - strength)));
        shaded.b = static_cast<int>(std::lround(shaded.b * strength + (config.use_terminal_background ? 0 : config.background_b) * (1.0 - strength)));
        shaded.bold = shaded.bold && strength > 0.72;
        if(shaded.has_bg) {
            shaded.br = static_cast<int>(std::lround(shaded.br * strength + config.background_r * (config.use_terminal_background ? 0 : 1) * (1.0 - strength)));
            shaded.bg = static_cast<int>(std::lround(shaded.bg * strength + config.background_g * (config.use_terminal_background ? 0 : 1) * (1.0 - strength)));
            shaded.bb = static_cast<int>(std::lround(shaded.bb * strength + config.background_b * (config.use_terminal_background ? 0 : 1) * (1.0 - strength)));
        }
        result.put(row,col,cell.glyph,shaded);
    }
    return result;
}
class DiffPresenter {
public:
    explicit DiffPresenter(const Config& config) { configure(config); }
    void configure(const Config& config) {
        const bool background_changed = use_terminal_background_ != config.use_terminal_background || background_r_ != config.background_r || background_g_ != config.background_g || background_b_ != config.background_b;
        sync_ = config.synchronized_output && !g_basic_ansi;
        use_terminal_background_ = config.use_terminal_background;
        background_r_ = config.background_r;
        background_g_ = config.background_g;
        background_b_ = config.background_b;
        if(background_changed) have_previous_ = false;
    }
    void invalidate() { have_previous_ = false; }
    // True when presenting `current` will redraw any cell in the block (so an image over it gets erased).
    bool changed_in(const Screen& current,int top,int left,int rows,int cols) const {
        if(!have_previous_ || current.cols() != previous_.cols() || current.rows() != previous_.rows()) return true;
        for(int y = std::max(1,top);y < std::min(current.rows() + 1,top + rows);++y) for(int x = std::max(1,left);x < std::min(current.cols() + 1,left + cols);++x) if(current.at(y,x) != previous_.at(y,x)) return true;
        return false;
    }
    void present(Screen current) {
        const bool resized = !have_previous_ || current.cols() != previous_.cols() || current.rows() != previous_.rows();
        if(resized) previous_ = Screen(current.cols(),current.rows());
        std::string payload;
        const size_t reserve_rows = std::min<size_t>(static_cast<size_t>(std::max(0,current.rows())),1024);
        const size_t reserve_cols = std::min<size_t>(static_cast<size_t>(std::max(0,current.cols())),1024);
        payload.reserve(std::min<size_t>(reserve_rows * reserve_cols * 48,4 * 1024 * 1024));
        if(resized) {
            payload += ansi_blank_style(use_terminal_background_,background_r_,background_g_,background_b_);
            payload += "\x1b[2J";
        }
        bool changed_any = resized;
        for(int row = 1; row <= current.rows(); ++row) {
            int col = 1;
            while(col <= current.cols()) {
                while(col <= current.cols() && current.at(row,col) == previous_.at(row,col)) ++col;
                if(col > current.cols()) break;
                int start = col;
                if(current.at(row,start).continuation && start > 1) --start;
                int last_changed = col;
                int scan = col;
                int equal_gap = 0;
                while(scan <= current.cols()) {
                    if(current.at(row,scan) != previous_.at(row,scan)) {
                        last_changed = scan;
                        equal_gap = 0;
                    } else if(++equal_gap > 3) {
                        break;
                    }
                    ++scan;
                }
                int end = last_changed;
                if(end < current.cols() && current.at(row,end + 1).continuation) ++end;
                changed_any = true;
                char cursor[32];
                const int cursor_size = std::snprintf(cursor,sizeof(cursor),"\x1b[%d;%dH",row,start);
                if(cursor_size > 0) payload.append(cursor,static_cast<size_t>(cursor_size));
                bool have_style = false;
                bool blank_mode = false;
                CellStyle style{};
                int c = start;
                while(c <= end) {
                    const Cell& cell = current.at(row,c);
                    if(cell.continuation) { ++c; continue; }
                    if(cell.glyph == " " && !cell.style.has_bg) {
                        if(!blank_mode) {
                            payload += ansi_blank_style(use_terminal_background_,background_r_,background_g_,background_b_);
                            blank_mode = true;
                            have_style = false;
                        }
                        payload.push_back(' ');
                        ++c;
                        continue;
                    }
                    blank_mode = false;
                    if(!have_style || cell.style != style) {
                        style = cell.style;
                        payload += ansi_style(style,use_terminal_background_,background_r_,background_g_,background_b_);
                        have_style = true;
                    }
                    payload += cell.glyph;
                    c += std::max(1,cell.width);
                }
                if(have_style || blank_mode) payload += "\x1b[0m";
                col = std::max(scan,end + 1);
            }
        }
        if(changed_any && !payload.empty()) {
            std::string out;
            out.reserve(payload.size() + 20);
            if(sync_) out += "\x1b[?2026h";
            out += payload;
            if(sync_) out += "\x1b[?2026l";
            std::cout.write(out.data(),static_cast<std::streamsize>(out.size()));
            std::cout.flush();
        }
        previous_ = std::move(current);
        have_previous_ = true;
    }
private:
    bool sync_ = true;
    bool use_terminal_background_ = true;
    int background_r_ = 0,background_g_ = 0,background_b_ = 0;
    bool have_previous_ = false;
    Screen previous_{1,1};
};
int draw_text(Screen& screen,int row,int col,const std::string& text,const CellStyle& style,int max_cells) {
    for(const auto& unit : utf8_units(utf8_clip_cells(text,max_cells))) col += screen.put(row,col,unit,style);
    return col;
}
// left > 0 draws from that column instead of centering.
void draw_centered_row(Screen& screen,int row,const std::string& text,double alpha,ColorRole role,const Config& config,int left = 0) {
    if(row < 1 || row > screen.rows() || alpha < 0.008 || text.empty()) return;
    const int usable = std::max(1,screen.cols() - config.horizontal_padding * 2 - std::max(0,left - config.horizontal_padding - 1));
    std::string clipped = utf8_clip_cells(text,usable);
    int width = text_cell_width(clipped);
    int col = left > 0 ? left : std::max(1,(screen.cols() - width) / 2 + 1);
    const CellStyle style = style_for_alpha(alpha,role,config);
    for(const auto& unit : utf8_units(clipped)) {
        int w = unicode_cell_width(unit);
        if(w <= 0) { screen.put(row,col,unit,style); continue; }
        if(unit != " ") screen.put(row,col,unit,style);
        col += w;
    }
}
void draw_pause_indicator(Screen& screen,const Config& config) {
    const int padding = std::min(config.horizontal_padding,std::max(0,(screen.cols() - 1) / 2));
    const std::string label = utf8_clip_cells("⏸ Paused",std::max(1,screen.cols() - padding));
    const int left = std::max(1,screen.cols() - padding - text_cell_width(label) + 1);
    const CellStyle style = style_for_alpha(0.90,ColorRole::Status,config);
    int col = left;
    for(const auto& glyph : utf8_units(label)) { screen.put(1,col,glyph,style); col += std::max(1,unicode_cell_width(glyph)); }
}
bool visible_line(const LyricLine& line) {
    return !line.empty && !trim(line.text).empty();
}
bool line_active(const LyricLine& line,double t) {
    if(!visible_line(line)) return false;
    if(line.end > line.start) return t >= line.start && t < line.end;
    return t >= line.start && t <= line.start + 30.0;
}
std::vector<int> active_line_indices(const Lyrics& lyrics,double t) {
    std::vector<int> out;
    for(size_t i = 0; i < lyrics.lines.size(); ++i) if(line_active(lyrics.lines[i],t)) out.push_back(static_cast<int>(i));
    return out;
}
int focus_line_index(const Lyrics& lyrics,double t) {
    auto active = active_line_indices(lyrics,t);
    if(active.empty()) return -1;
    int best = -1;
    for(int idx : active) {
        const auto& line = lyrics.lines[static_cast<size_t>(idx)];
        if(line.is_background) continue;
        if(best < 0 || line.start > lyrics.lines[static_cast<size_t>(best)].start + 1e-6) best = idx;
    }
    if(best >= 0) return best;
    for(int idx : active) if(best < 0 || lyrics.lines[static_cast<size_t>(idx)].start > lyrics.lines[static_cast<size_t>(best)].start) best = idx;
    return best;
}
int active_line_index(const Lyrics& lyrics,double t) { return focus_line_index(lyrics,t); }
double glyph_focus_alpha(const LyricLine& line,const TimedGlyph& glyph,double t,const Config& config) {
    if(!config.letter_by_letter || line.glyphs_are_uniform) {
        double intro = smoothstep((t - line.start) / std::max(0.04,config.fade_seconds));
        return config.focus_dim_alpha + (1.0 - config.focus_dim_alpha) * intro;
    }
    const double reveal = std::max(config.letter_fade_seconds,glyph.duration);
    const double fade = line.end > glyph.onset ? std::min(reveal,line.end - glyph.onset) : reveal;
    double p = smoothstep((t - glyph.onset) / std::max(0.001,fade));
    return config.focus_dim_alpha + (1.0 - config.focus_dim_alpha) * p;
}
double line_transition_progress(const LyricLine& line,double t,const Config& config);
double line_animation_seconds(const LyricLine& line,const Config& config) { return line.end > line.start ? std::max(0.01,std::min(config.line_transition_seconds,(line.end - line.start) * 0.5)) : config.line_transition_seconds; }
void draw_progressive_normal_row(Screen& screen,int row,const LyricLine& line,double t,double base_alpha,double high_alpha,ColorRole role,const Config& config,int left = 0) {
    if(row < 1 || row > screen.rows() || line.text.empty()) return;
    assert(!line.glyphs.empty());
    const auto& schedule = line.glyphs;
    if(schedule.empty()) {
        draw_centered_row(screen,row,line.text,high_alpha,role,config,left);
        return;
    }
    const double tr = line_transition_progress(line,t,config);
    double row_shift = 0.0;
    double col_shift = 0.0;
    const double remaining = 1.0 - tr;
    if(config.line_transition_style == "slide_up") row_shift = (config.line_transition_rows + 2) * remaining;
    else if(config.line_transition_style == "slide_down") row_shift = -(config.line_transition_rows + 2) * remaining;
    else if(config.line_transition_style == "slide_left") col_shift = (config.line_transition_columns + 6) * remaining;
    else if(config.line_transition_style == "slide_right") col_shift = -(config.line_transition_columns + 6) * remaining;
    const int usable = std::max(1,screen.cols() - config.horizontal_padding * 2 - std::max(0,left - config.horizontal_padding - 1));
    int width = 0;
    size_t visible_count = 0;
    for(const auto& g : schedule) {
        int w = std::max(0,unicode_cell_width(g.text));
        if(width + w > usable) break;
        width += w;
        ++visible_count;
    }
    const int final_start_col = left > 0 ? left : std::max(1,(screen.cols() - width) / 2 + 1);
    int final_col = final_start_col;
    for(size_t gi = 0; gi < visible_count; ++gi) {
        const auto& g = schedule[gi];
        int w = unicode_cell_width(g.text);
        if(w <= 0) { if(final_col > final_start_col) screen.put(row,final_col,g.text,style_for_alpha(high_alpha,role,config)); continue; }
        const double p = (glyph_focus_alpha(line,g,t,config) - config.focus_dim_alpha) / (1.0 - config.focus_dim_alpha);
        double a = base_alpha + (high_alpha - base_alpha) * p;
        if(role == ColorRole::Concurrent || role == ColorRole::BackgroundVocal) { const double fade = std::max(0.01,std::min(config.layer_fade_seconds,(line.end - line.start) * 0.5)); a *= smoothstep((t - line.start) / fade) * smoothstep((line.end - t) / fade); }
        const double q = visible_count <= 1 ? 0.5 : static_cast<double>(gi) / static_cast<double>(visible_count - 1);
        const auto& ts = config.line_transition_style;
        double reveal_alpha = 1.0;
        if(tr < 0.999) {
            const double soft_q = std::max(0.005,config.transition_soft_edge_cells / std::max(1.0,static_cast<double>(visible_count)));
            auto soft_inside = [&](double inside) { return smoothstep((inside + soft_q) / soft_q); };
            if(ts == "swipe_left") reveal_alpha = soft_inside(tr - q);
            else if(ts == "swipe_right") reveal_alpha = soft_inside(q - (1.0 - tr));
            else if(ts == "grow" || ts == "curtain") reveal_alpha = soft_inside(tr - std::abs(q - 0.5) * 2.0);
            else if(ts == "dissolve") {
                std::uint32_t h = static_cast<std::uint32_t>((gi + 1) * 2654435761u);
                h ^= h >> 15;
                const double threshold = (h & 0xffffu) / 65535.0;
                reveal_alpha = smoothstep((tr - threshold + 0.10) / 0.10);
            } else if(ts == "ripple") {
                reveal_alpha = soft_inside(std::min(1.0,tr * 1.18) - std::abs(q - 0.5) * 2.0);
            }
        }
        if(reveal_alpha > 0.008 && g.text != " ") {
            const double glow = role == ColorRole::Focus ? karaoke_amount(line,g,t,config) : 0.0;
            const double explosion = ts == "explode" ? std::sin(tr * 3.141592653589793) * (1.0 - tr) : 0.0;
            const double spread = ts == "explode" ? tr : 1.0;
            const double angle = static_cast<double>(gi + 1) * 2.399963229728653;
            const double tx = final_start_col + width * 0.5 + (final_col - final_start_col - width * 0.5) * spread + col_shift + std::cos(angle) * config.layer_explode_columns * explosion;
            const double ty = row + row_shift + std::sin(angle) * config.layer_explode_rows * explosion;
            const bool sliding = ts == "explode" || ts == "slide_left" || ts == "slide_right" || ts == "slide_up" || ts == "slide_down";
            if(!sliding || !config.transition_motion_blur) {
                const int rr = static_cast<int>(std::lround(ty));
                const int cc = static_cast<int>(std::lround(tx));
                if(rr >= 1 && rr <= screen.rows() && cc >= 1 && cc <= screen.cols()) screen.put(rr,cc,g.text,glow_style(style_for_alpha(a * reveal_alpha,role,config),glow,config));
            } else {
                const int x0 = static_cast<int>(std::floor(tx));
                const int y0 = static_cast<int>(std::floor(ty));
                const double fx = tx - x0,fy = ty - y0;
                const double blur = config.transition_motion_blur_strength;
                struct Tap { int dx,dy; double w; };
                const Tap taps[] = {{0,0,(1-fx)*(1-fy)},{1,0,fx*(1-fy)},{0,1,(1-fx)*fy},{1,1,fx*fy}};
                const int primary_dx = fx >= 0.5 ? 1 : 0;
                const int primary_dy = fy >= 0.5 ? 1 : 0;
                for(const auto& tap : taps) {
                    if(tap.w <= 0.001) continue;
                    double factor = blur * tap.w;
                    if(tap.dx == primary_dx && tap.dy == primary_dy) factor += 1.0 - blur;
                    const double weighted = a * reveal_alpha * std::clamp(factor,0.0,1.0);
                    const int rr = y0 + tap.dy,cc = x0 + tap.dx;
                    if(rr >= 1 && rr <= screen.rows() && cc >= 1 && cc <= screen.cols()) screen.put_brighter(rr,cc,g.text,glow_style(style_for_alpha(weighted,role,config),glow,config));
                }
            }
        }
        final_col += w;
    }
}
std::array<std::string,5> block_pattern(char input) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(input)));
    switch(c) {
        case 'A': return {"010","101","111","101","101"};
        case 'B': return {"110","101","110","101","110"};
        case 'C': return {"011","100","100","100","011"};
        case 'D': return {"110","101","101","101","110"};
        case 'E': return {"111","100","110","100","111"};
        case 'F': return {"111","100","110","100","100"};
        case 'G': return {"011","100","101","101","011"};
        case 'H': return {"101","101","111","101","101"};
        case 'I': return {"111","010","010","010","111"};
        case 'J': return {"001","001","001","101","010"};
        case 'K': return {"101","101","110","101","101"};
        case 'L': return {"100","100","100","100","111"};
        case 'M': return {"101","111","111","101","101"};
        case 'N': return {"101","111","111","111","101"};
        case 'O': return {"010","101","101","101","010"};
        case 'P': return {"110","101","110","100","100"};
        case 'Q': return {"010","101","101","011","001"};
        case 'R': return {"110","101","110","101","101"};
        case 'S': return {"011","100","010","001","110"};
        case 'T': return {"111","010","010","010","010"};
        case 'U': return {"101","101","101","101","111"};
        case 'V': return {"101","101","101","101","010"};
        case 'W': return {"101","101","111","111","101"};
        case 'X': return {"101","101","010","101","101"};
        case 'Y': return {"101","101","010","010","010"};
        case 'Z': return {"111","001","010","100","111"};
        case '0': return {"111","101","101","101","111"};
        case '1': return {"010","110","010","010","111"};
        case '2': return {"110","001","010","100","111"};
        case '3': return {"110","001","010","001","110"};
        case '4': return {"101","101","111","001","001"};
        case '5': return {"111","100","110","001","110"};
        case '6': return {"011","100","110","101","010"};
        case '7': return {"111","001","010","010","010"};
        case '8': return {"010","101","010","101","010"};
        case '9': return {"010","101","011","001","110"};
        case ' ': return {"000","000","000","000","000"};
        case '.': return {"000","000","000","000","010"};
        case ',': return {"000","000","000","010","100"};
        case '\'': return {"010","010","000","000","000"};
        case '"': return {"101","101","000","000","000"};
        case '`': return {"100","010","000","000","000"};
        case '!': return {"010","010","010","000","010"};
        case '?': return {"110","001","010","000","010"};
        case '-': return {"000","000","111","000","000"};
        case '\x01': return {"000","000","111","000","000"};
        case '\x02': return {"000","000","000","000","111"};
        case '\x03': return {"101","000","010","111","101"};
        case '\x04': return {"101","000","111","101","111"};
        case '\x05': return {"010","000","010","111","101"};
        case '+': return {"000","010","111","010","000"};
        case '=': return {"000","111","000","111","000"};
        case '_': return {"000","000","000","000","111"};
        case '*': return {"101","010","111","010","101"};
        case '#': return {"101","111","101","111","101"};
        case '%': return {"101","001","010","100","101"};
        case '@': return {"111","101","111","100","111"};
        case '$': return {"011","110","010","011","110"};
        case '^': return {"010","101","000","000","000"};
        case '~': return {"000","011","110","000","000"};
        case ':': return {"000","010","000","010","000"};
        case ';': return {"000","010","000","010","100"};
        case '/': return {"001","001","010","100","100"};
        case '\\': return {"100","100","010","001","001"};
        case '&': return {"010","101","010","101","011"};
        case '(': return {"010","100","100","100","010"};
        case ')': return {"010","001","001","001","010"};
        case '[': return {"110","100","100","100","110"};
        case ']': return {"011","001","001","001","011"};
        case '{': return {"011","010","110","010","011"};
        case '}': return {"110","010","011","010","110"};
        case '<': return {"001","010","100","010","001"};
        case '>': return {"100","010","001","010","100"};
        case '|': return {"010","010","010","010","010"};
        default:  return {"000","000","000","000","000"};
    }
}
std::vector<std::string> font_pattern(char input,const Config& config) {
    if(config.big_font_style == "3x5") { const auto pattern = block_pattern(input); return {pattern.begin(),pattern.end()}; }
    switch(static_cast<char>(std::toupper(static_cast<unsigned char>(input)))) {
        case 'A': return {"01110","10001","10001","11111","10001","10001","10001"};
        case 'B': return {"11110","10001","10001","11110","10001","10001","11110"};
        case 'C': return {"01111","10000","10000","10000","10000","10000","01111"};
        case 'D': return {"11110","10001","10001","10001","10001","10001","11110"};
        case 'E': return {"11111","10000","10000","11110","10000","10000","11111"};
        case 'F': return {"11111","10000","10000","11110","10000","10000","10000"};
        case 'G': return {"01111","10000","10000","10111","10001","10001","01111"};
        case 'H': return {"10001","10001","10001","11111","10001","10001","10001"};
        case 'I': return {"11111","00100","00100","00100","00100","00100","11111"};
        case 'J': return {"00111","00010","00010","00010","10010","10010","01100"};
        case 'K': return {"10001","10010","10100","11000","10100","10010","10001"};
        case 'L': return {"10000","10000","10000","10000","10000","10000","11111"};
        case 'M': return {"10001","11011","10101","10101","10001","10001","10001"};
        case 'N': return {"10001","11001","11001","10101","10011","10011","10001"};
        case 'O': return {"01110","10001","10001","10001","10001","10001","01110"};
        case 'P': return {"11110","10001","10001","11110","10000","10000","10000"};
        case 'Q': return {"01110","10001","10001","10001","10101","10010","01101"};
        case 'R': return {"11110","10001","10001","11110","10100","10010","10001"};
        case 'S': return {"01111","10000","10000","01110","00001","00001","11110"};
        case 'T': return {"11111","00100","00100","00100","00100","00100","00100"};
        case 'U': return {"10001","10001","10001","10001","10001","10001","01110"};
        case 'V': return {"10001","10001","10001","10001","10001","01010","00100"};
        case 'W': return {"10001","10001","10001","10101","10101","11011","10001"};
        case 'X': return {"10001","10001","01010","00100","01010","10001","10001"};
        case 'Y': return {"10001","10001","01010","00100","00100","00100","00100"};
        case 'Z': return {"11111","00001","00010","00100","01000","10000","11111"};
        case '0': return {"01110","10001","10011","10101","11001","10001","01110"};
        case '1': return {"00100","01100","00100","00100","00100","00100","01110"};
        case '2': return {"01110","10001","00001","00010","00100","01000","11111"};
        case '3': return {"11110","00001","00001","01110","00001","00001","11110"};
        case '4': return {"00010","00110","01010","10010","11111","00010","00010"};
        case '5': return {"11111","10000","10000","11110","00001","00001","11110"};
        case '6': return {"01110","10000","10000","11110","10001","10001","01110"};
        case '7': return {"11111","00001","00010","00100","01000","01000","01000"};
        case '8': return {"01110","10001","10001","01110","10001","10001","01110"};
        case '9': return {"01110","10001","10001","01111","00001","00001","01110"};
        case '"': return {"01010","01010","01010","00000","00000","00000","00000"};
        case '\x01': return {"00000","00000","00000","11111","00000","00000","00000"};
        case '\x02': return {"00000","00000","00000","00000","00000","00000","10101"};
        case '\x03': return {"01010","00000","01110","10001","11111","10001","10001"};
        case '\x04': return {"01010","00000","01110","10001","10001","10001","01110"};
        case '\x05': return {"00100","01010","00100","01110","10001","11111","10001"};
        default: { const auto punctuation_pattern = block_pattern(input); std::vector<std::string> result(7,std::string(5,'0')); for(size_t y = 0;y < punctuation_pattern.size();++y) result[y + 1].replace(1,3,punctuation_pattern[y]); return result; }
    }
}
char big_font_glyph_char(const std::string& text) {
    if(text.empty()) return 0;
    const uint32_t cp = utf8_codepoint(text);
    if(cp == 0x00C4 || cp == 0x00E4 || ((cp == 'A' || cp == 'a') && text.find("\xCC\x88",1) != std::string::npos)) return '\x03';
    if(cp == 0x00D6 || cp == 0x00F6 || ((cp == 'O' || cp == 'o') && text.find("\xCC\x88",1) != std::string::npos)) return '\x04';
    if(cp == 0x00C5 || cp == 0x00E5 || cp == 0x212B || ((cp == 'A' || cp == 'a') && text.find("\xCC\x8A",1) != std::string::npos)) return '\x05';
    if(cp < 128) { const unsigned char c = static_cast<unsigned char>(cp); return std::isalnum(c) || std::string(" .,\'\"!?-:;/&()+*#%@\\[]{}<>|=_$^~`").find(static_cast<char>(c)) != std::string::npos ? static_cast<char>(c) : 0; }
    if(cp == 0x00A0 || cp_in(cp,0x2000,0x200A) || cp == 0x202F || cp == 0x205F || cp == 0x3000) return ' ';
    if(cp == 0x00AB || cp == 0x00BB || cp == 0x201C || cp == 0x201D || cp == 0x201E || cp == 0x201F || cp == 0x2033) return '"';
    if(cp == 0x2018 || cp == 0x2019 || cp == 0x201A || cp == 0x201B || cp == 0x02BC || cp == 0x2032) return '\'';
    if(cp == 0x2014 || cp == 0x2015) return '\x01';
    if(cp_in(cp,0x2010,0x2013) || cp == 0x2212 || cp == 0x00AD) return '-';
    if(cp == 0x2026) return '\x02';
    if(cp == 0x00B7 || cp == 0x2024) return '.';
    if(cp == 0x2022) return '*';
    if(cp == 0x00A1) return '!';
    if(cp == 0x00BF) return '?';
    if(cp_in(cp,0x00C0,0x00C5) || cp_in(cp,0x00E0,0x00E5)) return 'A';
    if(cp == 0x00C7 || cp == 0x00E7) return 'C';
    if(cp_in(cp,0x00C8,0x00CB) || cp_in(cp,0x00E8,0x00EB)) return 'E';
    if(cp_in(cp,0x00CC,0x00CF) || cp_in(cp,0x00EC,0x00EF)) return 'I';
    if(cp == 0x00D1 || cp == 0x00F1) return 'N';
    if(cp_in(cp,0x00D2,0x00D6) || cp_in(cp,0x00F2,0x00F6) || cp == 0x00D8 || cp == 0x00F8) return 'O';
    if(cp_in(cp,0x00D9,0x00DC) || cp_in(cp,0x00F9,0x00FC)) return 'U';
    if(cp == 0x00DD || cp == 0x00FD || cp == 0x00FF || cp == 0x0178) return 'Y';
    return 0;
}
bool big_font_safe_glyph(const TimedGlyph& glyph) {
    return big_font_glyph_char(glyph.text) != 0;
}
std::vector<TimedGlyph> sanitize_big_font_glyphs(const std::vector<TimedGlyph>& input) {
    std::vector<TimedGlyph> out;
    out.reserve(input.size());
    for(const auto& glyph : input) {
        const char projected = big_font_glyph_char(glyph.text);
        if(projected == ' ') {
            if(!out.empty() && out.back().text != " ") { out.push_back(glyph); out.back().text = " "; }
            continue;
        }
        if(projected) { out.push_back(glyph); out.back().text.assign(1,projected); }
    }
    while(!out.empty() && out.back().text == " ") out.pop_back();
    return out;
}
std::vector<std::vector<TimedGlyph>> wrap_glyphs(std::vector<TimedGlyph> glyphs,size_t max_chars,size_t max_lines) {
    std::vector<std::vector<TimedGlyph>> lines;
    if(max_chars < 1) max_chars = 1;
    size_t start = 0;
    while(start < glyphs.size() && lines.size() < max_lines) {
        while(start < glyphs.size() && glyphs[start].text == " ") ++start;
        if(start >= glyphs.size()) break;
        size_t hard_end = std::min(glyphs.size(),start + max_chars);
        size_t end = hard_end;
        if(hard_end < glyphs.size()) {
            for(size_t i = hard_end; i > start + 1; --i) {
                if(glyphs[i - 1].text == " ") { end = i - 1; break; }
            }
            if(end == start) end = hard_end;
        }
        while(end > start && glyphs[end - 1].text == " ") --end;
        lines.emplace_back(glyphs.begin() + static_cast<std::ptrdiff_t>(start),glyphs.begin() + static_cast<std::ptrdiff_t>(end));
        start = (end < hard_end && end < glyphs.size() && glyphs[end].text == " ") ? end + 1 : end;
    }
    return lines;
}
struct BigFontLayout {
    int width = 5;
    int height = 7;
    double scale_x = 1.0;
    double scale_y = 1.0;
    int glyph_width = 5;
    int glyph_height = 7;
    int spacing = 1;
    int line_gap = 1;
    int total_height = 0;
    std::vector<std::vector<TimedGlyph>> lines;
};
BigFontLayout big_font_layout(const LyricLine& line,const Config& config,int cols,int rows) {
    BigFontLayout layout;
    layout.width = config.big_font_style == "3x5" ? 3 : 5;
    layout.height = config.big_font_style == "3x5" ? 5 : 7;
    layout.scale_x = config.big_font_width_scale > 0 ? config.big_font_width_scale : config.big_font_scale;
    layout.scale_y = config.big_font_height_scale > 0 ? config.big_font_height_scale : config.big_font_scale;
    layout.glyph_width = std::max(1,static_cast<int>(std::ceil(layout.width * layout.scale_x)));
    layout.glyph_height = std::max(1,static_cast<int>(std::ceil(layout.height * layout.scale_y)));
    layout.spacing = static_cast<int>(std::ceil(config.big_font_letter_spacing * layout.scale_x));
    layout.line_gap = config.big_font_line_gap;
    const int usable = std::max(1,cols - config.horizontal_padding * 2);
    if(layout.glyph_width < 2 || layout.glyph_height < 2 || usable < layout.glyph_width || rows < layout.glyph_height) return layout;
    assert(line.text.empty() || !line.glyphs.empty());
    const auto& schedule = line.glyphs;
    if(std::any_of(schedule.begin(),schedule.end(),[](const TimedGlyph& glyph){return !big_font_safe_glyph(glyph);})) return layout;
    if(schedule.empty()) return layout;
    const size_t max_chars = static_cast<size_t>(std::max(1,(usable + layout.spacing) / (layout.glyph_width + layout.spacing)));
    const size_t max_lines = static_cast<size_t>(std::clamp((rows - 8 + layout.line_gap) / (layout.glyph_height + layout.line_gap),1,3));
    layout.lines = wrap_glyphs(sanitize_big_font_glyphs(schedule),max_chars,max_lines);
    if(!layout.lines.empty()) layout.total_height = static_cast<int>(layout.lines.size()) * (layout.glyph_height + layout.line_gap) - layout.line_gap;
    return layout;
}
size_t visible_big_glyphs(const BigFontLayout& layout) {
    size_t count = 0;
    for(const auto& row:layout.lines) for(const auto& glyph:row) if(glyph.text != " ") ++count;
    return count;
}
size_t source_big_glyphs(const LyricLine& line) {
    size_t count = 0;
    assert(line.text.empty() || !line.glyphs.empty());
    const auto& schedule = line.glyphs;
    for(const auto& glyph:schedule) { const char projected = big_font_glyph_char(glyph.text); if(projected && projected != ' ') ++count; }
    return count;
}
Config compute_fitted_font_config(const LyricLine& line,const Config& config,int cols,int rows) {
    if(!config.big_font || !config.big_font_auto_fit) return config;
    if(std::any_of(line.glyphs.begin(),line.glyphs.end(),[](const TimedGlyph& glyph){return !big_font_safe_glyph(glyph);})) return config;
    const size_t required = source_big_glyphs(line);
    auto fits = [&](const Config& value) {
        const auto layout = big_font_layout(line,value,cols,rows);
        return layout.total_height > 0 && layout.total_height <= std::max(1,rows - 2) && visible_big_glyphs(layout) == required;
    };
    if(fits(config)) return config;
    const double sx = config.big_font_width_scale > 0.0 ? config.big_font_width_scale : config.big_font_scale;
    const double sy = config.big_font_height_scale > 0.0 ? config.big_font_height_scale : config.big_font_scale;
    Config candidate = config;
    double high = 1.0,low = 0.0;
    for(int step = 1;step <= 64;++step) {
        const double fraction = 1.0 - step / 64.0;
        candidate.big_font_width_scale = std::max(0.1,sx * fraction); candidate.big_font_height_scale = std::max(0.1,sy * fraction);
        if(fits(candidate)) { low = fraction; high = fraction + 1.0 / 64.0; break; }
    }
    if(low == 0.0) { candidate.big_font_width_scale = 0.1; candidate.big_font_height_scale = 0.1; return candidate; }
    for(int i = 0;i < 10;++i) { const double middle = (low + high) * 0.5; candidate.big_font_width_scale = std::max(0.1,sx * middle); candidate.big_font_height_scale = std::max(0.1,sy * middle); if(fits(candidate)) low = middle; else high = middle; }
    candidate.big_font_width_scale = std::max(0.1,sx * low); candidate.big_font_height_scale = std::max(0.1,sy * low);
    return candidate;
}
Config fitted_font_config(const LyricLine& line,const Config& config,int cols,int rows) {
    if(!config.big_font || !config.big_font_auto_fit) return config;
    struct FitCache { bool valid = false; std::string text,style; std::array<double,8> settings{}; int cols = 0,rows = 0; double width = 0.0,height = 0.0; };
    static thread_local FitCache cache;
    const std::array<double,8> settings{config.big_font_scale,config.big_font_width_scale,config.big_font_height_scale,static_cast<double>(config.big_font_letter_spacing),static_cast<double>(config.big_font_line_gap),static_cast<double>(config.horizontal_padding),static_cast<double>(line.glyphs.size()),0.0};
    if(!cache.valid || cache.text != line.text || cache.style != config.big_font_style || cache.settings != settings || cache.cols != cols || cache.rows != rows) {
        const Config fitted = compute_fitted_font_config(line,config,cols,rows);
        cache.valid = true; cache.text = line.text; cache.style = config.big_font_style; cache.settings = settings; cache.cols = cols; cache.rows = rows; cache.width = fitted.big_font_width_scale; cache.height = fitted.big_font_height_scale;
    }
    Config result = config; result.big_font_width_scale = cache.width; result.big_font_height_scale = cache.height;
    return result;
}
std::vector<LyricLine> wrapped_plain_focus(const LyricLine& line,const Config& config,int cols) {
    assert(line.text.empty() || !line.glyphs.empty());
    const auto& glyphs = line.glyphs;
    const int usable = std::max(1,cols - 2 * std::min(config.horizontal_padding,std::max(0,(cols - 1) / 4)));
    std::vector<LyricLine> wrapped;
    LyricLine current = line;
    current.text.clear(); current.glyphs.clear();
    int width = 0;
    for(const auto& glyph:glyphs) {
        const int glyph_width = std::max(0,unicode_cell_width(glyph.text));
        if(width + glyph_width > usable && !current.glyphs.empty()) { wrapped.push_back(current); current.text.clear(); current.glyphs.clear(); width = 0; }
        current.text += glyph.text; current.glyphs.push_back(glyph); width += glyph_width;
    }
    if(!current.glyphs.empty()) wrapped.push_back(current);
    return wrapped;
}
int block_line_width(const std::vector<TimedGlyph>& glyphs,const BigFontLayout& layout) {
    return glyphs.empty() ? 0 : static_cast<int>(glyphs.size()) * (layout.glyph_width + layout.spacing) - layout.spacing;
}
const std::vector<std::vector<std::string>>& scaled_font_pattern(char c,const Config& config,const BigFontLayout& layout) {
    static thread_local std::string cached_style;
    static thread_local double cached_x = 0.0,cached_y = 0.0;
    static thread_local std::map<char,std::vector<std::vector<std::string>>> cache;
    if(cached_style != config.big_font_style || cached_x != layout.scale_x || cached_y != layout.scale_y) { cache.clear(); cached_style = config.big_font_style; cached_x = layout.scale_x; cached_y = layout.scale_y; }
    const auto found = cache.find(c);
    if(found != cache.end()) return found->second;
    const auto source = font_pattern(c,config);
    std::vector<std::vector<std::string>> result(static_cast<size_t>(layout.glyph_height),std::vector<std::string>(static_cast<size_t>(layout.glyph_width)));
    const bool integral = std::abs(layout.scale_x - std::round(layout.scale_x)) < 0.000001 && std::abs(layout.scale_y - std::round(layout.scale_y)) < 0.000001;
    const int bits[4][2] = {{0,3},{1,4},{2,5},{6,7}};
    for(int y = 0;y < layout.glyph_height;++y) for(int x = 0;x < layout.glyph_width;++x) {
        if(integral) {
            if(source[static_cast<size_t>(y / layout.scale_y)][static_cast<size_t>(x / layout.scale_x)] == '1') result[static_cast<size_t>(y)][static_cast<size_t>(x)] = "█";
            continue;
        }
        unsigned mask = 0;
        for(int dy = 0;dy < 4;++dy) for(int dx = 0;dx < 2;++dx) {
            const double left = (x + dx * 0.5) / layout.scale_x;
            const double top = (y + dy * 0.25) / layout.scale_y;
            const double right = (x + (dx + 1) * 0.5) / layout.scale_x;
            const double bottom = (y + (dy + 1) * 0.25) / layout.scale_y;
            double covered = 0.0;
            for(int py = std::max(0,static_cast<int>(std::floor(top)));py < std::min(layout.height,static_cast<int>(std::ceil(bottom)));++py) for(int px = std::max(0,static_cast<int>(std::floor(left)));px < std::min(layout.width,static_cast<int>(std::ceil(right)));++px) if(source[static_cast<size_t>(py)][static_cast<size_t>(px)] == '1') covered += std::max(0.0,std::min(right,px + 1.0) - std::max(left,static_cast<double>(px))) * std::max(0.0,std::min(bottom,py + 1.0) - std::max(top,static_cast<double>(py)));
            if(covered / ((right - left) * (bottom - top)) >= 0.25) mask |= 1u << bits[dy][dx];
        }
        if(mask) append_utf8(result[static_cast<size_t>(y)][static_cast<size_t>(x)],0x2800u + mask);
    }
    return cache.emplace(c,std::move(result)).first->second;
}
double line_transition_progress(const LyricLine& line,double t,const Config& config) {
    if(config.line_transition_style == "none" || line.start < 0.0) return 1.0;
    const double elapsed = t - line.start;
    if(elapsed <= 0.0) return 0.0;
    return transition_ease(elapsed / line_animation_seconds(line,config),config.line_transition_easing);
}
double transition_cell_alpha(const std::string& style,double progress,int row,int col,int top,int bottom,int left,int right,double soft_edge_cells) {
    if(progress >= 0.999 || style == "none" || style == "burst" || style == "wave") return 1.0;
    const double w = std::max(1,right - left + 1);
    const double h = std::max(1,bottom - top + 1);
    const double nx = (col - left + 0.5) / w;
    const double ny = (row - top + 0.5) / h;
    const double soft_x = std::max(0.001,soft_edge_cells / w);
    const double soft_y = std::max(0.001,soft_edge_cells / h);
    auto edge_alpha = [](double signed_inside,double soft) {
        if(soft <= 0.001) return signed_inside >= 0.0 ? 1.0 : 0.0;
        return smoothstep((signed_inside + soft) / soft);
    };
    if(style == "swipe_left") return edge_alpha(progress - nx,soft_x);
    if(style == "swipe_right") return edge_alpha(nx - (1.0 - progress),soft_x);
    if(style == "grow") {
        const double d = std::max(std::abs(nx - 0.5) * 2.0,std::abs(ny - 0.5) * 2.0);
        return edge_alpha(progress - d,std::max(soft_x,soft_y));
    }
    if(style == "curtain") {
        const double d = std::abs(nx - 0.5) * 2.0;
        return edge_alpha(progress - d,soft_x * 2.0);
    }
    if(style == "dissolve") {
        std::uint32_t x = static_cast<std::uint32_t>(row) * 73856093u ^ static_cast<std::uint32_t>(col) * 19349663u;
        x ^= x >> 13; x *= 1274126177u; x ^= x >> 16;
        const double threshold = (x & 0xffffu) / 65535.0;
        const double soft = std::max(0.04,std::min(0.30,soft_edge_cells * 0.04));
        return smoothstep((progress - threshold + soft) / soft);
    }
    if(style == "ripple") {
        const double dx = (nx - 0.5) * 1.55;
        const double dy = (ny - 0.5) * 2.0;
        const double distance = std::sqrt(dx * dx + dy * dy);
        return edge_alpha(progress * 1.25 - distance,std::max(soft_x,soft_y));
    }
    return 1.0;
}
int draw_big_focus(Screen& screen,int top,const LyricLine& line,double t,const Config& config) {
    const auto layout = big_font_layout(line,config,screen.cols(),screen.rows());
    if(layout.lines.empty()) { draw_progressive_normal_row(screen,top,line,t,config.focus_dim_alpha,1.0,ColorRole::Focus,config); return 1; }
    const auto& wrapped = layout.lines;
    const int cell_w = layout.glyph_width + layout.spacing;
    const int total_h = layout.total_height;
    int max_width = 1;
    for(const auto& logical : wrapped) max_width = std::max(max_width,block_line_width(logical,layout));
    const int box_left = std::max(1,(screen.cols() - max_width) / 2 + 1);
    const int box_right = std::min(screen.cols(),box_left + max_width - 1);
    const int box_top = top;
    const int box_bottom = std::min(screen.rows(),top + total_h - 1);
    const double tr = line_transition_progress(line,t,config);
    const std::string& style_name = config.line_transition_style;
    double slide_dx = 0.0,slide_dy = 0.0;
    double morph_scale = 1.0;
    const bool vertical_morph = config.vertical_slide_morph && (style_name == "slide_up" || style_name == "slide_down") && tr < 0.999;
    const double box_center_x = (box_left + box_right) * 0.5;
    const double box_center_y = (box_top + box_bottom) * 0.5;
    if(tr < 0.999) {
        const double remaining = 1.0 - tr;
        if(vertical_morph) {
            const double inactive_center = style_name == "slide_up" ? static_cast<double>(box_bottom + config.context_focus_gap + config.vertical_slide_source_gap + 1) : static_cast<double>(box_top - config.context_focus_gap - config.vertical_slide_source_gap - 1);
            slide_dy = (inactive_center - box_center_y) * remaining;
            morph_scale = config.vertical_slide_start_scale + (1.0 - config.vertical_slide_start_scale) * tr;
            const double source_row = inactive_center + (box_center_y - inactive_center) * tr;
            const double source_fade = config.vertical_slide_source_alpha * (1.0 - smootherstep(std::clamp(tr / 0.72,0.0,1.0)));
            draw_centered_row(screen,static_cast<int>(std::lround(source_row)),line.text,source_fade,ColorRole::Context,config);
        } else {
            if(style_name == "slide_up") slide_dy = (config.line_transition_rows + 4) * remaining;
            else if(style_name == "slide_down") slide_dy = -(config.line_transition_rows + 4) * remaining;
        }
        if(style_name == "slide_left") slide_dx = (config.line_transition_columns + 8) * remaining;
        else if(style_name == "slide_right") slide_dx = -(config.line_transition_columns + 8) * remaining;
    }
    int y = top;
    for(const auto& logical : wrapped) {
        const int width = block_line_width(logical,layout);
        const int left = std::max(1,(screen.cols() - width) / 2 + 1);
        for(size_t gi = 0; gi < logical.size(); ++gi) {
            const auto& g = logical[gi];
            char c = (g.text.size() == 1 && static_cast<unsigned char>(g.text[0]) < 128) ? g.text[0] : '?';
            const auto& pat = scaled_font_pattern(c,config,layout);
            double alpha = glyph_focus_alpha(line,g,t,config);
            const double glow = karaoke_amount(line,g,t,config);
            if(style_name == "grow" || style_name == "swipe_left" || style_name == "swipe_right" || style_name == "slide_left" || style_name == "slide_right" || style_name == "slide_up" || style_name == "slide_down" || style_name == "dissolve" || style_name == "ripple" || style_name == "curtain") {
                if(vertical_morph) alpha *= 0.18 + 0.82 * smootherstep(tr);
                else alpha *= 0.40 + 0.60 * std::clamp(tr * 1.35,0.0,1.0);
            }
            const int gx = left + static_cast<int>(gi) * cell_w;
            for(int py = 0;py < layout.glyph_height;++py) {
                const int final_row = y + py;
                for(int px = 0;px < layout.glyph_width;++px) {
                    if(pat[static_cast<size_t>(py)][static_cast<size_t>(px)].empty()) continue;
                    const int final_col = gx + px;
                    const double mask_alpha = transition_cell_alpha(style_name,tr,final_row,final_col,box_top,box_bottom,box_left,box_right,config.transition_soft_edge_cells);
                    if(mask_alpha < 0.01) continue;
                    const double tx = box_center_x + (final_col - box_center_x) * morph_scale + slide_dx;
                    const double ty = box_center_y + (final_row - box_center_y) * morph_scale + slide_dy;
                    const bool sliding = style_name == "slide_left" || style_name == "slide_right" || style_name == "slide_up" || style_name == "slide_down";
                    if(!sliding || !config.transition_motion_blur) {
                        const int row = static_cast<int>(std::lround(ty));
                        const int col = static_cast<int>(std::lround(tx));
                        const CellStyle st = glow_style(style_for_alpha(alpha * mask_alpha,ColorRole::Focus,config),glow,config);
                        if(row >= 1 && row <= screen.rows() && col >= 1 && col <= screen.cols()) screen.put(row,col,pat[static_cast<size_t>(py)][static_cast<size_t>(px)],st);
                    } else {
                        const int x0 = static_cast<int>(std::floor(tx));
                        const int y0 = static_cast<int>(std::floor(ty));
                        const double fx = tx - x0;
                        const double fy = ty - y0;
                        const double blur = config.transition_motion_blur_strength;
                        struct Tap { int dx,dy; double w; };
                        const Tap taps[] = {
                            {0,0,(1.0-fx)*(1.0-fy)},{1,0,fx*(1.0-fy)},{0,1,(1.0-fx)*fy},{1,1,fx*fy}
                        };
                        const int primary_dx = fx >= 0.5 ? 1 : 0;
                        const int primary_dy = fy >= 0.5 ? 1 : 0;
                        for(const auto& tap : taps) {
                            if(tap.w <= 0.001) continue;
                            double factor = blur * tap.w;
                            if(tap.dx == primary_dx && tap.dy == primary_dy) factor += 1.0 - blur;
                            const double weighted = alpha * mask_alpha * std::clamp(factor,0.0,1.0);
                            const CellStyle st = glow_style(style_for_alpha(weighted,ColorRole::Focus,config),glow,config);
                            const int row = y0 + tap.dy,col = x0 + tap.dx;
                            if(row >= 1 && row <= screen.rows() && col >= 1 && col <= screen.cols()) screen.put_brighter(row,col,pat[static_cast<size_t>(py)][static_cast<size_t>(px)],st);
                        }
                    }
                }
            }
        }
        y += layout.glyph_height + layout.line_gap;
    }
    return y - top - layout.line_gap;
}
struct GapInfo {
    int previous = -1;
    int next = -1;
    double start = 0.0;
    double end = 0.0;
};
std::vector<int> primary_visible_indices(const Lyrics& lyrics) {
    std::vector<int> out;
    for(size_t i = 0; i < lyrics.lines.size(); ++i) if(visible_line(lyrics.lines[i]) && !lyrics.lines[i].is_background) out.push_back(static_cast<int>(i));
    if(out.empty()) {
        for(size_t i = 0; i < lyrics.lines.size(); ++i) if(visible_line(lyrics.lines[i])) out.push_back(static_cast<int>(i));
    }
    return out;
}
int display_focus_line_index(const Lyrics& lyrics,double t,double waiting_min_gap) {
    int active = focus_line_index(lyrics,t);
    if(active >= 0) return active;
    auto seq = primary_visible_indices(lyrics);
    if(seq.empty()) return -1;
    int previous = -1;
    int next = -1;
    for(int idx : seq) {
        const auto& line = lyrics.lines[static_cast<size_t>(idx)];
        if(line.start <= t) previous = idx;
        if(line.start > t) { next = idx; break; }
    }
    if(previous >= 0 && next >= 0) {
        const auto& a = lyrics.lines[static_cast<size_t>(previous)];
        const auto& b = lyrics.lines[static_cast<size_t>(next)];
        double gap_start = a.end > a.start ? a.end : a.start;
        double gap = b.start - gap_start;
        if(gap < waiting_min_gap) return previous;
        return -1;
    }
    if(previous >= 0) return previous;
    if(next >= 0 && lyrics.lines[static_cast<size_t>(next)].start < waiting_min_gap) return next;
    return -1;
}
std::optional<GapInfo> waiting_gap_at(const Lyrics& lyrics,double t,double min_gap) {
    if(!active_line_indices(lyrics,t).empty()) return std::nullopt;
    auto visible = primary_visible_indices(lyrics);
    if(visible.empty()) return std::nullopt;
    const auto& first = lyrics.lines[static_cast<size_t>(visible.front())];
    if(first.start >= min_gap && t >= 0.0 && t < first.start) return GapInfo{-1,visible.front(),0.0,first.start};
    for(size_t n = 0; n + 1 < visible.size(); ++n) {
        int a = visible[n],b = visible[n + 1];
        double start = lyrics.lines[static_cast<size_t>(a)].end;
        double end = lyrics.lines[static_cast<size_t>(b)].start;
        if(end - start >= min_gap && t >= start && t < end) return GapInfo{a,b,start,end};
    }
    return std::nullopt;
}
std::optional<GapInfo> gap_before_line(const Lyrics& lyrics,int line_index,double min_gap) {
    if(line_index < 0 || static_cast<size_t>(line_index) >= lyrics.lines.size()) return std::nullopt;
    int previous = -1;
    for(int i = line_index - 1; i >= 0; --i) {
        if(visible_line(lyrics.lines[static_cast<size_t>(i)]) && !lyrics.lines[static_cast<size_t>(i)].is_background) {
            previous = i;
            break;
        }
    }
    double start = previous >= 0 ? lyrics.lines[static_cast<size_t>(previous)].end : 0.0;
    double end = lyrics.lines[static_cast<size_t>(line_index)].start;
    if(end - start >= min_gap) return GapInfo{previous,line_index,start,end};
    return std::nullopt;
}
void draw_point(Screen& screen,int row,int col,const std::string& glyph,double alpha,const Config& config,ColorRole role = ColorRole::Waiting) {
    if(row < 1 || row > screen.rows() || col < 1 || col > screen.cols() || alpha < 0.008) return;
    screen.put(row,col,glyph,style_for_alpha(alpha,role,config));
}
void draw_waiting_dots(Screen& screen,int center,double elapsed,const Config& config) {
    constexpr double pi = 3.14159265358979323846;
    double intro = smoothstep(elapsed / std::max(0.05,config.fade_seconds));
    double base_phase = elapsed / config.waiting_dot_period * (2.0 * pi);
    const int spacing = std::min(6,std::max(0,(screen.cols() - 1) / 2));
    const int center_col = screen.cols() / 2 + 1;
    for(int i = 0; i < 3; ++i) {
        double phase = base_phase - static_cast<double>(i) * 0.88;
        double wave = (std::sin(phase) + 1.0) * 0.5;
        double bounce = smootherstep(wave);
        int lift = static_cast<int>(std::lround(config.waiting_bounce_rows * bounce));
        int row = center - lift;
        int col = center_col + (i - 1) * spacing;
        std::string glyph = bounce > 0.72 ? "●" : (bounce > 0.30 ? "•" : "·");
        double alpha = intro * (0.30 + 0.70 * bounce);
        draw_point(screen,row,col,glyph,alpha,config,ColorRole::Waiting);
    }
}
void draw_wait_explosion(Screen& screen,int center,const Lyrics& lyrics,int line_index,double t,const Config& config) {
    if(!config.waiting_animation) return;
    auto gap = gap_before_line(lyrics,line_index,config.waiting_min_gap);
    if(!gap) return;
    double elapsed = t - gap->end;
    if(elapsed < 0.0 || elapsed > config.waiting_explode_seconds) return;
    double p = std::clamp(elapsed / config.waiting_explode_seconds,0.0,1.0);
    double move = smootherstep(p);
    double alpha = 1.0 - smoothstep(p);
    int center_col = screen.cols() / 2 + 1;
    static const std::array<std::pair<int,int>,9> dirs{{
        {-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1},{0,-2}
    }};
    for(size_t i = 0; i < dirs.size(); ++i) {
        auto [dx0,dy0] = dirs[i];
        int dx = static_cast<int>(std::lround(dx0 * config.waiting_explode_columns * move));
        int dy = static_cast<int>(std::lround(dy0 * (config.waiting_bounce_rows + 1) * 0.65 * move));
        std::string glyph = p < 0.30 ? "●" : (p < 0.67 ? "•" : "·");
        draw_point(screen,center + dy,center_col + dx,glyph,alpha * (0.72 + 0.28 * (static_cast<double>(i % 3) / 2.0)),config,ColorRole::Transition);
    }
}
void draw_line_transition(Screen& screen,int center_row,const LyricLine& line,double t,const Config& config) {
    if((config.line_transition_style != "burst" && config.line_transition_style != "wave") || line.start < 0.0) return;
    const double elapsed = t - line.start;
    const double seconds = line_animation_seconds(line,config);
    if(elapsed < 0.0 || elapsed > seconds) return;
    const double p = std::clamp(elapsed / seconds,0.0,1.0);
    const double move = transition_ease(p,config.line_transition_easing);
    const double alpha = 1.0 - smoothstep(p);
    const int center_col = screen.cols() / 2 + 1;
    if(config.line_transition_style == "wave") {
        const int half = std::max(2,config.line_transition_columns);
        const int points = std::max(4,config.line_transition_particles);
        constexpr double pi = 3.14159265358979323846;
        for(int i = 0; i < points; ++i) {
            const double q = points <= 1 ? 0.5 : static_cast<double>(i) / (points - 1);
            const double x = (q * 2.0 - 1.0) * half;
            const double y = std::sin(q * pi * 4.0 - p * pi * 2.0) * config.line_transition_rows * (1.0 - p);
            draw_point(screen,center_row + static_cast<int>(std::lround(y)),center_col + static_cast<int>(std::lround(x)),(i % 3 == 0 ? "*" : "."),alpha * (0.55 + 0.45 * std::sin(q * pi)),config,ColorRole::Transition);
        }
        return;
    }
    constexpr double pi = 3.14159265358979323846;
    const int points = std::max(4,config.line_transition_particles);
    for(int i = 0; i < points; ++i) {
        const double angle = (2.0 * pi * i) / points + (i % 2 ? 0.17 : -0.09);
        const double radial = 0.35 + 0.65 * ((i % 5) / 4.0);
        const int dx = static_cast<int>(std::lround(std::cos(angle) * config.line_transition_columns * radial * move));
        const int dy = static_cast<int>(std::lround(std::sin(angle) * config.line_transition_rows * radial * move));
        const char* glyph = p < 0.28 ? "*" : (p < 0.68 ? "+" : ".");
        draw_point(screen,center_row + dy,center_col + dx,glyph,alpha * (0.62 + 0.38 * radial),config,ColorRole::Transition);
    }
}
struct ContextPlan {
    int before = 0;
    int after = 0;
    int focus_top = 1;
};
struct VisualState {
    std::string lyrics_key;
    std::map<int,int> active_lane_for_line;
    bool waiting = false;
    int waiting_next = -1;
    double waiting_start = 0.0;
    double waiting_intro = 0.0;
    Clock::time_point waiting_since{};
    int burst_line = -1;
    bool bursting = false;
    double burst_intro = 0.0;
    Clock::time_point burst_since{};
    std::string list_key;
    double list_scroll = 0.0;
    Clock::time_point list_tick{};
    bool list_animating = false;
    int manual_scroll = 0;
    Clock::time_point manual_until{};
};
struct ActiveLayerPlacement {
    int index = -1;
    int lane = 0;
    int row = 1;
};
const std::string& visual_lyrics_key(const Lyrics& lyrics) { return lyrics.visual_key; }

ContextPlan make_context_plan(int screen_rows,int focus_height,int upper_extra_rows,int lower_extra_rows,int available_before,int available_after,const Config& config,int fixed_focus_top = 0) {
    ContextPlan plan;
    available_before = config.show_previous ? std::max(0,available_before) : 0;
    available_after = config.show_next ? std::max(0,available_after) : 0;
    const int edge = std::clamp(config.context_edge_margin,0,std::max(0,(screen_rows - 1) / 2));
    const int step = std::max(1,config.line_spacing);
    const int usable_rows = std::max(1,screen_rows - edge * 2);
    focus_height = std::clamp(focus_height,1,usable_rows);
    upper_extra_rows = std::max(0,upper_extra_rows);
    lower_extra_rows = std::max(0,lower_extra_rows);
    int centered_top = std::max(1,(screen_rows - focus_height) / 2 + 1);
    centered_top = std::clamp(centered_top,edge + 1,std::max(edge + 1,screen_rows - edge - focus_height + 1));
    if(!config.lock_focus_center) centered_top = std::clamp(edge + 1 + std::min(available_before,config.context_auto ? available_before : config.context_before) * step + (available_before > 0 ? config.context_focus_gap : 0) + upper_extra_rows,edge + 1,std::max(edge + 1,screen_rows - edge - focus_height + 1 - lower_extra_rows));
    if(fixed_focus_top > 0) centered_top = std::clamp(fixed_focus_top,edge + 1,std::max(edge + 1,screen_rows - edge - focus_height + 1));
    plan.focus_top = centered_top;
    const int top_near = plan.focus_top - upper_extra_rows - config.context_focus_gap - 1;
    const int top_far = edge + 1;
    const int bottom_near = plan.focus_top + focus_height + lower_extra_rows + config.context_focus_gap;
    const int bottom_far = screen_rows - edge;
    auto side_capacity = [&](int near_row,int far_row) -> int {
        if(near_row < 1 || far_row < 1) return 0;
        int span = std::abs(near_row - far_row);
        if(config.context_layout == "spread") return span + 1;
        return span / step + 1;
    };
    int cap_before = top_near >= top_far ? side_capacity(top_near,top_far) : 0;
    int cap_after = bottom_near <= bottom_far ? side_capacity(bottom_near,bottom_far) : 0;
    if(config.context_auto) {
        plan.before = std::min(available_before,cap_before);
        plan.after = std::min(available_after,cap_after);
    } else {
        plan.before = std::min({config.context_before,available_before,cap_before});
        plan.after = std::min({config.context_after,available_after,cap_after});
    }
    if(config.context_max_lines > 0) {
        while(plan.before + plan.after > config.context_max_lines) {
            if(plan.before > plan.after && plan.before > 0) --plan.before;
            else if(plan.after > 0) --plan.after;
            else if(plan.before > 0) --plan.before;
            else break;
        }
    }
    return plan;
}
int spread_row_near_to_far(int ordinal,int count,int near_row,int far_row) {
    if(count <= 0) return near_row;
    if(count == 1) return (near_row + far_row) / 2;
    double f = static_cast<double>(ordinal - 1) / static_cast<double>(count - 1);
    return static_cast<int>(std::lround(near_row + (far_row - near_row) * f));
}
std::pair<std::vector<int>,std::vector<int>> context_candidates(const Lyrics& lyrics,int focus_idx,const std::set<int>& excluded) {
    std::vector<int> before,after;
    auto seq = primary_visible_indices(lyrics);
    auto it = std::find(seq.begin(),seq.end(),focus_idx);
    if(it == seq.end()) return {before,after};
    const int pos = static_cast<int>(std::distance(seq.begin(),it));
    for(int p = pos - 1; p >= 0; --p) {
        int idx = seq[static_cast<size_t>(p)];
        if(!excluded.count(idx)) before.push_back(idx);
    }
    for(int p = pos + 1; p < static_cast<int>(seq.size()); ++p) {
        int idx = seq[static_cast<size_t>(p)];
        if(!excluded.count(idx)) after.push_back(idx);
    }
    return {before,after};
}
std::vector<int> unique_active_layers(const Lyrics& lyrics,int focus_idx,double t) {
    std::vector<int> candidates;
    for(size_t i = 0;i < lyrics.lines.size();++i) {
        const int idx = static_cast<int>(i);
        if(idx == focus_idx || !line_active(lyrics.lines[i],t)) continue;
        const auto& line = lyrics.lines[i];
        const auto same = [&](int other) { const auto& value = lyrics.lines[static_cast<size_t>(other)]; return line.text == value.text && line.start == value.start && line.end == value.end && line.is_background == value.is_background && line.is_duet == value.is_duet; };
        if(focus_idx >= 0 && static_cast<size_t>(focus_idx) < lyrics.lines.size() && same(focus_idx)) continue;
        if(std::none_of(candidates.begin(),candidates.end(),same)) candidates.push_back(idx);
    }
    return candidates;
}
std::vector<ActiveLayerPlacement> plan_active_layers(const Lyrics& lyrics,int focus_idx,double t,int focus_top,int focus_height,int screen_rows,const Config& config,VisualState& visual,int& upper_reserved_rows,int& lower_reserved_rows) {
    upper_reserved_rows = 0;
    lower_reserved_rows = 0;
    const std::string& key = visual_lyrics_key(lyrics);
    if(visual.lyrics_key != key) {
        visual.lyrics_key = key;
        visual.active_lane_for_line.clear();
    }
    if(!config.multilayer_lyrics) {
        visual.active_lane_for_line.clear();
        return {};
    }
    auto candidates = unique_active_layers(lyrics,focus_idx,t);
    if(candidates.empty()) {
        visual.active_lane_for_line.clear();
        return {};
    }
    const int edge = std::clamp(config.context_edge_margin,0,std::max(0,(screen_rows - 1) / 2));
    const int gap = std::max(0,config.active_layer_gap);
    const int step = 1 + std::max(0,config.active_layer_spacing);
    const int first_above = focus_top - gap - 1;
    const int first_below = focus_top + focus_height + gap;
    const int top_capacity = first_above >= edge + 1 ? 1 + (first_above - (edge + 1)) / step : 0;
    const int bottom_capacity = first_below <= screen_rows - edge ? 1 + ((screen_rows - edge) - first_below) / step : 0;
    const int physical_capacity = top_capacity + bottom_capacity;
    if(physical_capacity <= 0) {
        visual.active_lane_for_line.clear();
        return {};
    }
    std::stable_sort(candidates.begin(),candidates.end(),[&](int a,int b) { const auto& A = lyrics.lines[static_cast<size_t>(a)]; const auto& B = lyrics.lines[static_cast<size_t>(b)]; auto rank = [](const LyricLine& x) { if(!x.is_background && !x.is_duet) return 0; if(x.is_duet && !x.is_background) return 1; return 2; }; if(rank(A) != rank(B)) return rank(A) < rank(B); if(A.start != B.start) return A.start < B.start; return a < b; });
    int visible_limit = physical_capacity;
    if(!config.multilayer_auto_fit && config.max_active_layers > 0) visible_limit = std::min(visible_limit,config.max_active_layers);
    if(static_cast<int>(candidates.size()) > visible_limit) candidates.resize(static_cast<size_t>(visible_limit));
    std::set<int> selected(candidates.begin(),candidates.end());
    for(auto it = visual.active_lane_for_line.begin(); it != visual.active_lane_for_line.end();) {
        const int lane = it->second;
        const bool valid_side = lane < 0 ? -lane <= top_capacity : lane <= bottom_capacity;
        if(!selected.count(it->first) || lane == 0 || !valid_side) it = visual.active_lane_for_line.erase(it);
        else ++it;
    }
    std::set<int> used;
    for(const auto& [idx,lane] : visual.active_lane_for_line) used.insert(lane);
    auto first_free = [&](int sign) -> int {
        const int cap = sign < 0 ? top_capacity : bottom_capacity;
        for(int n = 1; n <= cap; ++n) {
            int lane = sign * n;
            if(!used.count(lane)) return lane;
        }
        return 0;
    };
    for(int idx : candidates) {
        if(visual.active_lane_for_line.count(idx)) continue;
        const auto& line = lyrics.lines[static_cast<size_t>(idx)];
        int preferred = line.is_background ? +1 : (idx < focus_idx ? -1 : +1);
        if(line.is_duet && !line.is_background && idx < focus_idx) preferred = -1;
        int lane = first_free(preferred);
        if(lane == 0) lane = first_free(-preferred);
        if(lane != 0) {
            visual.active_lane_for_line[idx] = lane;
            used.insert(lane);
        }
    }
    std::vector<ActiveLayerPlacement> out;
    for(int idx : candidates) {
        auto it = visual.active_lane_for_line.find(idx);
        if(it == visual.active_lane_for_line.end()) continue;
        int lane = it->second;
        int row = lane < 0 ? first_above - ((-lane) - 1) * step : first_below + (lane - 1) * step;
        if(row < edge + 1 || row > screen_rows - edge) continue;
        out.push_back({idx,lane,row});
        int reserved = gap + 1 + (std::abs(lane) - 1) * step;
        if(lane < 0) upper_reserved_rows = std::max(upper_reserved_rows,reserved);
        else lower_reserved_rows = std::max(lower_reserved_rows,reserved);
    }
    return out;
}
void draw_context_around(Screen& screen,const Lyrics& lyrics,int focus_top,int focus_height,int upper_reserved_rows,int lower_reserved_rows,const std::vector<int>& before_indices,const std::vector<int>& after_indices,const ContextPlan& plan,const Config& config) {
    const int step = std::max(1,config.line_spacing);
    const int edge = std::max(0,config.context_edge_margin);
    const int top_near = focus_top - upper_reserved_rows - config.context_focus_gap - 1;
    const int top_far = edge + 1;
    for(int d = 1; d <= plan.before && d <= static_cast<int>(before_indices.size()); ++d) {
        const auto& line = lyrics.lines[static_cast<size_t>(before_indices[static_cast<size_t>(d - 1)])];
        double a = config.context_alpha * std::max(0.42,1.0 - 0.10 * (d - 1));
        int row = config.context_layout == "spread" ? spread_row_near_to_far(d,plan.before,top_near,top_far) : top_near - (d - 1) * step;
        draw_centered_row(screen,row,line.text,a,ColorRole::Context,config);
    }
    const int bottom_near = focus_top + focus_height + lower_reserved_rows + config.context_focus_gap;
    const int bottom_far = screen.rows() - edge;
    for(int d = 1; d <= plan.after && d <= static_cast<int>(after_indices.size()); ++d) {
        const auto& line = lyrics.lines[static_cast<size_t>(after_indices[static_cast<size_t>(d - 1)])];
        double a = config.context_alpha * std::max(0.42,1.0 - 0.10 * (d - 1));
        int row = config.context_layout == "spread" ? spread_row_near_to_far(d,plan.after,bottom_near,bottom_far) : bottom_near + (d - 1) * step;
        draw_centered_row(screen,row,line.text,a,ColorRole::Context,config);
    }
}
void draw_wait_context(Screen& screen,const Lyrics& lyrics,const GapInfo& gap,int wait_top,int wait_height,const ContextPlan& plan,const Config& config) {
    auto seq = primary_visible_indices(lyrics);
    int prev_pos = -1,next_pos = -1;
    for(size_t i = 0; i < seq.size(); ++i) {
        if(seq[i] == gap.previous) prev_pos = static_cast<int>(i);
        if(seq[i] == gap.next) next_pos = static_cast<int>(i);
    }
    const int step = std::max(1,config.line_spacing);
    const int edge = std::max(0,config.context_edge_margin);
    if(prev_pos >= 0) {
        const int near_row = wait_top - config.context_focus_gap - 1;
        const int far_row = edge + 1;
        int count = std::min(plan.before,prev_pos + 1);
        for(int d = 0; d < count; ++d) {
            int idx = seq[static_cast<size_t>(prev_pos - d)];
            int row = config.context_layout == "spread" ? spread_row_near_to_far(d + 1,count,near_row,far_row) : wait_top - config.context_focus_gap - 1 - d * step;
            double a = config.context_alpha * std::max(0.42,1.0 - 0.10 * d);
            draw_centered_row(screen,row,lyrics.lines[static_cast<size_t>(idx)].text,a,ColorRole::Context,config);
        }
    }
    if(next_pos >= 0) {
        int count = std::min(plan.after,static_cast<int>(seq.size()) - next_pos);
        const int near_row = wait_top + wait_height + config.context_focus_gap;
        const int far_row = screen.rows() - edge;
        for(int d = 0; d < count; ++d) {
            int idx = seq[static_cast<size_t>(next_pos + d)];
            int row = config.context_layout == "spread" ? spread_row_near_to_far(d + 1,count,near_row,far_row) : wait_top + wait_height + config.context_focus_gap + d * step;
            double a = config.context_alpha * std::max(0.42,1.0 - 0.10 * d);
            draw_centered_row(screen,row,lyrics.lines[static_cast<size_t>(idx)].text,a,ColorRole::Context,config);
        }
    }
}
void draw_list_view(Screen& screen,const Lyrics& lyrics,double t,const Config& config,VisualState& visual,Clock::time_point now) {
    const auto seq = primary_visible_indices(lyrics);
    visual.list_animating = false;
    if(seq.empty()) return;
    const int focus = focus_line_index(lyrics,t);
    int anchor = 0;
    for(size_t i = 0;i < seq.size();++i) {
        if(seq[i] == focus) { anchor = static_cast<int>(i); break; }
        if(lyrics.lines[static_cast<size_t>(seq[i])].start <= t) anchor = static_cast<int>(i);
    }
    const bool highlighted = line_active(lyrics.lines[static_cast<size_t>(seq[static_cast<size_t>(anchor)])],t);
    if(now >= visual.manual_until) visual.manual_scroll = 0;
    visual.manual_scroll = std::clamp(visual.manual_scroll,-anchor,static_cast<int>(seq.size()) - 1 - anchor);
    const double target = anchor + visual.manual_scroll;
    if(visual.list_key != lyrics.visual_key || config.list_scroll_seconds <= 0.0) { visual.list_key = lyrics.visual_key; visual.list_scroll = target; }
    else {
        const double dt = std::clamp(std::chrono::duration<double>(now - visual.list_tick).count(),0.0,0.25);
        visual.list_scroll += (target - visual.list_scroll) * (1.0 - std::exp(-dt * 4.0 / config.list_scroll_seconds));
        if(std::abs(target - visual.list_scroll) < 0.01) visual.list_scroll = target;
    }
    visual.list_tick = now;
    visual.list_animating = visual.list_scroll != target;
    const int step = std::max(1,config.line_spacing);
    const int center = std::max(1,screen.rows() * 2 / 5);
    const int pad = std::min(config.horizontal_padding,std::max(0,(screen.cols() - 8) / 4));
    const int left = config.list_alignment == "left" ? pad + 3 : 0;
    Config row_config = config;
    row_config.horizontal_padding = pad;
    for(size_t i = 0;i < seq.size();++i) {
        const double distance = static_cast<double>(i) - visual.list_scroll;
        const int row = static_cast<int>(std::lround(center + distance * step));
        if(row < 1 || row > screen.rows()) continue;
        const auto& line = lyrics.lines[static_cast<size_t>(seq[i])];
        if(highlighted && static_cast<int>(i) == anchor) {
            draw_progressive_normal_row(screen,row,line,t,std::max(config.focus_dim_alpha,0.55),1.0,ColorRole::Focus,row_config,left);
            int text_left = left;
            if(left <= 0) text_left = std::max(1,(screen.cols() - text_cell_width(utf8_clip_cells(line.text,std::max(1,screen.cols() - pad * 2)))) / 2 + 1);
            screen.put(row,std::max(1,text_left - 2),"▶",style_for_alpha(1.0,ColorRole::Focus,config));
            const Rgb bar = mix_rgb(accent_rgb(config),base_rgb(config),0.30);
            for(int col = std::max(1,pad);col <= std::min(screen.cols(),screen.cols() - pad + 1);++col) screen.at(row,col).style = with_bg(screen.at(row,col).style,bar);
            if(!gap_before_line(lyrics,seq[i],config.waiting_min_gap)) draw_line_transition(screen,row,line,t,config);
        } else if(line_active(line,t)) draw_progressive_normal_row(screen,row,line,t,config.concurrent_alpha * 0.42,config.concurrent_alpha,ColorRole::Concurrent,row_config,left);
        else draw_centered_row(screen,row,line.text,config.context_alpha * std::max(0.25,1.0 - 0.12 * (std::abs(distance) - 1.0)),ColorRole::Context,row_config,left);
    }
}
Screen compose_frame(const Lyrics* lyrics,double t,const std::string& status,const Config& requested_config,TermSize size,VisualState& visual,Clock::time_point now = Clock::now()) {
    Config config = requested_config;
    if(config.view == "compact") config.big_font = false;
    Screen screen(size.cols,size.rows);
    if(!lyrics || lyrics->lines.empty()) {
        visual.active_lane_for_line.clear();
        visual.lyrics_key.clear();
        visual.waiting = false;
        visual.burst_line = -1; visual.bursting = false;
        draw_centered_row(screen,std::max(1,size.rows / 2),status.empty() ? "Waiting for lyrics…" : status,0.76,ColorRole::Status,config);
        return screen;
    }
    if(config.view == "list") {
        visual.waiting = false; visual.bursting = false;
        draw_list_view(screen,*lyrics,t,config,visual,now);
        return screen;
    }
    visual.list_animating = false;
    if(config.waiting_animation && focus_line_index(*lyrics,t) < 0) {
        if(auto gap = waiting_gap_at(*lyrics,t,config.waiting_min_gap)) {
            const auto& key = visual_lyrics_key(*lyrics);
            if(!visual.waiting || visual.lyrics_key != key || visual.waiting_next != gap->next || visual.waiting_start != gap->start) { visual.waiting_since = now; visual.waiting_intro = std::max(0.0,t - gap->start); visual.waiting_next = gap->next; visual.waiting_start = gap->start; }
            visual.waiting = true; visual.lyrics_key = key; visual.burst_line = -1; visual.bursting = false;
            visual.active_lane_for_line.clear();
            auto seq = primary_visible_indices(*lyrics);
            int prev_pos = -1,next_pos = -1;
            for(size_t i = 0; i < seq.size(); ++i) {
                if(seq[i] == gap->previous) prev_pos = static_cast<int>(i);
                if(seq[i] == gap->next) next_pos = static_cast<int>(i);
            }
            int available_before = prev_pos >= 0 ? prev_pos + 1 : 0;
            int available_after = next_pos >= 0 ? static_cast<int>(seq.size()) - next_pos : 0;
            int wait_height = std::max(1,config.waiting_bounce_rows + 1);
            ContextPlan plan = make_context_plan(size.rows,wait_height,0,0,available_before,available_after,config);
            int wait_top = plan.focus_top;
            int center = wait_top + config.waiting_bounce_rows;
            draw_wait_context(screen,*lyrics,*gap,wait_top,wait_height,plan,config);
            draw_waiting_dots(screen,center,visual.waiting_intro + std::max(0.0,std::chrono::duration<double>(now - visual.waiting_since).count()),config);
            return screen;
        }
    }
    visual.waiting = false; visual.bursting = false;
    int idx = display_focus_line_index(*lyrics,t,config.waiting_min_gap);
    if(idx < 0) return screen;
    const auto& focus = lyrics->lines[static_cast<size_t>(idx)];
    if(visual.burst_line != idx || visual.lyrics_key != visual_lyrics_key(*lyrics)) { visual.burst_line = idx; visual.burst_intro = t - focus.start; visual.burst_since = now; }
    const double burst_elapsed = visual.burst_intro + std::max(0.0,std::chrono::duration<double>(now - visual.burst_since).count());
    visual.bursting = config.waiting_animation && gap_before_line(*lyrics,idx,config.waiting_min_gap).has_value() && burst_elapsed >= 0.0 && burst_elapsed < config.waiting_explode_seconds;
    const Config focus_config = fitted_font_config(focus,config,size.cols,size.rows);
    const auto focus_layout = big_font_layout(focus,focus_config,size.cols,size.rows);
    const bool use_big_font = config.big_font && focus_layout.total_height > 0 && visible_big_glyphs(focus_layout) == source_big_glyphs(focus);
    Config plain_config = config;
    plain_config.horizontal_padding = std::min(config.horizontal_padding,std::max(0,(size.cols - 1) / 4));
    const auto plain_lines = use_big_font ? std::vector<LyricLine>{} : wrapped_plain_focus(focus,plain_config,size.cols);
    const int plain_height = std::min(std::max(1,size.rows - 2),static_cast<int>(plain_lines.size()));
    const int actual_h = use_big_font ? focus_layout.total_height : std::max(1,plain_height);
    std::set<int> excluded;
    for(int a : active_line_indices(*lyrics,t)) excluded.insert(a);
    excluded.insert(idx);
    auto [before_indices,after_indices] = context_candidates(*lyrics,idx,excluded);
    ContextPlan anchor = make_context_plan(size.rows,actual_h,0,0,static_cast<int>(before_indices.size()),static_cast<int>(after_indices.size()),config);
    const int focus_top = anchor.focus_top;
    if(use_big_font) draw_big_focus(screen,focus_top,focus,t,focus_config);
    else if(!plain_lines.empty()) {
        int first = 0;
        if(static_cast<int>(plain_lines.size()) > plain_height && focus.end > focus.start) first = static_cast<int>(std::floor(std::clamp((t - focus.start) / (focus.end - focus.start),0.0,1.0) * static_cast<double>(plain_lines.size() - static_cast<size_t>(plain_height))));
        for(int i = 0;i < plain_height;++i) draw_progressive_normal_row(screen,focus_top + i,plain_lines[static_cast<size_t>(first + i)],t,config.focus_dim_alpha,1.0,ColorRole::Focus,plain_config);
    }
    int upper_reserved = 0,lower_reserved = 0;
    auto placements = plan_active_layers(*lyrics,idx,t,focus_top,actual_h,size.rows,config,visual,upper_reserved,lower_reserved);
    for(const auto& placement : placements) {
        const auto& line = lyrics->lines[static_cast<size_t>(placement.index)];
        const bool concurrent_primary = !line.is_background;
        const double high = concurrent_primary ? config.concurrent_alpha : config.layer_alpha;
        const double base = concurrent_primary ? std::max(config.focus_dim_alpha,high * 0.42) : high * 0.35;
        Config layer_config = config;
        layer_config.line_transition_style = config.layer_transition_style;
        layer_config.line_transition_seconds = config.layer_transition_seconds;
        Config particle_config = layer_config;
        if(particle_config.line_transition_style == "explode") { particle_config.line_transition_style = "burst"; particle_config.line_transition_columns = static_cast<int>(config.layer_explode_columns); particle_config.line_transition_rows = static_cast<int>(config.layer_explode_rows); }
        draw_line_transition(screen,placement.row,line,t,particle_config);
        draw_progressive_normal_row(screen,placement.row,line,t,base,high,concurrent_primary ? ColorRole::Concurrent : ColorRole::BackgroundVocal,layer_config);
    }
    ContextPlan context_plan = make_context_plan(size.rows,actual_h,upper_reserved,lower_reserved,static_cast<int>(before_indices.size()),static_cast<int>(after_indices.size()),config,focus_top);
    draw_context_around(screen,*lyrics,focus_top,actual_h,upper_reserved,lower_reserved,before_indices,after_indices,context_plan,config);
    if(!gap_before_line(*lyrics,idx,config.waiting_min_gap)) draw_line_transition(screen,focus_top + actual_h / 2,focus,t,config);
    draw_wait_explosion(screen,focus_top + actual_h / 2,*lyrics,idx,focus.start + burst_elapsed,config);
    return screen;
}
Screen compose_loading_frame(const Config& config,TermSize size,Clock::time_point now) {
    Screen screen(size.cols,size.rows);
    Config loading_config = config;
    loading_config.horizontal_padding = std::min(config.horizontal_padding,std::max(0,(size.cols - 15) / 2));
    const std::string label = utf8_clip_cells("Loading lyrics…",std::max(1,size.cols - loading_config.horizontal_padding * 2));
    const int width = text_cell_width(label);
    const int left = (size.cols - width) / 2 + 1;
    const int height = std::min(3,size.rows);
    const int top = (size.rows - height) / 2 + 1;
    draw_centered_row(screen,top,label,0.76,ColorRole::Status,loading_config);
    const double phase = std::fmod(std::chrono::duration<double>(now.time_since_epoch()).count(),config.waiting_dot_period) / config.waiting_dot_period;
    const int dots = std::min(3,(width + 1) / 2);
    const int dots_left = left + (width - (dots * 2 - 1)) / 2;
    for(int i = 0;i < dots && height > 1;++i) {
        const double alpha = config.waiting_animation ? 0.30 + 0.65 * (std::sin(phase * 6.283185307179586 - i * 1.4) + 1.0) * 0.5 : 0.65;
        draw_point(screen,top + height - 1,dots_left + i * 2,"•",alpha,config);
    }
    return screen;
}
Screen combine_transition_frames(const Screen& outgoing,const Screen& incoming,double progress,const Config& config) {
    Screen result = animate_window_frame(outgoing,progress,false,config);
    const Screen overlay = animate_window_frame(incoming,progress,true,config);
    for(int row = 1;row <= result.rows();++row) for(int col = 1;col <= result.cols();++col) {
        const Cell& cell = overlay.at(row,col);
        if(!cell.continuation && (cell.glyph != " " || cell.style.has_bg) && !cell.glyph.empty()) result.put_brighter(row,col,cell.glyph,cell.style);
    }
    return result;
}
struct SongWindowTransition {
    enum class Phase { Visible,Covering,Loading,Revealing,Restoring };
    struct Snapshot {
        std::shared_ptr<const Lyrics> lyrics;
        double time = 0.0;
        double blend = 1.0;
        std::string status;
        std::string loading_status;
        VisualState visual;
        Config effect;
        bool animated(const Config& config) const { return config.waiting_animation && (visual.waiting || visual.bursting || (blend < 1.0 && loading_status.empty())); }
        Screen render(const Config& config,TermSize size,Clock::time_point now) const {
            VisualState saved_visual = visual;
            Screen content = compose_frame(lyrics.get(),time,status,config,size,saved_visual,now);
            Screen loading = loading_status.empty() ? compose_loading_frame(config,size,now) : compose_frame(nullptr,0.0,loading_status,config,size,saved_visual,now);
            return blend < 1.0 ? combine_transition_frames(loading,content,blend,effect) : content;
        }
    };
    Phase phase = Phase::Visible;
    std::uint64_t generation = 0;
    bool initialized = false;
    bool awaiting_track_change = false;
    bool awaiting_pending_track = false;
    bool end_consumed = false;
    Clock::time_point started{};
    Clock::time_point status_since{};
    std::string last_status;
    std::string loading_status;
    double restore_progress = 0.0;
    double reveal_time = 0.0;
    double reveal_position = 0.0;
    double reveal_rate = 0.0;
    int reveal_offset_ms = 0;
    double handoff_correction = 0.0;
    double handoff_position = 0.0;
    double handoff_rate = 0.0;
    double handoff_decay = 0.08;
    int handoff_offset_ms = 0;
    Clock::time_point handoff_started{};
    Clock::time_point handoff_sampled{};
    Config effect;
    Screen previous{1,1};
    Screen old_frame{1,1};
    Snapshot displayed;
    Snapshot outgoing;
    const Lyrics* displayed_source = nullptr;
    std::uint64_t displayed_generation = 0;
    bool animated(const Lyrics* lyrics,double t,const Config& config) const { return phase != Phase::Visible || handoff_correction != 0.0 || (config.waiting_animation && lyrics && (displayed.visual.bursting || waiting_gap_at(*lyrics,t,config.waiting_min_gap).has_value())); }
    Screen render(std::uint64_t next_generation,const Lyrics* lyrics,double t,const Playback& playback,const std::string& status,const Config& config,TermSize size,VisualState& visual,Clock::time_point now,double transport_position = -1.0) {
        const double position = transport_position >= 0.0 ? transport_position : t;
        const double rate = playback.state == "playing" && !playback.connection_lost ? playback.rate : 0.0;
        const int offset = transport_position >= 0.0 ? config.sync_offset_ms : 0;
        auto bounded_time = [&](double value) { return playback.duration > 0.0 ? std::clamp(value,0.0,playback.duration) : std::max(0.0,value); };
        auto live_time = [&] {
            if(handoff_correction == 0.0) return t;
            const double elapsed = std::max(0.0,std::chrono::duration<double>(now - handoff_sampled).count());
            if(rate <= 0.0 || rate != handoff_rate || offset != handoff_offset_ms || std::abs(position - (handoff_position + elapsed * handoff_rate)) * 1000.0 >= config.sync_seek_threshold_ms) { handoff_correction = 0.0; return t; }
            handoff_position = position; handoff_sampled = now;
            const double correction = handoff_correction * std::exp(-std::max(0.0,std::chrono::duration<double>(now - handoff_started).count()) / handoff_decay);
            if(std::abs(correction) < std::min(0.0001,rate * 0.0001)) handoff_correction = 0.0;
            return bounded_time(t + correction);
        };
        auto begin_handoff = [&](double preview) {
            handoff_correction = rate > 0.0 ? preview - t : 0.0;
            if(std::abs(handoff_correction) * 1000.0 >= config.sync_seek_threshold_ms) handoff_correction = 0.0;
            handoff_position = position; handoff_rate = rate; handoff_offset_ms = offset; handoff_started = now; handoff_sampled = now;
            handoff_decay = sync_decay_seconds(handoff_correction,rate,config);
            return live_time();
        };
        double frame_time = t;
        const bool changed = initialized && generation != next_generation;
        if(!initialized) { initialized = true; generation = next_generation; effect = config; phase = lyrics && playback.time_coherent ? Phase::Visible : Phase::Loading; started = now; }
        auto cover = [&] {
            if(phase == Phase::Restoring) { const double half = std::max(0.001,effect.song_transition_seconds * 0.5); const double progress = std::max(0.0,restore_progress - std::chrono::duration<double>(now - started).count() / half); started = now - std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(progress * half)); phase = Phase::Covering; }
            if(phase == Phase::Visible || phase == Phase::Revealing) { outgoing = displayed; old_frame = previous; effect = config; started = now; phase = Phase::Covering; }
            handoff_correction = 0.0;
            visual.active_lane_for_line.clear(); visual.lyrics_key.clear(); visual.waiting = false; visual.burst_line = -1; visual.bursting = false;
        };
        auto begin_reveal = [&] {
            phase = Phase::Revealing; started = now;
            const double half = selected_song_style(effect) == "none" ? 0.0 : effect.song_transition_seconds * 0.5;
            reveal_position = position; reveal_rate = rate; reveal_offset_ms = offset;
            reveal_time = position + half * reveal_rate + static_cast<double>(reveal_offset_ms) / 1000.0;
            reveal_time = playback.duration > 0.0 ? std::clamp(reveal_time,0.0,playback.duration) : std::max(0.0,reveal_time);
        };
        if(changed) { cover(); generation = next_generation; awaiting_track_change = false; awaiting_pending_track = false; end_consumed = false; loading_status.clear(); last_status.clear(); status_since = now; }
        if(playback.transition_pending && (phase == Phase::Visible || phase == Phase::Revealing)) { cover(); awaiting_pending_track = true; }
        const double lead = config.song_transition_seconds * 0.5 * playback.rate;
        const bool away_from_end = playback.duration <= 0.0 || position < playback.duration - std::max(2.0,lead * 2.0);
        if(phase == Phase::Visible && away_from_end && !playback.transition_pending) end_consumed = false;
        if(phase == Phase::Visible && lyrics && !changed && !end_consumed && !playback.transition_pending && playback.end_pending && playback.state == "playing" && selected_song_style(config) != "none" && position >= playback.duration - lead && std::chrono::duration<double>(now - playback.observed_at).count() < 1.0) { cover(); awaiting_track_change = true; end_consumed = true; }
        if(!changed && !playback.transition_pending && (awaiting_pending_track || (awaiting_track_change && (away_from_end || playback.state == "paused")))) {
            awaiting_track_change = false; awaiting_pending_track = false;
            if(phase == Phase::Covering) { restore_progress = std::clamp(std::chrono::duration<double>(now - started).count() / std::max(0.001,effect.song_transition_seconds * 0.5),0.0,1.0); phase = Phase::Restoring; started = now; }
            else if(phase == Phase::Loading && lyrics && playback.time_coherent) begin_reveal();
        }
        auto remember = [&](double blend) {
            if(lyrics && (displayed_source != lyrics || displayed_generation != generation || !displayed.lyrics)) displayed.lyrics = std::make_shared<Lyrics>(*lyrics);
            if(!lyrics) displayed.lyrics.reset();
            displayed_source = lyrics; displayed_generation = generation; displayed.time = frame_time; displayed.status = status; displayed.visual = visual; displayed.blend = blend; displayed.effect = effect; displayed.loading_status = loading_status;
        };
        if(phase == Phase::Visible && lyrics) { frame_time = live_time(); previous = compose_frame(lyrics,frame_time,status,config,size,visual,now); remember(1.0); return previous; }
        if(!lyrics && (phase == Phase::Visible || phase == Phase::Revealing)) cover();
        if(status != last_status) { last_status = status; status_since = now; }
        const bool problem = !status.empty() && status != "Loading lyrics…" && status != "Waiting for a song…";
        if(lyrics || status.empty() || status == "Loading lyrics…") loading_status.clear();
        if(!lyrics && !playback.transition_pending && !awaiting_track_change && ((problem && std::chrono::duration<double>(now - status_since).count() >= 0.35) || status == "Waiting for a song…")) loading_status = status;
        if(awaiting_track_change && playback.state == "stopped" && std::chrono::duration<double>(now - started).count() > 1.0) loading_status = "Playback stopped";
        Screen loading = loading_status.empty() ? compose_loading_frame(config,size,now) : compose_frame(nullptr,0.0,loading_status,config,size,visual,now);
        const double half = selected_song_style(effect) == "none" ? 0.0 : effect.song_transition_seconds * 0.5;
        if(phase == Phase::Covering || phase == Phase::Restoring) {
            const bool restoring = phase == Phase::Restoring;
            const double elapsed = std::chrono::duration<double>(now - started).count();
            const double progress = restoring ? std::max(0.0,restore_progress - elapsed / std::max(0.001,half)) : half > 0.0 ? std::clamp(elapsed / half,0.0,1.0) : 1.0;
            if(old_frame.cols() != size.cols || old_frame.rows() != size.rows || outgoing.animated(config)) old_frame = outgoing.render(config,size,now);
            if((!restoring && progress < 1.0) || (restoring && progress > 0.0)) { previous = combine_transition_frames(old_frame,loading,progress,effect); return previous; }
            if(restoring && lyrics) { phase = Phase::Visible; visual = outgoing.visual; frame_time = begin_handoff(outgoing.time); previous = compose_frame(lyrics,frame_time,status,config,size,visual,now); remember(1.0); return previous; }
            phase = Phase::Loading;
        }
        if(phase == Phase::Loading) {
            if(awaiting_track_change || playback.transition_pending || !lyrics || !playback.time_coherent) { previous = std::move(loading); return previous; }
            begin_reveal();
        }
        const double progress = half > 0.0 ? std::clamp(std::chrono::duration<double>(now - started).count() / half,0.0,1.0) : 1.0;
        if(phase == Phase::Revealing) {
            const double elapsed = std::max(0.0,std::chrono::duration<double>(now - started).count());
            const bool retarget = rate != reveal_rate || offset != reveal_offset_ms || std::abs(position - (reveal_position + elapsed * reveal_rate)) * 1000.0 >= config.sync_seek_threshold_ms;
            if(retarget) {
                reveal_position = position - elapsed * rate; reveal_rate = rate; reveal_offset_ms = offset;
                reveal_time = position + std::max(0.0,half - elapsed) * rate + static_cast<double>(offset) / 1000.0;
                reveal_time = bounded_time(reveal_time);
            }
            frame_time = progress < 1.0 ? reveal_time : begin_handoff(retarget ? t : bounded_time(reveal_time + std::max(0.0,elapsed - half) * reveal_rate));
        }
        Screen current = compose_frame(lyrics,frame_time,status,config,size,visual,now);
        if(progress < 1.0) current = combine_transition_frames(loading,current,progress,effect);
        else { phase = Phase::Visible; loading_status.clear(); }
        remember(progress); previous = std::move(current);
        return previous;
    }
};
void render_plain_change(const Lyrics* lyrics,double t,int& last_index,const std::string& status) {
    if(!lyrics || lyrics->lines.empty()) {
        if(last_index != -999) { std::cout << status << '\n' << std::flush; last_index = -999; }
        return;
    }
    int idx = active_line_index(*lyrics,t);
    if(idx >= 0 && idx != last_index) {
        std::cout << lyrics->lines[static_cast<size_t>(idx)].text << '\n' << std::flush;
        last_index = idx;
    }
}
void fft(std::vector<std::complex<float>>& a) {
    const size_t n = a.size();
    for(size_t i = 1,j = 0;i < n;++i) { size_t bit = n >> 1; for(;j & bit;bit >>= 1) j ^= bit; j ^= bit; if(i < j) std::swap(a[i],a[j]); }
    for(size_t len = 2;len <= n;len <<= 1) {
        const float angle = -6.2831853f / static_cast<float>(len);
        const std::complex<float> step(std::cos(angle),std::sin(angle));
        for(size_t i = 0;i < n;i += len) {
            std::complex<float> w(1.0f);
            for(size_t j = 0;j < len / 2;++j) { const auto u = a[i + j],v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= step; }
        }
    }
}
// Power in dB for `bands` log-spaced bands from 40 Hz to 16 kHz; samples.size() must be a power of two.
std::vector<float> spectrum_db(const std::vector<float>& samples,double rate,int bands) {
    const size_t n = samples.size();
    std::vector<std::complex<float>> x(n);
    for(size_t i = 0;i < n;++i) x[i] = samples[i] * static_cast<float>(0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i) / static_cast<double>(n - 1)));
    fft(x);
    std::vector<float> out(static_cast<size_t>(bands));
    for(int b = 0;b < bands;++b) {
        const double lo = 40.0 * std::pow(400.0,static_cast<double>(b) / bands),hi = 40.0 * std::pow(400.0,static_cast<double>(b + 1) / bands);
        const size_t first = std::min(n / 2 - 1,static_cast<size_t>(lo * static_cast<double>(n) / rate));
        const size_t last = std::clamp(static_cast<size_t>(std::ceil(hi * static_cast<double>(n) / rate)),first + 1,n / 2);
        double power = 0.0;
        for(size_t k = first;k < last;++k) power += std::norm(x[k]);
        out[static_cast<size_t>(b)] = static_cast<float>(10.0 * std::log10(power / static_cast<double>(last - first) + 1e-12));
    }
    return out;
}
#ifdef _WIN32
// Completion callback for ActivateAudioInterfaceAsync (per-process loopback needs the async activation path).
struct ActivationWaiter : Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,Microsoft::WRL::FtmBase,IActivateAudioInterfaceCompletionHandler> {
    HANDLE done = CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HRESULT result = E_FAIL;
    Microsoft::WRL::ComPtr<IAudioClient> client;
    ~ActivationWaiter() override { if(done) CloseHandle(done); }
    STDMETHOD(ActivateCompleted)(IActivateAudioInterfaceAsyncOperation* operation) override {
        HRESULT activated = E_FAIL;
        Microsoft::WRL::ComPtr<IUnknown> unknown;
        result = operation->GetActivateResult(&activated,&unknown);
        if(SUCCEEDED(result)) result = activated;
        if(SUCCEEDED(result)) result = unknown.As(&client);
        SetEvent(done);
        return S_OK;
    }
};
DWORD find_process(const wchar_t* name,DWORD parent = 0) {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W entry{}; entry.dwSize = sizeof(entry);
    DWORD pid = 0;
    for(BOOL more = Process32FirstW(snapshot,&entry);more && !pid;more = Process32NextW(snapshot,&entry)) if(_wcsicmp(entry.szExeFile,name) == 0 && (!parent || entry.th32ParentProcessID == parent)) pid = entry.th32ProcessID;
    CloseHandle(snapshot);
    return pid;
}
#endif
// Live spectrum of Cider's audio. levels() is empty while there is no live source (the bars then fall back to a pattern).
// Windows: per-process loopback of Cider.exe and its children (Windows 10 2004+), else the default output device.
// Linux: the default PulseAudio/PipeWire monitor through `parec`. shortcut: that hears all system audio; macOS has no source.
class AudioSpectrum {
public:
    static constexpr int kBands = 48;
    explicit AudioSpectrum(std::string source) : source_(std::move(source)),thread_([this] { run(); }) {}
    ~AudioSpectrum() { stop_ = true; if(thread_.joinable()) thread_.join(); }
    std::vector<float> levels() const { std::lock_guard<std::mutex> lock(mutex_); return levels_; }
private:
    static constexpr size_t kWindow = 2048;
    bool running() const { return !stop_ && g_running; }
    void push(float sample) { ring_[write_++ % kWindow] = sample; last_audio_ = Clock::now(); }
    void publish_none() { std::lock_guard<std::mutex> lock(mutex_); levels_.clear(); }
    void wait(int ms) { for(int i = 0;i < ms / 50 && running();++i) std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
    // Called often by the capture loop; analyses about 45 times a second.
    void tick() {
        const auto now = Clock::now();
        const double dt = std::chrono::duration<double>(now - last_frame_).count();
        if(dt < 1.0 / 45.0) return;
        last_frame_ = now;
        // Loopback delivers nothing while nothing plays, so stale samples count as silence.
        if(now - last_audio_ > std::chrono::milliseconds(120)) std::fill(ring_.begin(),ring_.end(),0.0f);
        std::vector<float> window(kWindow);
        for(size_t i = 0;i < kWindow;++i) window[i] = ring_[(write_ + i) % kWindow];
        auto db = spectrum_db(window,rate_,kBands);
        for(int b = 0;b < kBands;++b) db[static_cast<size_t>(b)] += 14.0f * static_cast<float>(b) / kBands; // highs carry less energy
        peak_db_ = std::max<double>({0.0,*std::max_element(db.begin(),db.end()),peak_db_ - dt * 4.0});
        for(int b = 0;b < kBands;++b) {
            const float target = static_cast<float>(std::clamp((db[static_cast<size_t>(b)] - (peak_db_ - 32.0)) / 32.0,0.0,1.0));
            float& s = smooth_[static_cast<size_t>(b)];
            s = target > s ? s + (target - s) * 0.6f : std::max(target,s - static_cast<float>(dt) * 2.2f);
        }
        std::lock_guard<std::mutex> lock(mutex_);
        levels_ = smooth_;
    }
    void run() {
#ifdef _WIN32
        using Microsoft::WRL::ComPtr;
        if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return;
        const HANDLE ready = CreateEventW(nullptr,FALSE,FALSE,nullptr);
        while(running() && ready) {
            ComPtr<IAudioClient> client; ComPtr<IAudioCaptureClient> capture;
            WAVEFORMATEX pcm{WAVE_FORMAT_PCM,2,48000,48000 * 4,4,16,0};
            WAVEFORMATEX* format = nullptr;
            bool ok = false;
            if(source_ == "cider") {
                const DWORD cider = find_process(L"Cider.exe");
                if(!cider) { wait(2000); continue; }
                // Cider plays through its WebView2 child, whose processes Windows does not count as part of Cider.exe's loopback tree.
                const DWORD webview = find_process(L"msedgewebview2.exe",cider);
                const DWORD pid = webview ? webview : cider;
                AUDIOCLIENT_ACTIVATION_PARAMS params{};
                params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
                params.ProcessLoopbackParams.TargetProcessId = pid;
                params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
                PROPVARIANT activation{}; activation.vt = VT_BLOB; activation.blob.cbSize = sizeof(params); activation.blob.pBlobData = reinterpret_cast<BYTE*>(&params);
                auto waiter = Microsoft::WRL::Make<ActivationWaiter>();
                ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
                ok = waiter && SUCCEEDED(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,__uuidof(IAudioClient),&activation,waiter.Get(),&operation))
                    && WaitForSingleObject(waiter->done,3000) == WAIT_OBJECT_0 && SUCCEEDED(waiter->result);
                if(ok) { client = waiter->client; format = &pcm; }
                else source_ = "system"; // older Windows without per-process loopback
            } else {
                ComPtr<IMMDeviceEnumerator> enumerator; ComPtr<IMMDevice> device;
                ok = SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&enumerator)))
                    && SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender,eConsole,&device))
                    && SUCCEEDED(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf())))
                    && SUCCEEDED(client->GetMixFormat(&format));
            }
            const bool is_float = ok && (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE && reinterpret_cast<WAVEFORMATEXTENSIBLE*>(format)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT));
            ok = ok && ((is_float && format->wBitsPerSample == 32) || (!is_float && format->wBitsPerSample == 16))
                && SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK,2000000,0,format,nullptr))
                && SUCCEEDED(client->SetEventHandle(ready))
                && SUCCEEDED(client->GetService(IID_PPV_ARGS(&capture)))
                && SUCCEEDED(client->Start());
            const UINT32 channels = ok ? format->nChannels : 1;
            rate_ = ok ? format->nSamplesPerSec : 48000.0;
            while(ok && running()) {
                WaitForSingleObject(ready,20);
                UINT32 packet = 0;
                while((ok = SUCCEEDED(capture->GetNextPacketSize(&packet))) && packet > 0) {
                    BYTE* data = nullptr; UINT32 frames = 0; DWORD flags = 0;
                    if(!(ok = SUCCEEDED(capture->GetBuffer(&data,&frames,&flags,nullptr,nullptr)))) break;
                    for(UINT32 f = 0;f < frames;++f) {
                        float sum = 0.0f;
                        if(!(flags & AUDCLNT_BUFFERFLAGS_SILENT)) for(UINT32 c = 0;c < channels;++c) sum += is_float ? reinterpret_cast<const float*>(data)[f * channels + c] : reinterpret_cast<const std::int16_t*>(data)[f * channels + c] / 32768.0f;
                        push(sum / static_cast<float>(channels));
                    }
                    capture->ReleaseBuffer(frames);
                }
                tick();
            }
            if(client) client->Stop();
            if(format && format != &pcm) CoTaskMemFree(format);
            publish_none();
            wait(2000); // Cider closed or the device changed: try again
        }
        if(ready) CloseHandle(ready);
        CoUninitialize();
#else
        while(running()) {
            int fds[2];
            if(pipe(fds) != 0) return;
            const pid_t child = fork();
            if(child == 0) {
                const int null_fd = open("/dev/null",O_WRONLY);
                dup2(fds[1],STDOUT_FILENO); if(null_fd >= 0) dup2(null_fd,STDERR_FILENO);
                close(fds[0]); close(fds[1]);
                execlp("parec","parec","--raw","--format=float32le","--rate=48000","--channels=1","--latency-msec=20","-d","@DEFAULT_MONITOR@",static_cast<char*>(nullptr));
                _exit(127);
            }
            close(fds[1]);
            if(child < 0) { close(fds[0]); return; }
            rate_ = 48000.0;
            bool heard = false;
            char raw[8192];
            size_t pending = 0;
            for(bool alive = true;alive && running();) {
                pollfd readable{fds[0],POLLIN,0};
                if(poll(&readable,1,20) > 0) {
                    const ssize_t count = read(fds[0],raw + pending,sizeof(raw) - pending);
                    if(count <= 0) alive = false;
                    else {
                        heard = true;
                        pending += static_cast<size_t>(count);
                        size_t used = 0;
                        for(;used + 4 <= pending;used += 4) { float sample; std::memcpy(&sample,raw + used,4); push(sample); }
                        std::memmove(raw,raw + used,pending - used); pending -= used;
                    }
                }
                tick();
            }
            kill(child,SIGTERM);
            waitpid(child,nullptr,0);
            close(fds[0]);
            publish_none();
            if(!heard) return; // no parec (or no PulseAudio/PipeWire): keep the fallback pattern
            wait(2000);
        }
#endif
    }
    std::string source_;
    std::vector<float> ring_ = std::vector<float>(kWindow,0.0f);
    std::vector<float> smooth_ = std::vector<float>(kBands,0.0f);
    size_t write_ = 0;
    double peak_db_ = 0.0; // floor: anything 32 dB below this is silence (Cider streams near-silent samples while paused)
    double rate_ = 48000.0;
    Clock::time_point last_audio_ = Clock::now(),last_frame_ = Clock::now();
    std::atomic<bool> stop_{false};
    mutable std::mutex mutex_;
    std::vector<float> levels_;
    std::thread thread_; // last, so everything above exists before run() starts
};
// png: the downloaded file when it is a PNG (for the kitty protocol, where the terminal decodes it).
// pixels: decoded RGB, Windows only (WIC), for sixel and half-block drawing.
struct ArtImage { int width = 0,height = 0; std::vector<Rgb> pixels; std::string png; };
std::shared_ptr<const ArtImage> load_art(const std::string& url) {
    if(url.rfind("https://",0) != 0 || url.size() > 2000 || std::any_of(url.begin(),url.end(),[](char c) { return static_cast<unsigned char>(c) < 33 || static_cast<unsigned char>(c) > 126 || c == '\'' || c == '"' || c == '\\'; })) return nullptr;
    constexpr size_t kMaxBytes = 8u * 1024 * 1024; // cover art is far below this
    std::string bytes;
#ifdef _WIN32
    using Microsoft::WRL::ComPtr;
    const std::wstring wide(url.begin(),url.end());
    wchar_t host[256] = {},path[2048] = {},extra[1024] = {};
    URL_COMPONENTS parts{}; parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host; parts.dwHostNameLength = 256; parts.lpszUrlPath = path; parts.dwUrlPathLength = 2048; parts.lpszExtraInfo = extra; parts.dwExtraInfoLength = 1024;
    if(!WinHttpCrackUrl(wide.c_str(),0,0,&parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return nullptr;
    struct Handle { HINTERNET h; ~Handle() { if(h) WinHttpCloseHandle(h); } };
    Handle session{WinHttpOpen(L"CiderTerminalLyrics",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
    if(!session.h) return nullptr;
    WinHttpSetTimeouts(session.h,5000,5000,8000,8000);
    Handle connection{WinHttpConnect(session.h,host,parts.nPort,0)};
    Handle request{connection.h ? WinHttpOpenRequest(connection.h,L"GET",(std::wstring(path) + extra).c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE) : nullptr};
    if(!request.h || !WinHttpSendRequest(request.h,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0) || !WinHttpReceiveResponse(request.h,nullptr)) return nullptr;
    DWORD status = 0,status_size = sizeof(status);
    if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&status_size,WINHTTP_NO_HEADER_INDEX) || status != 200) return nullptr;
    for(DWORD available = 0;WinHttpQueryDataAvailable(request.h,&available) && available > 0;) {
        if(bytes.size() + available > kMaxBytes) return nullptr;
        const size_t old = bytes.size(); bytes.resize(old + available);
        DWORD read = 0;
        if(!WinHttpReadData(request.h,bytes.data() + old,available,&read)) return nullptr;
        bytes.resize(old + read);
    }
#else
    // curl ships with every common Linux distribution and macOS; the URL was checked above to hold no quotes.
    FILE* pipe = popen(("curl -sfL --max-time 8 --max-filesize 8388608 -- '" + url + "' 2>/dev/null").c_str(),"r");
    if(!pipe) return nullptr;
    char buffer[65536];
    for(size_t count;(count = std::fread(buffer,1,sizeof(buffer),pipe)) > 0 && bytes.size() <= kMaxBytes;) bytes.append(buffer,count);
    if(pclose(pipe) != 0 || bytes.size() > kMaxBytes) return nullptr;
#endif
    if(bytes.empty()) return nullptr;
    auto image = std::make_shared<ArtImage>();
    if(bytes.compare(0,8,"\x89PNG\r\n\x1a\n") == 0) image->png = bytes;
#ifdef _WIN32
    if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) {
        struct ComScope { ~ComScope() { CoUninitialize(); } } com_scope;
        constexpr UINT kSize = 320;
        ComPtr<IWICImagingFactory> factory; ComPtr<IWICStream> stream; ComPtr<IWICBitmapDecoder> decoder; ComPtr<IWICBitmapFrameDecode> frame; ComPtr<IWICBitmapScaler> scaler; ComPtr<IWICFormatConverter> converter;
        std::vector<BYTE> bgra(kSize * kSize * 4);
        const bool decoded = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))
            && SUCCEEDED(factory->CreateStream(&stream))
            && SUCCEEDED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(bytes.data()),static_cast<DWORD>(bytes.size())))
            && SUCCEEDED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder))
            && SUCCEEDED(decoder->GetFrame(0,&frame))
            && SUCCEEDED(factory->CreateBitmapScaler(&scaler))
            && SUCCEEDED(scaler->Initialize(frame.Get(),kSize,kSize,WICBitmapInterpolationModeFant))
            && SUCCEEDED(factory->CreateFormatConverter(&converter))
            && SUCCEEDED(converter->Initialize(scaler.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0.0,WICBitmapPaletteTypeCustom))
            && SUCCEEDED(converter->CopyPixels(nullptr,kSize * 4,static_cast<UINT>(bgra.size()),bgra.data()));
        if(decoded) {
            image->width = image->height = static_cast<int>(kSize);
            for(size_t i = 0;i < bgra.size();i += 4) image->pixels.push_back({bgra[i + 2],bgra[i + 1],bgra[i]});
        }
    }
#endif
    return image->png.empty() && image->pixels.empty() ? nullptr : image;
}
Rgb art_sample(const ArtImage& art,int x0,int x1,int y0,int y1) {
    long r = 0,g = 0,b = 0,n = 0;
    for(int y = y0;y < std::max(y1,y0 + 1);++y) for(int x = x0;x < std::max(x1,x0 + 1);++x) { const Rgb& p = art.pixels[static_cast<size_t>(y * art.width + x)]; r += p[0]; g += p[1]; b += p[2]; ++n; }
    return Rgb{static_cast<int>(r / n),static_cast<int>(g / n),static_cast<int>(b / n)};
}
// Fallback when the terminal shows no images: two pixels per cell via the upper half block (fg = top, bg = bottom).
void draw_art(Screen& screen,int top,int left,int cols,int rows,const ArtImage& art) {
    for(int y = 0;y < rows;++y) for(int x = 0;x < cols;++x) {
        const int x0 = x * art.width / cols,x1 = (x + 1) * art.width / cols;
        const int ya = (2 * y) * art.height / (rows * 2),yb = (2 * y + 1) * art.height / (rows * 2),yc = (2 * y + 2) * art.height / (rows * 2);
        screen.put(top + y,left + x,"▀",with_bg(rgb_style(art_sample(art,x0,x1,ya,yb)),art_sample(art,x0,x1,yb,yc)));
    }
}
// Sixel image of width x height pixels with a popularity palette (top 255 of 4096 colour bins).
std::string sixel_encode(const ArtImage& art,int width,int height) {
    std::vector<Rgb> px(static_cast<size_t>(width) * static_cast<size_t>(height));
    for(int y = 0;y < height;++y) for(int x = 0;x < width;++x) px[static_cast<size_t>(y * width + x)] = art_sample(art,x * art.width / width,(x + 1) * art.width / width,y * art.height / height,(y + 1) * art.height / height);
    auto bin = [](const Rgb& c) { return static_cast<size_t>((c[0] >> 4) << 8 | (c[1] >> 4) << 4 | (c[2] >> 4)); };
    std::vector<long> count(4096),sum_r(4096),sum_g(4096),sum_b(4096);
    for(const auto& p : px) { const size_t b = bin(p); ++count[b]; sum_r[b] += p[0]; sum_g[b] += p[1]; sum_b[b] += p[2]; }
    auto mean = [&](size_t b) { return Rgb{static_cast<int>(sum_r[b] / count[b]),static_cast<int>(sum_g[b] / count[b]),static_cast<int>(sum_b[b] / count[b])}; };
    std::vector<size_t> order(4096);
    for(size_t i = 0;i < order.size();++i) order[i] = i;
    std::partial_sort(order.begin(),order.begin() + 255,order.end(),[&](size_t a,size_t b) { return count[a] > count[b]; });
    std::vector<Rgb> palette;
    for(size_t i = 0;i < 255 && count[order[i]] > 0;++i) palette.push_back(mean(order[i]));
    std::vector<int> nearest(4096,-1);
    std::vector<int> index(px.size());
    for(size_t i = 0;i < px.size();++i) {
        const size_t b = bin(px[i]);
        if(nearest[b] < 0) {
            const Rgb c = mean(b);
            long best = -1;
            for(size_t k = 0;k < palette.size();++k) { const long d = (c[0] - palette[k][0]) * (c[0] - palette[k][0]) + (c[1] - palette[k][1]) * (c[1] - palette[k][1]) + (c[2] - palette[k][2]) * (c[2] - palette[k][2]); if(best < 0 || d < best) { best = d; nearest[b] = static_cast<int>(k); } }
        }
        index[i] = nearest[b];
    }
    std::string out = "\x1bP0;1;0q\"1;1;" + std::to_string(width) + ';' + std::to_string(height);
    for(size_t k = 0;k < palette.size();++k) out += '#' + std::to_string(k) + ";2;" + std::to_string(palette[k][0] * 100 / 255) + ';' + std::to_string(palette[k][1] * 100 / 255) + ';' + std::to_string(palette[k][2] * 100 / 255);
    std::vector<char> used(palette.size());
    for(int y0 = 0;y0 < height;y0 += 6) {
        std::fill(used.begin(),used.end(),'\0');
        for(int y = y0;y < std::min(height,y0 + 6);++y) for(int x = 0;x < width;++x) used[static_cast<size_t>(index[static_cast<size_t>(y * width + x)])] = 1;
        bool first = true;
        for(size_t k = 0;k < palette.size();++k) {
            if(!used[k]) continue;
            if(!first) out += '$';
            first = false;
            out += '#' + std::to_string(k);
            char last = 0;
            int run = 0;
            auto flush = [&] { if(run > 3) out += '!' + std::to_string(run) + last; else out.append(static_cast<size_t>(run),last); };
            for(int x = 0;x < width;++x) {
                int bits = 0;
                for(int k6 = 0;k6 < 6 && y0 + k6 < height;++k6) if(index[static_cast<size_t>((y0 + k6) * width + x)] == static_cast<int>(k)) bits |= 1 << k6;
                const char ch = static_cast<char>(63 + bits);
                if(ch == last) ++run; else { if(run) flush(); last = ch; run = 1; }
            }
            flush();
        }
        out += '-';
    }
    return out + "\x1b\\";
}
std::string base64(const std::string& in) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    for(size_t i = 0;i < in.size();i += 3) {
        const unsigned v = static_cast<unsigned char>(in[i]) << 16 | (i + 1 < in.size() ? static_cast<unsigned char>(in[i + 1]) << 8 : 0u) | (i + 2 < in.size() ? static_cast<unsigned char>(in[i + 2]) : 0u);
        out += table[v >> 18 & 63]; out += table[v >> 12 & 63];
        out += i + 1 < in.size() ? table[v >> 6 & 63] : '='; out += i + 2 < in.size() ? table[v & 63] : '=';
    }
    return out;
}
constexpr const char* kKittyImageId = "7331";
// kitty graphics protocol (kitty, WezTerm, Ghostty): the terminal decodes the PNG and scales it to cols x rows cells.
std::string kitty_place(const std::string& png,int cols,int rows) {
    const std::string data = base64(png);
    std::string out;
    for(size_t i = 0;i < data.size();i += 4096) {
        const char* more = i + 4096 < data.size() ? "1" : "0";
        out += i == 0 ? std::string("\x1b_Ga=T,f=100,q=2,C=1,i=") + kKittyImageId + ",c=" + std::to_string(cols) + ",r=" + std::to_string(rows) + ",m=" + more : std::string("\x1b_Gm=") + more;
        out += ';' + data.substr(i,4096) + "\x1b\\";
    }
    return out;
}
std::string kitty_delete() { return std::string("\x1b_Ga=d,d=I,q=2,i=") + kKittyImageId + "\x1b\\"; }
std::string env_value(const char* name) {
#ifdef _WIN32
    char* value = nullptr; size_t length = 0;
    std::string out;
    if(_dupenv_s(&value,&length,name) == 0 && value) { out = value; std::free(value); }
    return out;
#else
    const char* value = std::getenv(name);
    return value ? value : "";
#endif
}
// album_art=auto picks the best the terminal can show: kitty protocol, then sixel (Windows Terminal), then half blocks.
std::string effective_art_mode(const Config& config) {
    if(config.album_art != "auto") return config.album_art;
    if(g_basic_ansi) return "blocks";
    const std::string term = env_value("TERM"),program = env_value("TERM_PROGRAM");
    if(!env_value("KITTY_WINDOW_ID").empty() || term == "xterm-kitty" || term == "xterm-ghostty" || program == "WezTerm" || program == "ghostty") return "kitty";
    if(!env_value("WT_SESSION").empty()) return "sixel";
    return "blocks";
}
bool art_usable(const ArtImage* art,const std::string& mode) { return art && (mode == "kitty" ? !art->png.empty() : mode != "off" && !art->pixels.empty()); }
struct Rect { int top = 1,left = 1,rows = 1,cols = 1; };
bool modern_look(const Config& c,TermSize s) { return c.look == "modern" && s.cols >= 50 && s.rows >= 12; }
int sidebar_width(const Config& c,TermSize s) { return c.show_sidebar && s.cols >= 84 ? std::clamp(s.cols / 4,24,36) : 0; }
int progress_row(const Config& c,TermSize s) { return c.show_key_hints ? s.rows - 3 : s.rows - 1; }
// Where the lyrics go: the whole terminal in the classic look, the framed pane in the modern one.
Rect content_rect(const Config& c,TermSize s) {
    if(!modern_look(c,s)) return {1,1,s.rows,s.cols};
    const int pane_left = sidebar_width(c,s) ? sidebar_width(c,s) + 3 : 2;
    return {4,pane_left + 1,std::max(1,progress_row(c,s) - 5),std::max(1,s.cols - pane_left - 2)};
}
std::string clock_text(double seconds) {
    const int s = std::max(0,static_cast<int>(seconds));
    char buffer[24];
    std::snprintf(buffer,sizeof(buffer),"%02d:%02d",s / 60,s % 60);
    return buffer;
}
void draw_visualizer(Screen& screen,int top,int bottom,int left,int width,double t,const std::vector<float>& spectrum,const Config& config) {
    static const char* levels[] = {" ","▁","▂","▃","▄","▅","▆","▇","█"};
    const int rows = bottom - top + 1,bars = std::max(1,(width + 1) / 2);
    const CellStyle style = rgb_style(mix_rgb(accent_rgb(config),{255,255,255},0.15));
    for(int i = 0;i < bars;++i) {
        double v = 0.0;
        if(!spectrum.empty()) { const size_t n = spectrum.size(); for(size_t b = static_cast<size_t>(i) * n / static_cast<size_t>(bars);b < std::max<size_t>(static_cast<size_t>(i) * n / static_cast<size_t>(bars) + 1,static_cast<size_t>(i + 1) * n / static_cast<size_t>(bars));++b) v = std::max<double>(v,spectrum[b]); }
        else v = 0.5 + 0.5 * std::sin(t * 2.3 + i * 0.9) * std::sin(t * 1.3 + i * 0.37 + std::sin(t * 0.7 + i)); // shortcut: no live audio here (non-Windows or no output device), decorative pattern instead
        const int height = static_cast<int>(std::lround(std::clamp(v,0.04,1.0) * rows * 8));
        for(int r = 0;r < rows;++r) { const int fill = std::clamp(height - r * 8,0,8); if(fill) screen.put(bottom - r,left + i * 2,levels[fill],style); }
    }
}
// art_rect receives where a terminal image (kitty/sixel) should go; it stays empty when there is none.
void draw_modern_chrome(Screen& screen,const Screen& content,const Rect& area,const Playback& playback,double position,const std::string& toast,const ArtImage* art,const std::string& art_mode,Rect& art_rect,const std::vector<float>& spectrum,const Config& config) {
    art_rect = Rect{0,0,0,0};
    const int W = screen.cols(),H = screen.rows();
    const Rgb accent = accent_rgb(config),base = base_rgb(config),focus{config.focus_r,config.focus_g,config.focus_b},muted{config.context_r,config.context_g,config.context_b};
    const CellStyle line = rgb_style(mix_rgb(accent,base,0.45)),accent_bold = rgb_style(accent,true),text = rgb_style(focus),dim = rgb_style(muted);
    const int sw = sidebar_width(config,{W,H}),prow = progress_row(config,{W,H}),divider = sw ? sw + 2 : 0;
    for(int y = 1;y <= area.rows;++y) for(int x = 1;x <= area.cols;++x) screen.at(area.top + y - 1,area.left + x - 1) = content.at(y,x);
    auto hline = [&](int row,const char* l,const char* r) { screen.put(row,1,l,line); for(int x = 2;x < W;++x) screen.put(row,x,"─",line); screen.put(row,W,r,line); };
    hline(1,"╭","╮"); hline(3,"├","┤"); hline(H,"╰","╯");
    if(config.show_key_hints) hline(H - 2,"├","┤");
    for(int y = 2;y < H;++y) if(y != 3 && !(config.show_key_hints && y == H - 2)) { screen.put(y,1,"│",line); screen.put(y,W,"│",line); }
    if(divider) { screen.put(3,divider,"┬",line); for(int y = 4;y <= prow;++y) screen.put(y,divider,"│",line); screen.put(config.show_key_hints ? H - 2 : H,divider,"┴",line); }
    const std::string state = playback.connection_lost ? "⟳ Reconnecting" : playback.state == "playing" ? "▶ Playing" : playback.state == "paused" ? "⏸ Paused" : "■ Stopped";
    const int state_w = text_cell_width(state),toast_w = std::min(text_cell_width(toast),W / 3);
    int col = draw_text(screen,2,3,"♫ ",accent_bold,2);
    const std::string heading = sw || playback.name.empty() ? "Cider Lyrics" : terminal_text(playback.name + (playback.artist.empty() ? "" : " — " + playback.artist));
    draw_text(screen,2,col,heading,text,toast.empty() ? W - state_w - col - 4 : (W - toast_w) / 2 - col - 1);
    if(!toast.empty()) draw_text(screen,2,(W - toast_w) / 2 + 1,toast,dim,toast_w);
    draw_text(screen,2,W - 1 - state_w,state,accent_bold,state_w);
    if(sw) {
        int row = 5;
        const int limit = prow - (config.show_visualizer ? 4 : 0);
        const int art_rows = art_usable(art,art_mode) ? std::min((sw - 1) / 2,limit - row - 8) : 0;
        if(art_rows >= 4) {
            const Rect cells{row,3 + (sw - 1 - art_rows * 2) / 2,art_rows,art_rows * 2};
            if(art_mode == "blocks") draw_art(screen,cells.top,cells.left,cells.cols,cells.rows,*art);
            else art_rect = cells; // left blank here; the image is written over these cells after the frame
            row += art_rows + 1;
        }
        for(const auto& [label,value] : std::array<std::pair<const char*,std::string>,3>{{{"Title",playback.name},{"Artist",playback.artist},{"Album",playback.album}}}) {
            if(row + 1 > limit) break;
            draw_text(screen,row++,3,label,rgb_style(accent),sw - 1);
            draw_text(screen,row++,3,value.empty() ? "—" : terminal_text(value),text,sw - 1);
            ++row;
        }
        if(config.show_visualizer && prow - 2 >= row) draw_visualizer(screen,prow - 2,prow,3,sw - 1,position,spectrum,config);
    }
    const int pane_left = divider ? divider + 1 : 2;
    const std::string elapsed = clock_text(position),total = clock_text(playback.duration);
    const int bar_start = draw_text(screen,prow,pane_left + 1,elapsed,text,10) + 2;
    const int total_col = W - 1 - text_cell_width(total);
    const int bar_w = total_col - 2 - bar_start;
    const int filled = playback.duration > 0.0 ? static_cast<int>(std::lround(std::clamp(position / playback.duration,0.0,1.0) * bar_w)) : 0;
    for(int x = 0;x < bar_w;++x) screen.put(prow,bar_start + x,x < filled ? "━" : "─",x < filled ? rgb_style(accent) : rgb_style(mix_rgb(muted,base,0.55)));
    draw_text(screen,prow,total_col,total,text,10);
    if(config.show_key_hints) {
        static const std::pair<const char*,const char*> hints[] = {{"Space","Play/Pause"},{"←→","Seek"},{"n p","Track"},{"↑↓","Scroll"},{"v","View"},{"f","Look"},{"t","Theme"},{"o","Settings"},{"?","Help"},{"q","Quit"}};
        const CellStyle keycap = with_bg(rgb_style(mix_rgb(accent,{255,255,255},0.45),true),mix_rgb(accent,base,0.78));
        int c = 3;
        for(const auto& [key,label] : hints) {
            const int need = text_cell_width(key) + text_cell_width(label) + 5;
            if(c + need > W) break;
            c = draw_text(screen,H - 1,c,std::string(" ") + key + " ",keycap,need);
            c = draw_text(screen,H - 1,c + 1,label,dim,need) + 2;
        }
    }
}
Rgb panel_rgb(const Config& c) { return mix_rgb(base_rgb(c),accent_rgb(c),0.08); }
// Centered inside `bounds` (the lyrics pane in the modern look, so overlays never cover the sidebar art).
Rect draw_panel(Screen& screen,const Rect& bounds,int rows,int cols,const std::string& title,const Config& config) {
    rows = std::clamp(rows,3,bounds.rows); cols = std::clamp(cols,6,bounds.cols);
    const int top = bounds.top + (bounds.rows - rows) / 2,left = bounds.left + (bounds.cols - cols) / 2;
    const Rgb panel = panel_rgb(config);
    const CellStyle border = with_bg(rgb_style(accent_rgb(config)),panel),fill = with_bg(CellStyle{},panel);
    for(int y = top;y < top + rows;++y) for(int x = left;x < left + cols;++x) {
        const bool edge_y = y == top || y == top + rows - 1,edge_x = x == left || x == left + cols - 1;
        const char* glyph = edge_y && edge_x ? (y == top ? (x == left ? "╭" : "╮") : (x == left ? "╰" : "╯")) : edge_y ? "─" : edge_x ? "│" : " ";
        screen.put(y,x,glyph,edge_y || edge_x ? border : fill);
    }
    draw_text(screen,top,left + 2," " + title + " ",with_bg(rgb_style(accent_rgb(config),true),panel),cols - 4);
    return {top + 1,left + 2,rows - 2,cols - 4};
}
struct SettingsMenu {
    bool open = false;
    int selected = 0;
    Config before;
    std::vector<const ConfigField*> fields;
};
std::vector<const ConfigField*> editable_fields() {
    static const std::set<std::string> hidden{"apptoken","auto_authorize","api_host","api_port","connect_timeout_ms","terminal_mode","context_spread","text_scale","primary_r","primary_g","primary_b","secondary_r","secondary_g","secondary_b"};
    std::vector<const ConfigField*> out;
    for(const auto& field : config_schema()) if(!hidden.count(field.key)) out.push_back(&field);
    return out;
}
double nice_step(double raw) {
    const double p = std::pow(10.0,std::floor(std::log10(std::max(raw,1e-9))));
    return raw >= 5 * p ? 5 * p : raw >= 2 * p ? 2 * p : p;
}
void adjust_field(Config& c,const ConfigField& field,int direction) {
    std::visit([&](auto member) {
        using T = std::decay_t<decltype(c.*member)>;
        if constexpr(std::is_same_v<T,bool>) c.*member = !(c.*member);
        else if constexpr(std::is_same_v<T,std::string>) {
            std::vector<std::string> options;
            std::stringstream in(field.choices);
            for(std::string option;std::getline(in,option,'|');) options.push_back(option);
            if(options.empty()) return;
            const int n = static_cast<int>(options.size());
            const auto found = std::find(options.begin(),options.end(),c.*member);
            const int i = found == options.end() ? 0 : static_cast<int>(found - options.begin());
            c.*member = options[static_cast<size_t>(((i + direction) % n + n) % n)];
        } else {
            const double range = field.maximum - field.minimum;
            const double step = std::is_same_v<T,int> ? std::max(1.0,nice_step(range / 60.0)) : nice_step(range / 40.0);
            double v = static_cast<double>(c.*member);
            if(field.allow_zero && v == 0.0) v = direction > 0 ? field.minimum : 0.0;
            else { v += direction * step; v = field.allow_zero && v < field.minimum ? 0.0 : std::clamp(v,field.minimum,field.maximum); }
            if constexpr(std::is_same_v<T,int>) c.*member = static_cast<int>(std::lround(v)); else c.*member = v;
        }
    },field.member);
}
void self_check_settings() {
    assert(nice_step(0.049) == 0.02 && nice_step(80.0) == 50.0 && nice_step(1.0) == 1.0);
    Config c;
    const auto find = [](const char* key) { return *std::find_if(config_schema().begin(),config_schema().end(),[&](const ConfigField& f){return std::string(f.key) == key;}); };
    adjust_field(c,find("look"),1); assert(c.look == "classic");
    adjust_field(c,find("look"),1); assert(c.look == "modern");
    adjust_field(c,find("view"),-1); assert(c.view == "compact");
    adjust_field(c,find("big_font_width_scale"),-1); assert(c.big_font_width_scale == 0.0);
    adjust_field(c,find("big_font_width_scale"),1); assert(c.big_font_width_scale == 0.1);
    adjust_field(c,find("big_font_width_scale"),-1); assert(c.big_font_width_scale == 0.0);
    c.fps = 144; adjust_field(c,find("fps"),1); assert(c.fps == 144);
    adjust_field(c,find("bold_text"),1); assert(!c.bold_text);
    (void)c;
    std::vector<float> tone(2048);
    for(size_t i = 0;i < tone.size();++i) tone[i] = static_cast<float>(std::sin(6.283185307179586 * 1000.0 * static_cast<double>(i) / 48000.0));
    const auto db = spectrum_db(tone,48000.0,48);
    const auto loudest = std::max_element(db.begin(),db.end()) - db.begin();
    assert(loudest == static_cast<long>(48.0 * std::log(1000.0 / 40.0) / std::log(400.0)));
    (void)loudest;
}
void draw_settings(Screen& screen,const Rect& bounds,const SettingsMenu& menu,const Config& config) {
    if(menu.fields.empty()) return;
    const Rect inner = draw_panel(screen,bounds,bounds.rows - 2,std::min(bounds.cols - 4,78),"Settings",config);
    const Rgb panel = panel_rgb(config),white{255,255,255},bar = mix_rgb(accent_rgb(config),base_rgb(config),0.30);
    const CellStyle key = with_bg(rgb_style({config.context_r,config.context_g,config.context_b}),panel),value = with_bg(rgb_style({config.focus_r,config.focus_g,config.focus_b}),panel),picked = with_bg(rgb_style(white,true),bar);
    const int list_rows = std::max(1,inner.rows - 3),count = static_cast<int>(menu.fields.size());
    const int first = std::clamp(menu.selected - list_rows / 2,0,std::max(0,count - list_rows));
    for(int i = 0;i < list_rows && first + i < count;++i) {
        const ConfigField& field = *menu.fields[static_cast<size_t>(first + i)];
        const bool selected = first + i == menu.selected;
        const int row = inner.top + i;
        if(selected) for(int x = inner.left - 1;x <= inner.left + inner.cols;++x) screen.put(row,x," ",picked);
        draw_text(screen,row,inner.left,field.key,selected ? picked : key,inner.cols / 2);
        const std::string shown = "‹ " + config_value_text(config,field) + " ›";
        const int width = std::min(text_cell_width(shown),inner.cols / 2);
        draw_text(screen,row,inner.left + inner.cols - width,shown,selected ? picked : value,width);
    }
    const ConfigField& field = *menu.fields[static_cast<size_t>(menu.selected)];
    std::ostringstream help;
    if(*field.description) help << field.description;
    else if(*field.choices) help << "Options: " << field.choices;
    else if(!std::holds_alternative<bool Config::*>(field.member)) help << "Range " << field.minimum << " to " << field.maximum;
    help << "   (" << menu.selected + 1 << '/' << count << ')';
    draw_text(screen,inner.top + inner.rows - 2,inner.left,help.str(),key,inner.cols);
    draw_text(screen,inner.top + inner.rows - 1,inner.left,"↑↓ PgUp PgDn select   ←→ Enter change   d default   Esc save & close",with_bg(rgb_style(accent_rgb(config)),panel),inner.cols);
}
void draw_help(Screen& screen,const Rect& bounds,const Config& config) {
    static const std::pair<const char*,const char*> keys[] = {
        {"Space","Play / pause"},{"← →","Seek back / forward"},{"n  p","Next / previous track"},{"s  r","Toggle shuffle / repeat"},
        {"↑ ↓","Scroll the lyric list"},{"[  ]","Show lyrics 50 ms later / earlier"},{"v","Next view: list, focus, compact"},
        {"f","Modern / classic look"},{"t","Next color theme"},{"o","Settings"},{"q","Quit"}};
    const Rect inner = draw_panel(screen,bounds,static_cast<int>(std::size(keys)) + 4,54,"Keys",config);
    const Rgb panel = panel_rgb(config);
    for(size_t i = 0;i < std::size(keys) && static_cast<int>(i) + 1 < inner.rows;++i) {
        const int row = inner.top + 1 + static_cast<int>(i);
        draw_text(screen,row,inner.left + 1,keys[i].first,with_bg(rgb_style(accent_rgb(config),true),panel),8);
        draw_text(screen,row,inner.left + 10,keys[i].second,with_bg(rgb_style({config.focus_r,config.focus_g,config.focus_b}),panel),inner.cols - 11);
    }
}
struct ThemePreset { const char* name; Rgb focus,context,accent,transition; };
const std::array<ThemePreset,7> kThemes{{
    {"Violet",{245,240,255},{150,140,180},{140,92,255},{200,150,255}},
    {"Classic",{255,255,255},{145,145,145},{170,170,190},{255,185,110}},
    {"Ocean",{225,245,255},{110,150,175},{40,170,235},{120,220,255}},
    {"Sunset",{255,238,222},{180,138,120},{255,112,80},{255,190,110}},
    {"Forest",{228,255,232},{120,160,128},{70,200,120},{180,240,140}},
    {"Rose",{255,232,240},{175,130,150},{240,90,150},{255,160,200}},
    {"Mono",{235,235,235},{120,120,120},{200,200,200},{255,255,255}}}};
const char* apply_next_theme(Config& c) {
    int current = -1;
    for(size_t i = 0;i < kThemes.size();++i) if(kThemes[i].accent == accent_rgb(c) && kThemes[i].focus == Rgb{c.focus_r,c.focus_g,c.focus_b}) current = static_cast<int>(i);
    const ThemePreset& t = kThemes[static_cast<size_t>(current + 1) % kThemes.size()];
    auto set = [](int& r,int& g,int& b,const Rgb& v) { r = v[0]; g = v[1]; b = v[2]; };
    set(c.focus_r,c.focus_g,c.focus_b,t.focus);
    set(c.context_r,c.context_g,c.context_b,t.context);
    set(c.accent_r,c.accent_g,c.accent_b,t.accent);
    set(c.transition_r,c.transition_g,c.transition_b,t.transition);
    set(c.concurrent_r,c.concurrent_g,c.concurrent_b,mix_rgb(t.focus,t.accent,0.2));
    set(c.background_vocal_r,c.background_vocal_g,c.background_vocal_b,mix_rgb(t.context,t.accent,0.25));
    set(c.waiting_r,c.waiting_g,c.waiting_b,mix_rgb(t.accent,t.focus,0.4));
    set(c.status_r,c.status_g,c.status_b,t.context);
    return t.name;
}
enum Key : int { KeyNone = 0,KeyUp = 1000,KeyDown,KeyLeft,KeyRight,KeyPageUp,KeyPageDown,KeyHome,KeyEnd,KeyEnter,KeyEscape };
// Non-blocking keyboard reader; restores the console/tty mode on exit.
class KeyReader {
public:
    KeyReader() {
#ifdef _WIN32
        in_ = GetStdHandle(STD_INPUT_HANDLE);
        ok_ = in_ != INVALID_HANDLE_VALUE && GetConsoleMode(in_,&old_);
        // Plain key events: no line buffering, echo, mouse or VT input; Ctrl+C still raises SIGINT.
        if(ok_) SetConsoleMode(in_,(old_ & ENABLE_QUICK_EDIT_MODE) | ENABLE_EXTENDED_FLAGS | ENABLE_PROCESSED_INPUT);
#else
        ok_ = isatty(STDIN_FILENO) && tcgetattr(STDIN_FILENO,&old_) == 0;
        if(ok_) { termios raw = old_; raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO); raw.c_cc[VMIN] = 0; raw.c_cc[VTIME] = 0; tcsetattr(STDIN_FILENO,TCSANOW,&raw); }
#endif
    }
    ~KeyReader() {
#ifdef _WIN32
        if(ok_) SetConsoleMode(in_,old_);
#else
        if(ok_) tcsetattr(STDIN_FILENO,TCSANOW,&old_);
#endif
    }
    std::vector<int> poll() {
        std::vector<int> keys;
        if(!ok_) return keys;
#ifdef _WIN32
        DWORD pending = 0;
        while(GetNumberOfConsoleInputEvents(in_,&pending) && pending > 0) {
            INPUT_RECORD record{}; DWORD read = 0;
            if(!ReadConsoleInputW(in_,&record,1,&read) || read == 0) break;
            if(record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) continue;
            const auto& k = record.Event.KeyEvent;
            int key = KeyNone;
            switch(k.wVirtualKeyCode) {
                case VK_UP: key = KeyUp; break; case VK_DOWN: key = KeyDown; break; case VK_LEFT: key = KeyLeft; break; case VK_RIGHT: key = KeyRight; break;
                case VK_PRIOR: key = KeyPageUp; break; case VK_NEXT: key = KeyPageDown; break; case VK_HOME: key = KeyHome; break; case VK_END: key = KeyEnd; break;
                case VK_RETURN: key = KeyEnter; break; case VK_ESCAPE: key = KeyEscape; break;
                default: if(k.uChar.UnicodeChar >= 32 && k.uChar.UnicodeChar < 127) key = k.uChar.UnicodeChar;
            }
            for(WORD i = 0;key != KeyNone && i < std::max<WORD>(1,k.wRepeatCount);++i) keys.push_back(key);
        }
#else
        char buffer[64];
        const ssize_t count = read(STDIN_FILENO,buffer,sizeof(buffer));
        for(ssize_t i = 0;i < count;++i) {
            const char c = buffer[i];
            if(c == '\x1b' && i + 2 < count && (buffer[i + 1] == '[' || buffer[i + 1] == 'O')) {
                const char f = buffer[i + 2];
                i += 2;
                if(f >= '0' && f <= '9' && i + 1 < count && buffer[i + 1] == '~') { ++i; keys.push_back(f == '5' ? KeyPageUp : f == '6' ? KeyPageDown : f == '1' || f == '7' ? KeyHome : f == '4' || f == '8' ? KeyEnd : KeyNone); }
                else keys.push_back(f == 'A' ? KeyUp : f == 'B' ? KeyDown : f == 'C' ? KeyRight : f == 'D' ? KeyLeft : f == 'H' ? KeyHome : f == 'F' ? KeyEnd : KeyNone);
            } else if(c == '\x1b') keys.push_back(KeyEscape);
            else if(c == '\r' || c == '\n') keys.push_back(KeyEnter);
            else if(c >= 32 && c < 127) keys.push_back(c);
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
int run_frontend(int argc,char** argv) {
    std::ios::sync_with_stdio(false);
#ifndef NDEBUG
    self_check_settings();
#endif
    const std::string option = argc > 1 ? argv[1] : "";
    if(argc > 2 || (argc > 1 && option != "--help" && option != "-h" && option != "--config" && option != "--init-config" && option != "--probe" && option != "--terminal-size")) { std::cerr << "Unknown arguments. Use --help.\n"; return 2; }
    if(argc > 1 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        std::cout << "Cider Terminal Lyrics\n\n" "Run Cider first, then launch this program. Settings and apptoken\n" "are read from the per-user config file. If apptoken is blank and\n" "auto_authorize=true, Cider will show an authorization request.\n\n" "  --config       Print the config file path\n" "  --init-config  Create a default config if it does not exist\n" "  --probe        Test the configured Cider API connection\n" "  --terminal-size Print the currently detected terminal viewport\n\n" "While running: Space play/pause, arrows seek and scroll, n/p track,\n" "v view, f look, t theme, o settings, ? all keys, q quit.\n";
        return 0;
    }
    if(option == "--terminal-size") { const TermSize size = terminal_size(); std::cout << size.cols << 'x' << size.rows << '\n'; return 0; }
    const auto config_path = config_file_path();
    if(!config_path.is_absolute()) throw std::runtime_error("Config directory must be absolute");
    if(argc > 1 && std::string(argv[1]) == "--config") {
        std::cout << config_path.string() << '\n';
        return 0;
    }
    if(argc > 1 && std::string(argv[1]) == "--init-config") {
        (void)load_config(config_path,true);
        if(!g_config_diagnostics.empty() || !std::filesystem::is_regular_file(config_path)) { std::cerr << "Config initialization failed.\n"; return 1; }
        std::cout << "Config: " << config_path.string() << '\n';
        return 0;
    }
    Config config = load_config(config_path,true);
    if(!g_config_diagnostics.empty()) return 2;
    set_api_endpoint(config);
    std::signal(SIGINT,on_signal);
    std::signal(SIGTERM,on_signal);
#ifndef _WIN32
    std::signal(SIGPIPE,SIG_IGN);
#endif
    SocketRuntime sockets;
    if(!sockets.ok()) {
        std::cerr << "Could not initialize networking.\n";
        return 1;
    }
    auto info = http_request("GET","/api/v2/client/info",config.apptoken);
    if(!info) {
        std::cerr << "Cider API connection failed.\n" << "Endpoint: " << endpoint_label() << "\n" << "Reason: " << (g_http_error.empty() ? "unknown network error" : g_http_error) << "\n" << "Config: " << config_path.string() << "\n" << "Tip: keep api_host=localhost unless you intentionally changed Cider's host.\n";
        return 1;
    }
    if(argc > 1 && std::string(argv[1]) == "--probe") {
        std::cout << "Cider responded at " << endpoint_label() << "\n" << "HTTP status: " << info->status << "\n";
        if(info->status != 200) { std::cout << "Reachability check failed: " << api_error_message(*info) << '\n'; return 1; }
        auto playback_access = http_request("GET","/api/v2/playback/state",config.apptoken);
        auto lyric_access = http_request("GET","/api/v2/lyrics/current?words=false",config.apptoken,{},60000);
        const bool playback_ok = playback_access && playback_access->status == 200;
        const bool lyrics_ok = lyric_access && (lyric_access->status == 200 || lyric_access->status == 404 || lyric_access->status == 504);
        std::cout << "Playback access: " << (playback_ok ? "accepted" : "failed") << "\nLyrics access: " << (lyrics_ok ? "accepted" : "failed") << '\n';
        return playback_ok && lyrics_ok ? 0 : 1;
    }
    auto token = ensure_token(config,config_path);
    if(!token) return 1;
    config.apptoken = *token;
    ConfigStore config_store(config);
    Terminal terminal(config);
    SharedRuntime shared;
    struct Workers { SharedRuntime& shared; std::thread playback,lyrics; ~Workers(){g_running = false; shared.cv.notify_all(); if(playback.joinable()) playback.join(); if(lyrics.joinable()) lyrics.join();} } workers{shared,{}, {}};
    workers.playback = std::thread(playback_worker,std::ref(shared),std::ref(config_store));
    workers.lyrics = std::thread(lyrics_worker,std::ref(shared),std::ref(config_store));
    DiffPresenter presenter(config);
    VisualState visual_state;
    SongWindowTransition song_window;
    TermSize size = terminal_size();
    auto next_frame = Clock::now();
    int plain_last_index = -1000;
    auto next_config_check = Clock::now();
    auto next_resize_check = Clock::now();
    bool render_dirty = true;
    double rendered_time = -1.0;
    std::uint64_t rendered_generation = 0;
    const Lyrics* rendered_lyrics = nullptr;
    std::string rendered_status,rendered_state,rendered_error;
    std::array<bool,5> rendered_flags{};
    std::array<double,2> rendered_transport{};
    std::error_code config_ec;
    auto last_config_write = std::filesystem::last_write_time(config_path,config_ec);
    auto last_config_size = std::filesystem::file_size(config_path,config_ec);
    auto pending_config_size = last_config_size;
    auto pending_config_write = last_config_write;
    auto config_changed_at = Clock::now();
    KeyReader keys;
    SettingsMenu menu;
    bool help_open = false;
    std::string toast;
    Clock::time_point toast_until{};
    double seek_target = 0.0;
    Clock::time_point seek_hold_until{};
    std::vector<std::future<std::string>> actions;
    std::unique_ptr<AudioSpectrum> spectrum;
    std::string spectrum_source,image_key,image_payload_key,image_payload;
    bool kitty_placed = false;
    std::vector<float> spectrum_levels;
    std::string art_url;
    std::shared_ptr<const ArtImage> art;
    std::vector<std::pair<std::string,std::future<std::shared_ptr<const ArtImage>>>> art_jobs; // finished jobs for older tracks are dropped
    auto show_toast = [&](const std::string& text) { toast = text; toast_until = Clock::now() + std::chrono::milliseconds(1800); };
    auto apply_live = [&](const Config& next) { config = next; config_store.update(config); presenter.configure(config); terminal.apply_config(config); render_dirty = true; };
    auto changed_keys = [](const Config& a,const Config& b) { std::vector<std::string> out; for(const auto& field : config_schema()) if(config_value_text(a,field) != config_value_text(b,field)) out.push_back(field.key); return out; };
    auto persist = [&](const Config& before,const std::string& done) {
        const auto changed = changed_keys(before,config);
        if(changed.empty()) return;
        if(!save_config(config,config_path,changed)) { show_toast("Could not save the config file"); return; }
        std::error_code ec;
        last_config_write = pending_config_write = std::filesystem::last_write_time(config_path,ec);
        last_config_size = pending_config_size = ec ? 0 : std::filesystem::file_size(config_path,ec);
        if(!done.empty()) show_toast(done);
    };
    auto send = [&](const std::string& path,const std::string& body,const std::string& label) {
        const ApiEndpoint endpoint{config.api_host,config.api_port,config.connect_timeout_ms};
        actions.push_back(std::async(std::launch::async,[&shared,path,body,endpoint,token = config.apptoken] {
            g_request_endpoint = endpoint;
            auto response = http_request("POST",path,token,body.empty() ? "{}" : body); // Cider rejects empty JSON bodies
            { std::lock_guard<std::mutex> lock(shared.mutex); shared.poll_now = true; }
            shared.cv.notify_all();
            if(!response) return std::string("Cider did not respond");
            return response->status >= 200 && response->status < 300 ? std::string() : "Cider: " + api_error_message(*response);
        }));
        show_toast(label);
    };
    while(g_running) {
        auto now = Clock::now();
        if(now >= next_config_check) {
            next_config_check = now + std::chrono::milliseconds(config.config_reload_ms);
            std::error_code ec;
            const auto write_time = std::filesystem::last_write_time(config_path,ec);
            const auto file_size = ec ? 0 : std::filesystem::file_size(config_path,ec);
            if(!ec && (write_time != pending_config_write || file_size != pending_config_size)) { pending_config_write = write_time; pending_config_size = file_size; config_changed_at = now; }
            if(!ec && (write_time != last_config_write || file_size != last_config_size) && now - config_changed_at >= std::chrono::milliseconds(500) && file_size > 0) {
                std::ifstream snapshot(config_path,std::ios::binary); snapshot.seekg(-1,std::ios::end); char last = 0; snapshot.get(last);
                if(last != '\n') { last_config_write = write_time; last_config_size = file_size; std::cerr << "Config reload rejected: incomplete final line. Save with a trailing newline.\n"; continue; }
                Config reloaded = load_config(config_path,false,&config);
                if(!g_config_diagnostics.empty()) { last_config_write = write_time; last_config_size = file_size; continue; }
                const auto verified_write = std::filesystem::last_write_time(config_path,ec);
                const auto verified_size = ec ? 0 : std::filesystem::file_size(config_path,ec);
                if(ec || verified_write != write_time || verified_size != file_size) continue;
                if(reloaded.terminal_mode != config.terminal_mode) { std::cerr << "terminal_mode takes effect after restart.\n"; reloaded.terminal_mode = config.terminal_mode; }
                render_dirty = true;
                const bool endpoint_changed = reloaded.api_host != config.api_host || reloaded.api_port != config.api_port || reloaded.apptoken != config.apptoken;
                config = reloaded;
                config_store.update(config);
                set_api_endpoint(config);
                if(endpoint_changed) { std::lock_guard<std::mutex> lock(shared.mutex); shared.playback = Playback{}; shared.have_playback = false; shared.lyrics.reset(); shared.lyrics_cache.clear(); shared.recent_track_ids.clear(); shared.track_key.clear(); shared.pending_track_key.clear(); shared.pending_track_samples = 0; shared.pending_restart.reset(); shared.previous_lyrics_signature.clear(); shared.candidate_lyrics_signature.clear(); shared.candidate_lyrics_samples = 0; shared.last_raw_position = -1.0; shared.clock_correction = 0.0; shared.status = "Loading lyrics…"; ++shared.track_generation; ++shared.request_epoch; shared.cv.notify_all(); }
                presenter.configure(config);
                presenter.invalidate();
                terminal.apply_config(config);
                last_config_write = write_time;
                last_config_size = file_size;
            }
        }
        if(now >= next_resize_check) { const TermSize live_size = terminal_size(); if(live_size != size) { size = live_size; render_dirty = true; } next_resize_check = now + std::chrono::milliseconds(config.resize_poll_ms); }
        Playback playback;
        Clock::time_point sample_time = now;
        double clock_correction = 0.0;
        std::shared_ptr<const Lyrics> lyrics;
        std::string status;
        std::uint64_t generation = 0;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            playback = shared.playback;
            sample_time = shared.playback_sample_time;
            clock_correction = shared.clock_correction;
            lyrics = shared.lyrics;
            status = shared.status;
            generation = shared.track_generation;
        }
        now = Clock::now();
        const double position = playback_position(playback,sample_time,now,clock_correction,config);
        double t = position;
        t += static_cast<double>(config.sync_offset_ms) / 1000.0;
        if(playback.duration > 0.0) t = std::clamp(t,0.0,playback.duration);
        else t = std::max(0.0,t);
        for(auto it = actions.begin();it != actions.end();) {
            if(it->wait_for(std::chrono::seconds(0)) != std::future_status::ready) { ++it; continue; }
            const std::string error = it->get();
            if(!error.empty()) show_toast(error);
            it = actions.erase(it);
            render_dirty = true;
        }
        for(const int key : keys.poll()) {
            render_dirty = true;
            if(menu.open) {
                const int n = static_cast<int>(menu.fields.size());
                if(key == KeyEscape || key == 'o' || key == 'q') { menu.open = false; persist(menu.before,"Settings saved"); }
                else if(key == KeyUp) menu.selected = (menu.selected + n - 1) % n;
                else if(key == KeyDown) menu.selected = (menu.selected + 1) % n;
                else if(key == KeyPageUp) menu.selected = std::max(0,menu.selected - 10);
                else if(key == KeyPageDown) menu.selected = std::min(n - 1,menu.selected + 10);
                else if(key == KeyHome) menu.selected = 0;
                else if(key == KeyEnd) menu.selected = n - 1;
                else if(key == KeyLeft || key == KeyRight || key == KeyEnter || key == 'd') {
                    Config next = config;
                    const ConfigField& field = *menu.fields[static_cast<size_t>(menu.selected)];
                    if(key == 'd') std::visit([&](auto member) { next.*member = Config{}.*member; },field.member);
                    else adjust_field(next,field,key == KeyLeft ? -1 : 1);
                    apply_live(next);
                }
                continue;
            }
            if(help_open) { help_open = false; continue; }
            const Config before = config;
            Config next = config;
            switch(key) {
                case 'q': case 'Q': g_running = false; break;
                case ' ': send("/api/v2/playback/toggle","",playback.state == "playing" ? "Pause" : "Play"); break;
                case KeyLeft: case KeyRight: {
                    const double base = now < seek_hold_until ? seek_target : position;
                    seek_target = std::max(0.0,base + (key == KeyLeft ? -1 : 1) * config.seek_seconds);
                    if(playback.duration > 0.0) seek_target = std::min(seek_target,playback.duration);
                    seek_hold_until = now + std::chrono::milliseconds(800);
                    char body[64];
                    std::snprintf(body,sizeof(body),"{\"position\":%.3f}",seek_target);
                    send("/api/v2/playback/seek",body,"Seek " + clock_text(seek_target));
                    break;
                }
                case 'n': send("/api/v2/playback/next","","Next track"); break;
                case 'p': send("/api/v2/playback/previous","","Previous track"); break;
                case 's': send("/api/v2/playback/shuffle/toggle","","Shuffle toggled"); break;
                case 'r': send("/api/v2/playback/repeat/toggle","","Repeat toggled"); break;
                case KeyUp: case KeyDown: case KeyPageUp: case KeyPageDown:
                    visual_state.manual_scroll += key == KeyUp ? -1 : key == KeyDown ? 1 : key == KeyPageUp ? -5 : 5;
                    visual_state.manual_until = now + std::chrono::seconds(4);
                    break;
                case '[': case ']':
                    next.sync_offset_ms = std::clamp(next.sync_offset_ms + (key == ']' ? 50 : -50),-3000,3000);
                    show_toast("Sync offset " + std::string(next.sync_offset_ms > 0 ? "+" : "") + std::to_string(next.sync_offset_ms) + " ms");
                    break;
                case 'v': next.view = next.view == "list" ? "focus" : next.view == "focus" ? "compact" : "list"; show_toast("View: " + next.view); break;
                case 'f': next.look = next.look == "modern" ? "classic" : "modern"; show_toast("Look: " + next.look); break;
                case 't': show_toast(std::string("Theme: ") + apply_next_theme(next)); break;
                case 'o': case ',': menu.open = true; menu.before = config; menu.fields = editable_fields(); menu.selected = std::clamp(menu.selected,0,static_cast<int>(menu.fields.size()) - 1); break;
                case '?': case 'h': help_open = true; break;
                default: break;
            }
            if(!changed_keys(before,next).empty()) { apply_live(next); persist(before,""); }
        }
        const std::array<bool,5> flags{playback.transition_pending,playback.end_pending,playback.time_coherent,playback.connection_lost,playback.access_denied};
        const std::array<double,2> transport{playback.duration,playback.rate};
        const bool sidebar = terminal.ansi() && modern_look(config,size) && sidebar_width(config,size) > 0;
        if(sidebar && playback.artwork_url != art_url) {
            art_url = playback.artwork_url; art.reset();
            if(!art_url.empty()) art_jobs.emplace_back(art_url,std::async(std::launch::async,load_art,art_url));
        }
        for(auto it = art_jobs.begin();it != art_jobs.end();) {
            if(it->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready) { ++it; continue; }
            auto image = it->second.get();
            if(it->first == art_url) { art = std::move(image); render_dirty = true; }
            it = art_jobs.erase(it);
        }
        if(sidebar && config.show_visualizer && (!spectrum || spectrum_source != config.visualizer_source)) { spectrum.reset(); spectrum_source = config.visualizer_source; spectrum = std::make_unique<AudioSpectrum>(spectrum_source); }
        spectrum_levels = spectrum ? spectrum->levels() : std::vector<float>{};
        const bool bars_moving = sidebar && config.show_visualizer && std::any_of(spectrum_levels.begin(),spectrum_levels.end(),[](float v) { return v > 0.01f; });
        const bool ui_animating = bars_moving || visual_state.list_animating || now < toast_until + std::chrono::milliseconds(100) || now < visual_state.manual_until + std::chrono::milliseconds(100);
        const bool animated = terminal.ansi() && (song_window.animated(lyrics.get(),t,config) || ui_animating);
        const bool unchanged = !render_dirty && t == rendered_time && generation == rendered_generation && lyrics.get() == rendered_lyrics && status == rendered_status && playback.state == rendered_state && playback.error_message == rendered_error && flags == rendered_flags && transport == rendered_transport && song_window.phase == SongWindowTransition::Phase::Visible && !animated;
        if(unchanged) { std::this_thread::sleep_for(std::chrono::milliseconds(30)); continue; }
        render_dirty = false; rendered_time = t; rendered_generation = generation; rendered_lyrics = lyrics.get(); rendered_status = status; rendered_state = playback.state; rendered_error = playback.error_message; rendered_flags = flags; rendered_transport = transport;
        if(terminal.ansi()) {
            const Rect area = content_rect(config,size);
            Screen frame = song_window.render(generation,lyrics.get(),t,playback,status,config,{area.cols,area.rows},visual_state,now,position);
            const std::string lost = playback.error_message.empty() ? "Reconnecting to Cider…" : playback.error_message;
            const std::string active_toast = now < toast_until ? toast : playback.connection_lost ? lost : std::string();
            const std::string art_mode = effective_art_mode(config);
            Rect art_rect{0,0,0,0};
            if(modern_look(config,size)) { const Screen content = std::move(frame); frame = Screen(size.cols,size.rows); draw_modern_chrome(frame,content,area,playback,position,active_toast,art.get(),art_mode,art_rect,spectrum_levels,config); }
            else {
                if(playback.state == "paused") draw_pause_indicator(frame,config);
                if(playback.connection_lost) draw_centered_row(frame,size.rows,lost,0.9,ColorRole::Status,config);
                if(now < toast_until) draw_centered_row(frame,1,toast,0.9,ColorRole::Status,config);
            }
            const Rect overlay_bounds = modern_look(config,size) ? Rect{1,area.left - 1,size.rows,size.cols - area.left + 2} : Rect{1,1,size.rows,size.cols};
            if(menu.open) draw_settings(frame,overlay_bounds,menu,config);
            else if(help_open) draw_help(frame,overlay_bounds,config);
            const bool show_image = art_rect.rows > 0;
            std::ostringstream key;
            if(show_image) key << art_mode << ':' << art.get() << ':' << art_rect.top << ',' << art_rect.left << ',' << art_rect.rows << ',' << art_rect.cols;
            // A sixel image only disappears when its cells are rewritten; blank cells would never be, so repaint everything once.
            if(!image_key.empty() && key.str() != image_key && !kitty_placed) presenter.invalidate();
            const bool redraw_image = show_image && (key.str() != image_key || presenter.changed_in(frame,art_rect.top,art_rect.left,art_rect.rows,art_rect.cols));
            // kitty images float above text and survive cell writes, so remove before anything moves or covers them.
            if(kitty_placed && (key.str() != image_key || redraw_image)) { std::cout << kitty_delete(); kitty_placed = false; }
            presenter.present(std::move(frame));
            if(redraw_image) {
                if(key.str() != image_payload_key) {
                    // Windows Terminal maps sixel pixels to cells at 10x20 per cell (VT340 geometry), whatever the font.
                    image_payload = art_mode == "kitty" ? kitty_place(art->png,art_rect.cols,art_rect.rows) : sixel_encode(*art,art_rect.cols * 10,art_rect.rows * 20);
                    image_payload_key = key.str();
                }
                std::cout << "\x1b[" << art_rect.top << ';' << art_rect.left << 'H' << image_payload << std::flush;
                kitty_placed = art_mode == "kitty";
            }
            image_key = key.str();
        }
        else { static std::string last_plain_track,last_plain_status,last_plain_error; static bool was_paused = false; if(playback.connection_lost && playback.error_message != last_plain_error) std::cout << terminal_text(playback.error_message) << '\n'; last_plain_error = playback.connection_lost ? playback.error_message : ""; if(!lyrics && status != last_plain_status) { plain_last_index = -1000; last_plain_status = status; } const std::string track = playback_track_key(playback); if(track != last_plain_track) { plain_last_index = -1000; last_plain_track = track; } if(playback.state == "paused" && !was_paused) std::cout << "⏸ Paused\n" << std::flush; if(playback.state == "playing" && was_paused) std::cout << "▶ Playing\n" << std::flush; was_paused = playback.state == "paused"; if(!playback.transition_pending && playback.time_coherent) render_plain_change(lyrics.get(),t,plain_last_index,status); else if(!lyrics) render_plain_change(nullptr,t,plain_last_index,status); }
        const int active_fps = (animated || playback.state != "paused") ? config.fps : std::min(config.fps,15);
        const auto frame_duration = std::chrono::microseconds(1000000 / std::max(1,active_fps));
        next_frame = std::max(next_frame + frame_duration,Clock::now());
        std::this_thread::sleep_until(next_frame);
    }
    if(kitty_placed) std::cout << kitty_delete() << std::flush;
    shared.cv.notify_all();

    return 0;
}
}
