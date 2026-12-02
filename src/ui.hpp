#pragma once
// The modern look: the frame, the sidebar, the settings and help panels, and the colour themes.
#include "media.hpp"

namespace cider {

struct Rect {
    int top = 1, left = 1, rows = 1, cols = 1;
};
bool modern_look(const Config& c, TermSize s);
int sidebar_width(const Config& c, TermSize s);
Rect content_rect(const Config& c, TermSize s);
std::string clock_text(double seconds);
void draw_modern_chrome(Screen& screen, const Screen& content, const Rect& area, const Playback& playback,
                        double position, const std::string& toast, const ArtImage* art, const std::string& art_mode,
                        Rect& art_rect, const std::vector<float>& spectrum, const Config& config);

struct SettingsMenu {
    bool open = false;
    int selected = 0;
    Config before;
    std::vector<const ConfigField*> fields;
};
std::vector<const ConfigField*> editable_fields();
void adjust_field(Config& c, const ConfigField& field, int direction);
void self_check_settings();
void draw_settings(Screen& screen, const Rect& bounds, const SettingsMenu& menu, const Config& config);
void draw_help(Screen& screen, const Rect& bounds, const Config& config);
// Goes to the next colour theme and returns its name.
const char* apply_next_theme(Config& c);

} // namespace cider
