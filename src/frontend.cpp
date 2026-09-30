#ifndef CIDER_APPLICATION_BUILD
#define CIDER_DECLARATIONS_ONLY
#include "backend.cpp"
#undef CIDER_DECLARATIONS_ONLY
#endif
#include <cstdio>
#include <cassert>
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
    std::string out;
    int used = 0;
    auto units = utf8_units(s);
    for(size_t i = 0; i < units.size(); ++i) {
        int w = std::max(0,unicode_cell_width(units[i]));
        if(used + w > max_cells) {
            if(max_cells >= 1 && used < max_cells) out += "…";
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
    bool operator==(const CellStyle& o) const { return r == o.r && g == o.g && b == o.b && bold == o.bold; }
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
    s.bold = config.bold_text && (role == ColorRole::Focus || role == ColorRole::Concurrent) && alpha > 0.72;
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
        if(cell.glyph.empty() || cell.glyph == " " || cell.continuation) continue;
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
                    if(cell.glyph == " ") {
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
void draw_centered_row(Screen& screen,int row,const std::string& text,double alpha,ColorRole role,const Config& config) {
    if(row < 1 || row > screen.rows() || alpha < 0.008 || text.empty()) return;
    const int usable = std::max(1,screen.cols() - config.horizontal_padding * 2);
    std::string clipped = utf8_clip_cells(text,usable);
    int width = text_cell_width(clipped);
    int col = std::max(1,(screen.cols() - width) / 2 + 1);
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
void draw_progressive_normal_row(Screen& screen,int row,const LyricLine& line,double t,double base_alpha,double high_alpha,ColorRole role,const Config& config) {
    if(row < 1 || row > screen.rows() || line.text.empty()) return;
    assert(!line.glyphs.empty());
    const auto& schedule = line.glyphs;
    if(schedule.empty()) {
        draw_centered_row(screen,row,line.text,high_alpha,role,config);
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
    const int usable = std::max(1,screen.cols() - config.horizontal_padding * 2);
    int width = 0;
    size_t visible_count = 0;
    for(const auto& g : schedule) {
        int w = std::max(0,unicode_cell_width(g.text));
        if(width + w > usable) break;
        width += w;
        ++visible_count;
    }
    const int final_start_col = std::max(1,(screen.cols() - width) / 2 + 1);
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
            const double explosion = ts == "explode" ? std::sin(tr * 3.141592653589793) * (1.0 - tr) : 0.0;
            const double spread = ts == "explode" ? tr : 1.0;
            const double angle = static_cast<double>(gi + 1) * 2.399963229728653;
            const double tx = final_start_col + width * 0.5 + (final_col - final_start_col - width * 0.5) * spread + col_shift + std::cos(angle) * config.layer_explode_columns * explosion;
            const double ty = row + row_shift + std::sin(angle) * config.layer_explode_rows * explosion;
            const bool sliding = ts == "explode" || ts == "slide_left" || ts == "slide_right" || ts == "slide_up" || ts == "slide_down";
            if(!sliding || !config.transition_motion_blur) {
                const int rr = static_cast<int>(std::lround(ty));
                const int cc = static_cast<int>(std::lround(tx));
                if(rr >= 1 && rr <= screen.rows() && cc >= 1 && cc <= screen.cols()) screen.put(rr,cc,g.text,style_for_alpha(a * reveal_alpha,role,config));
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
                    if(rr >= 1 && rr <= screen.rows() && cc >= 1 && cc <= screen.cols()) screen.put_brighter(rr,cc,g.text,style_for_alpha(weighted,role,config));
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
                        const CellStyle st = style_for_alpha(alpha * mask_alpha,ColorRole::Focus,config);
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
                            const CellStyle st = style_for_alpha(weighted,ColorRole::Focus,config);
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
Screen compose_frame(const Lyrics* lyrics,double t,const std::string& status,const Config& config,TermSize size,VisualState& visual,Clock::time_point now = Clock::now()) {
    Screen screen(size.cols,size.rows);
    if(!lyrics || lyrics->lines.empty()) {
        visual.active_lane_for_line.clear();
        visual.lyrics_key.clear();
        visual.waiting = false;
        visual.burst_line = -1; visual.bursting = false;
        draw_centered_row(screen,std::max(1,size.rows / 2),status.empty() ? "Waiting for lyrics…" : status,0.76,ColorRole::Status,config);
        return screen;
    }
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
        if(!cell.continuation && cell.glyph != " " && !cell.glyph.empty()) result.put_brighter(row,col,cell.glyph,cell.style);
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
            handoff_decay = std::max(0.08 / config.sync_correction,std::abs(handoff_correction) / std::max(0.000001,rate * 0.5));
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
int run_frontend(int argc,char** argv) {
    std::ios::sync_with_stdio(false);
    const std::string option = argc > 1 ? argv[1] : "";
    if(argc > 2 || (argc > 1 && option != "--help" && option != "-h" && option != "--config" && option != "--init-config" && option != "--probe" && option != "--terminal-size")) { std::cerr << "Unknown arguments. Use --help.\n"; return 2; }
    if(argc > 1 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        std::cout << "Cider Terminal Lyrics\n\n" "Run Cider first, then launch this program. Settings and apptoken\n" "are read from the per-user config file. If apptoken is blank and\n" "auto_authorize=true, Cider will show an authorization request.\n\n" "  --config       Print the config file path\n" "  --init-config  Create a default config if it does not exist\n" "  --probe        Test the configured Cider API connection\n" "  --terminal-size Print the currently detected terminal viewport\n";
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
        const std::array<bool,5> flags{playback.transition_pending,playback.end_pending,playback.time_coherent,playback.connection_lost,playback.access_denied};
        const std::array<double,2> transport{playback.duration,playback.rate};
        const bool animated = terminal.ansi() && song_window.animated(lyrics.get(),t,config);
        const bool unchanged = !render_dirty && t == rendered_time && generation == rendered_generation && lyrics.get() == rendered_lyrics && status == rendered_status && playback.state == rendered_state && playback.error_message == rendered_error && flags == rendered_flags && transport == rendered_transport && song_window.phase == SongWindowTransition::Phase::Visible && !animated;
        if(unchanged) { std::this_thread::sleep_for(std::chrono::milliseconds(30)); continue; }
        render_dirty = false; rendered_time = t; rendered_generation = generation; rendered_lyrics = lyrics.get(); rendered_status = status; rendered_state = playback.state; rendered_error = playback.error_message; rendered_flags = flags; rendered_transport = transport;
        if(terminal.ansi()) { Screen frame = song_window.render(generation,lyrics.get(),t,playback,status,config,size,visual_state,now,position); if(playback.state == "paused") draw_pause_indicator(frame,config); if(playback.connection_lost) draw_centered_row(frame,size.rows,playback.error_message.empty() ? "Reconnecting to Cider…" : playback.error_message,0.9,ColorRole::Status,config); presenter.present(std::move(frame)); }
        else { static std::string last_plain_track,last_plain_status,last_plain_error; static bool was_paused = false; if(playback.connection_lost && playback.error_message != last_plain_error) std::cout << terminal_text(playback.error_message) << '\n'; last_plain_error = playback.connection_lost ? playback.error_message : ""; if(!lyrics && status != last_plain_status) { plain_last_index = -1000; last_plain_status = status; } const std::string track = playback_track_key(playback); if(track != last_plain_track) { plain_last_index = -1000; last_plain_track = track; } if(playback.state == "paused" && !was_paused) std::cout << "⏸ Paused\n" << std::flush; if(playback.state == "playing" && was_paused) std::cout << "▶ Playing\n" << std::flush; was_paused = playback.state == "paused"; if(!playback.transition_pending && playback.time_coherent) render_plain_change(lyrics.get(),t,plain_last_index,status); else if(!lyrics) render_plain_change(nullptr,t,plain_last_index,status); }
        const int active_fps = (animated || playback.state != "paused") ? config.fps : std::min(config.fps,15);
        const auto frame_duration = std::chrono::microseconds(1000000 / std::max(1,active_fps));
        next_frame = std::max(next_frame + frame_duration,Clock::now());
        std::this_thread::sleep_until(next_frame);
    }
    shared.cv.notify_all();

    return 0;
}
}
