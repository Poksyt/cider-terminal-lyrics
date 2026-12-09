// The modern look's frame and the panels that get drawn on top of it.
#include "ui.hpp"
#include "render.hpp"
#include <cassert>

namespace cider {

bool modern_look(const Config& c, TermSize s) {
    return c.look == "modern" && s.cols >= 50 && s.rows >= 12;
}
int sidebar_width(const Config& c, TermSize s) {
    return c.show_sidebar && s.cols >= 84 ? std::clamp(s.cols / 4, 24, 36) : 0;
}
int progress_row(const Config& c, TermSize s) {
    return c.show_key_hints ? s.rows - 3 : s.rows - 1;
}
// Where the lyrics go. In the classic look it's the whole terminal, in the modern look it's the right side.
Rect content_rect(const Config& c, TermSize s) {
    if (!modern_look(c, s)) return {1, 1, s.rows, s.cols};
    const int pane_left = sidebar_width(c, s) ? sidebar_width(c, s) + 3 : 2;
    return {4, pane_left + 1, std::max(1, progress_row(c, s) - 5), std::max(1, s.cols - pane_left - 2)};
}
std::string clock_text(double seconds) {
    const int s = std::max(0, static_cast<int>(seconds));
    char buffer[24];
    std::snprintf(buffer, sizeof(buffer), "%02d:%02d", s / 60, s % 60);
    return buffer;
}
void draw_visualizer(Screen& screen, int top, int bottom, int left, int width, double t,
                     const std::vector<float>& spectrum, const Config& config) {
    static const char* levels[] = {" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
    const int rows = bottom - top + 1, bars = std::max(1, (width + 1) / 2);
    const CellStyle style = rgb_style(mix_rgb(accent_rgb(config), {255, 255, 255}, 0.15));
    for (int i = 0; i < bars; ++i) {
        double v = 0.0;
        if (!spectrum.empty()) {
            const size_t n = spectrum.size();
            for (size_t b = static_cast<size_t>(i) * n / static_cast<size_t>(bars);
                 b < std::max<size_t>(static_cast<size_t>(i) * n / static_cast<size_t>(bars) + 1,
                                      static_cast<size_t>(i + 1) * n / static_cast<size_t>(bars));
                 ++b)
                v = std::max<double>(v, spectrum[b]);
        } else
            v = 0.5 +
                0.5 * std::sin(t * 2.3 + i * 0.9) *
                    std::sin(
                        t * 1.3 + i * 0.37 +
                        std::sin(
                            t * 0.7 +
                            i)); // shortcut: no real sound here (macOS, or no speakers), so the bars are fake, upgrade when macOS capture is added
        const int height = static_cast<int>(std::lround(std::clamp(v, 0.04, 1.0) * rows * 8));
        for (int r = 0; r < rows; ++r) {
            const int fill = std::clamp(height - r * 8, 0, 8);
            if (fill) screen.put(bottom - r, left + i * 2, levels[fill], style);
        }
    }
}
// art_rect gets the spot where the picture (kitty or sixel) goes. It stays empty if there is no picture.
// Draws the modern frame: header, sidebar (cover, song info, visualizer), progress bar and key hints.
void draw_modern_chrome(Screen& screen, const Screen& content, const Rect& area, const Playback& playback,
                        double position, const std::string& toast, const ArtImage* art, const std::string& art_mode,
                        Rect& art_rect, const std::vector<float>& spectrum, const Config& config) {
    art_rect = Rect{0, 0, 0, 0};
    const int W = screen.cols(), H = screen.rows();
    const Rgb accent = accent_rgb(config), base = base_rgb(config),
              focus{config.focus_r, config.focus_g, config.focus_b},
              muted{config.context_r, config.context_g, config.context_b};
    const CellStyle line = rgb_style(mix_rgb(accent, base, 0.45)), accent_bold = rgb_style(accent, true),
                    text = rgb_style(focus), dim = rgb_style(muted);
    const int sw = sidebar_width(config, {W, H}), prow = progress_row(config, {W, H}), divider = sw ? sw + 2 : 0;
    for (int y = 1; y <= area.rows; ++y)
        for (int x = 1; x <= area.cols; ++x)
            screen.at(area.top + y - 1, area.left + x - 1) = content.at(y, x);
    auto hline = [&](int row, const char* l, const char* r) {
        screen.put(row, 1, l, line);
        for (int x = 2; x < W; ++x)
            screen.put(row, x, "─", line);
        screen.put(row, W, r, line);
    };
    hline(1, "╭", "╮");
    hline(3, "├", "┤");
    hline(H, "╰", "╯");
    if (config.show_key_hints) hline(H - 2, "├", "┤");
    for (int y = 2; y < H; ++y)
        if (y != 3 && !(config.show_key_hints && y == H - 2)) {
            screen.put(y, 1, "│", line);
            screen.put(y, W, "│", line);
        }
    if (divider) {
        screen.put(3, divider, "┬", line);
        for (int y = 4; y <= prow; ++y)
            screen.put(y, divider, "│", line);
        screen.put(config.show_key_hints ? H - 2 : H, divider, "┴", line);
    }
    // "\xEF\xB8\x8E" asks the terminal for the plain text symbol instead of a colour emoji.
    const std::string state = playback.connection_lost      ? "⟳ Reconnecting"
                              : playback.state == "playing" ? "▶" "\xEF\xB8\x8E" " Playing"
                              : playback.state == "paused"  ? "⏸" "\xEF\xB8\x8E" " Paused"
                                                            : "■ Stopped";
    const int state_w = text_cell_width(state), toast_w = std::min(text_cell_width(toast), W / 3);
    int col = draw_text(screen, 2, 3, "♫ ", accent_bold, 2);
    const std::string heading =
        sw || playback.name.empty()
            ? (config.cider_branding ? "Cider Lyrics" : "Lyrics")
            : terminal_text(playback.name + (playback.artist.empty() ? "" : " — " + playback.artist));
    draw_text(screen, 2, col, heading, text, toast.empty() ? W - state_w - col - 4 : (W - toast_w) / 2 - col - 1);
    if (!toast.empty()) draw_text(screen, 2, (W - toast_w) / 2 + 1, toast, dim, toast_w);
    draw_text(screen, 2, W - 1 - state_w, state, accent_bold, state_w);
    if (sw) {
        int row = 5;
        const int limit = prow - (config.show_visualizer ? 4 : 0);
        const int art_rows = art_usable(art, art_mode) ? std::min((sw - 1) / 2, limit - row - 8) : 0;
        if (art_rows >= 4) {
            const Rect cells{row, 3 + (sw - 1 - art_rows * 2) / 2, art_rows, art_rows * 2};
            if (art_mode == "blocks")
                draw_art(screen, cells.top, cells.left, cells.cols, cells.rows, *art);
            else
                art_rect = cells; // leave this empty, the picture gets drawn here after the frame
            row += art_rows + 1;
        }
        for (const auto& [label, value] : std::array<std::pair<const char*, std::string>, 3>{
                 {{"Title", playback.name}, {"Artist", playback.artist}, {"Album", playback.album}}}) {
            if (row + 1 > limit) break;
            draw_text(screen, row++, 3, label, rgb_style(accent), sw - 1);
            draw_text(screen, row++, 3, value.empty() ? "—" : terminal_text(value), text, sw - 1);
            ++row;
        }
        if (config.show_visualizer && prow - 2 >= row)
            draw_visualizer(screen, prow - 2, prow, 3, sw - 1, position, spectrum, config);
    }
    const int pane_left = divider ? divider + 1 : 2;
    const std::string elapsed = clock_text(position), total = clock_text(playback.duration);
    const int bar_start = draw_text(screen, prow, pane_left + 1, elapsed, text, 10) + 2;
    const int total_col = W - 1 - text_cell_width(total);
    const int bar_w = total_col - 2 - bar_start;
    const int filled = playback.duration > 0.0
                           ? static_cast<int>(std::lround(std::clamp(position / playback.duration, 0.0, 1.0) * bar_w))
                           : 0;
    for (int x = 0; x < bar_w; ++x)
        screen.put(prow, bar_start + x, x < filled ? "━" : "─",
                   x < filled ? rgb_style(accent) : rgb_style(mix_rgb(muted, base, 0.55)));
    draw_text(screen, prow, total_col, total, text, 10);
    if (config.show_key_hints) {
        static const std::pair<const char*, const char*> hints[] = {
            {"Space", "Play/Pause"}, {"←→", "Seek"}, {"n p", "Track"},  {"↑↓", "Scroll"}, {"v", "View"},
            {"f", "Look"},           {"t", "Theme"}, {"o", "Settings"}, {"?", "Help"},    {"q", "Quit"}};
        const CellStyle keycap =
            with_bg(rgb_style(mix_rgb(accent, {255, 255, 255}, 0.45), true), mix_rgb(accent, base, 0.78));
        int c = 3;
        for (const auto& [key, label] : hints) {
            const int need = text_cell_width(key) + text_cell_width(label) + 5;
            if (c + need > W) break;
            c = draw_text(screen, H - 1, c, std::string(" ") + key + " ", keycap, need);
            c = draw_text(screen, H - 1, c + 1, label, dim, need) + 2;
        }
    }
}
Rgb panel_rgb(const Config& c) {
    return mix_rgb(base_rgb(c), accent_rgb(c), 0.08);
}
// Centers a panel inside bounds. In the modern look that's the lyrics side, so it never covers the album art.
Rect draw_panel(Screen& screen, const Rect& bounds, int rows, int cols, const std::string& title,
                const Config& config) {
    rows = std::clamp(rows, 3, bounds.rows);
    cols = std::clamp(cols, 6, bounds.cols);
    const int top = bounds.top + (bounds.rows - rows) / 2, left = bounds.left + (bounds.cols - cols) / 2;
    const Rgb panel = panel_rgb(config);
    const CellStyle border = with_bg(rgb_style(accent_rgb(config)), panel), fill = with_bg(CellStyle{}, panel);
    for (int y = top; y < top + rows; ++y)
        for (int x = left; x < left + cols; ++x) {
            const bool edge_y = y == top || y == top + rows - 1, edge_x = x == left || x == left + cols - 1;
            const char* glyph = edge_y && edge_x ? (y == top ? (x == left ? "╭" : "╮") : (x == left ? "╰" : "╯"))
                                : edge_y         ? "─"
                                : edge_x         ? "│"
                                                 : " ";
            screen.put(y, x, glyph, edge_y || edge_x ? border : fill);
        }
    draw_text(screen, top, left + 2, " " + title + " ", with_bg(rgb_style(accent_rgb(config), true), panel), cols - 4);
    return {top + 1, left + 2, rows - 2, cols - 4};
}
std::vector<const ConfigField*> editable_fields() {
    static const std::set<std::string> hidden{"apptoken",           "auto_authorize", "api_host",       "api_port",
                                              "connect_timeout_ms", "terminal_mode",  "context_spread", "text_scale",
                                              "primary_r",          "primary_g",      "primary_b",      "secondary_r",
                                              "secondary_g",        "secondary_b"};
    std::vector<const ConfigField*> out;
    for (const auto& field : config_schema())
        if (!hidden.count(field.key)) out.push_back(&field);
    return out;
}
double nice_step(double raw) {
    const double p = std::pow(10.0, std::floor(std::log10(std::max(raw, 1e-9))));
    return raw >= 5 * p ? 5 * p : raw >= 2 * p ? 2 * p : p;
}
// Changes one setting by one step. Lists cycle, numbers go up or down, true and false flip.
void adjust_field(Config& c, const ConfigField& field, int direction) {
    std::visit(
        [&](auto member) {
            using T = std::decay_t<decltype(c.*member)>;
            if constexpr (std::is_same_v<T, bool>)
                c.*member = !(c.*member);
            else if constexpr (std::is_same_v<T, std::string>) {
                std::vector<std::string> options;
                std::stringstream in(field.choices);
                for (std::string option; std::getline(in, option, '|');)
                    options.push_back(option);
                if (options.empty()) return;
                const int n = static_cast<int>(options.size());
                const auto found = std::find(options.begin(), options.end(), c.*member);
                const int i = found == options.end() ? 0 : static_cast<int>(found - options.begin());
                c.*member = options[static_cast<size_t>(((i + direction) % n + n) % n)];
            } else {
                const double range = field.maximum - field.minimum;
                const double step =
                    std::is_same_v<T, int> ? std::max(1.0, nice_step(range / 60.0)) : nice_step(range / 40.0);
                double v = static_cast<double>(c.*member);
                if (field.allow_zero && v == 0.0)
                    v = direction > 0 ? field.minimum : 0.0;
                else {
                    v += direction * step;
                    v = field.allow_zero && v < field.minimum ? 0.0 : std::clamp(v, field.minimum, field.maximum);
                }
                if constexpr (std::is_same_v<T, int>)
                    c.*member = static_cast<int>(std::lround(v));
                else
                    c.*member = v;
            }
        },
        field.member);
}
void self_check_settings() {
    assert(nice_step(0.049) == 0.02 && nice_step(80.0) == 50.0 && nice_step(1.0) == 1.0);
    Config c;
    const auto find = [](const char* key) {
        return *std::find_if(config_schema().begin(), config_schema().end(),
                             [&](const ConfigField& f) { return std::string(f.key) == key; });
    };
    adjust_field(c, find("look"), 1);
    assert(c.look == "classic");
    adjust_field(c, find("look"), 1);
    assert(c.look == "modern");
    c.view = "list";
    adjust_field(c, find("view"), -1);
    assert(c.view == "compact");
    adjust_field(c, find("big_font_width_scale"), -1);
    assert(c.big_font_width_scale == 0.0);
    adjust_field(c, find("big_font_width_scale"), 1);
    assert(c.big_font_width_scale == 0.1);
    adjust_field(c, find("big_font_width_scale"), -1);
    assert(c.big_font_width_scale == 0.0);
    c.fps = 144;
    adjust_field(c, find("fps"), 1);
    assert(c.fps == 144);
    adjust_field(c, find("bold_text"), 1);
    assert(!c.bold_text);
    (void)c;
    std::vector<float> tone(2048);
    for (size_t i = 0; i < tone.size(); ++i)
        tone[i] = static_cast<float>(std::sin(6.283185307179586 * 1000.0 * static_cast<double>(i) / 48000.0));
    const auto db = spectrum_db(tone, 48000.0, 48);
    const auto loudest = std::max_element(db.begin(), db.end()) - db.begin();
    assert(loudest == static_cast<long>(48.0 * std::log(1000.0 / 40.0) / std::log(400.0)));
    (void)loudest;
    // The cover blend starts as the old cover and ends as the new one.
    ArtImage black, white;
    black.width = black.height = white.width = white.height = 4;
    black.pixels.assign(16, Rgb{0, 0, 0});
    white.pixels.assign(16, Rgb{255, 255, 255});
    Config fade;
    fade.song_transition_style = "dissolve";
    const auto start = blend_art(&black, white, 0.0, fade), end = blend_art(&black, white, 1.0, fade);
    assert(start && start->pixels.front() == (Rgb{0, 0, 0}) && end->pixels.back() == (Rgb{255, 255, 255}));
    (void)start;
    (void)end;
}
void draw_settings(Screen& screen, const Rect& bounds, const SettingsMenu& menu, const Config& config) {
    if (menu.fields.empty()) return;
    const Rect inner = draw_panel(screen, bounds, bounds.rows - 2, std::min(bounds.cols - 4, 78), "Settings", config);
    const Rgb panel = panel_rgb(config), white{255, 255, 255},
              bar = mix_rgb(accent_rgb(config), base_rgb(config), 0.30);
    const CellStyle key = with_bg(rgb_style({config.context_r, config.context_g, config.context_b}), panel),
                    value = with_bg(rgb_style({config.focus_r, config.focus_g, config.focus_b}), panel),
                    picked = with_bg(rgb_style(white, true), bar);
    const int list_rows = std::max(1, inner.rows - 3), count = static_cast<int>(menu.fields.size());
    const int first = std::clamp(menu.selected - list_rows / 2, 0, std::max(0, count - list_rows));
    for (int i = 0; i < list_rows && first + i < count; ++i) {
        const ConfigField& field = *menu.fields[static_cast<size_t>(first + i)];
        const bool selected = first + i == menu.selected;
        const int row = inner.top + i;
        if (selected)
            for (int x = inner.left - 1; x <= inner.left + inner.cols; ++x)
                screen.put(row, x, " ", picked);
        draw_text(screen, row, inner.left, field.key, selected ? picked : key, inner.cols / 2);
        const std::string shown = "‹ " + config_value_text(config, field) + " ›";
        const int width = std::min(text_cell_width(shown), inner.cols / 2);
        draw_text(screen, row, inner.left + inner.cols - width, shown, selected ? picked : value, width);
    }
    const ConfigField& field = *menu.fields[static_cast<size_t>(menu.selected)];
    std::ostringstream help;
    if (*field.description)
        help << field.description;
    else if (*field.choices)
        help << "Options: " << field.choices;
    else if (!std::holds_alternative<bool Config::*>(field.member))
        help << "Range " << field.minimum << " to " << field.maximum;
    help << "   (" << menu.selected + 1 << '/' << count << ')';
    draw_text(screen, inner.top + inner.rows - 2, inner.left, help.str(), key, inner.cols);
    draw_text(screen, inner.top + inner.rows - 1, inner.left,
              "↑↓ PgUp PgDn select   ←→ Enter change   d default   Esc save & close",
              with_bg(rgb_style(accent_rgb(config)), panel), inner.cols);
}
void draw_help(Screen& screen, const Rect& bounds, const Config& config) {
    static const std::pair<const char*, const char*> keys[] = {{"Space", "Play / pause"},
                                                               {"← →", "Seek back / forward"},
                                                               {"n  p", "Next / previous track"},
                                                               {"s  r", "Toggle shuffle / repeat"},
                                                               {"↑ ↓", "Scroll the lyric list"},
                                                               {"[  ]", "Show lyrics 50 ms later / earlier"},
                                                               {"v", "Next view: list, focus, compact"},
                                                               {"f", "Modern / classic look"},
                                                               {"t", "Next color theme"},
                                                               {"o", "Settings"},
                                                               {"q", "Quit"}};
    const Rect inner = draw_panel(screen, bounds, static_cast<int>(std::size(keys)) + 4, 54, "Keys", config);
    const Rgb panel = panel_rgb(config);
    for (size_t i = 0; i < std::size(keys) && static_cast<int>(i) + 1 < inner.rows; ++i) {
        const int row = inner.top + 1 + static_cast<int>(i);
        draw_text(screen, row, inner.left + 1, keys[i].first, with_bg(rgb_style(accent_rgb(config), true), panel), 8);
        draw_text(screen, row, inner.left + 10, keys[i].second,
                  with_bg(rgb_style({config.focus_r, config.focus_g, config.focus_b}), panel), inner.cols - 11);
    }
}
struct ThemePreset {
    const char* name;
    Rgb focus, context, accent, transition;
};
const std::array<ThemePreset, 7> kThemes{
    {{"Violet", {245, 240, 255}, {150, 140, 180}, {140, 92, 255}, {200, 150, 255}},
     {"Classic", {255, 255, 255}, {145, 145, 145}, {170, 170, 190}, {255, 185, 110}},
     {"Ocean", {225, 245, 255}, {110, 150, 175}, {40, 170, 235}, {120, 220, 255}},
     {"Sunset", {255, 238, 222}, {180, 138, 120}, {255, 112, 80}, {255, 190, 110}},
     {"Forest", {228, 255, 232}, {120, 160, 128}, {70, 200, 120}, {180, 240, 140}},
     {"Rose", {255, 232, 240}, {175, 130, 150}, {240, 90, 150}, {255, 160, 200}},
     {"Mono", {235, 235, 235}, {120, 120, 120}, {200, 200, 200}, {255, 255, 255}}}};
const char* apply_next_theme(Config& c) {
    int current = -1;
    for (size_t i = 0; i < kThemes.size(); ++i)
        if (kThemes[i].accent == accent_rgb(c) && kThemes[i].focus == Rgb{c.focus_r, c.focus_g, c.focus_b})
            current = static_cast<int>(i);
    const ThemePreset& t = kThemes[static_cast<size_t>(current + 1) % kThemes.size()];
    auto set = [](int& r, int& g, int& b, const Rgb& v) {
        r = v[0];
        g = v[1];
        b = v[2];
    };
    set(c.focus_r, c.focus_g, c.focus_b, t.focus);
    set(c.context_r, c.context_g, c.context_b, t.context);
    set(c.accent_r, c.accent_g, c.accent_b, t.accent);
    set(c.transition_r, c.transition_g, c.transition_b, t.transition);
    set(c.concurrent_r, c.concurrent_g, c.concurrent_b, mix_rgb(t.focus, t.accent, 0.2));
    set(c.background_vocal_r, c.background_vocal_g, c.background_vocal_b, mix_rgb(t.context, t.accent, 0.25));
    set(c.waiting_r, c.waiting_g, c.waiting_b, mix_rgb(t.accent, t.focus, 0.4));
    set(c.status_r, c.status_g, c.status_b, t.context);
    return t.name;
}

} // namespace cider
