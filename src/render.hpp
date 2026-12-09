#pragma once
// Drawing the lyrics: the list, focus and compact views, the line animations and the waiting dots.
#include "terminal.hpp"

namespace cider {

double smoothstep(double x);
double smootherstep(double x);
double transition_ease(double x, const std::string& mode);

enum class ColorRole { Focus, Context, Concurrent, BackgroundVocal, Waiting, Transition, Status };
CellStyle style_for_alpha(double alpha, ColorRole role, const Config& config);
// If left is more than 0 the text starts at that column, otherwise it is centered.
void draw_centered_row(Screen& screen, int row, const std::string& text, double alpha, ColorRole role,
                       const Config& config, int left = 0);
void draw_pause_indicator(Screen& screen, const Config& config);
std::string selected_song_style(const Config& config);
double song_transition_coverage(const std::string& style, double p, double nx, double ny, int row, int col);

struct GapInfo {
    int previous = -1;
    int next = -1;
    double start = 0.0;
    double end = 0.0;
};
std::optional<GapInfo> waiting_gap_at(const Lyrics& lyrics, double t, double min_gap);

// Animation stuff that has to be remembered from one frame to the next.
struct VisualState {
    std::string lyrics_key;
    std::map<int, int> active_lane_for_line;
    bool waiting = false;
    int waiting_next = -1;
    double waiting_start = 0.0;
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
Screen compose_frame(const Lyrics* lyrics, double t, const std::string& status, const Config& requested_config,
                     TermSize size, VisualState& visual, Clock::time_point now = Clock::now());
Screen compose_loading_frame(const Config& config, TermSize size, Clock::time_point now);
Screen combine_transition_frames(const Screen& outgoing, const Screen& incoming, double progress, const Config& config);
void render_plain_change(const Lyrics* lyrics, double t, int& last_index, const std::string& status);

} // namespace cider
