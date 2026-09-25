#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cmath>
#include <csignal>
#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#ifdef _WIN32
#  define NOMINMAX
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <netdb.h>
#  include <sys/ioctl.h>
#  include <sys/socket.h>
#  include <sys/stat.h>
#  include <unistd.h>
#endif

namespace {
using Clock = std::chrono::steady_clock;
struct ApiEndpoint {
    std::string host = "localhost";
    int port = 10767;
    int timeout_ms = 5000;
};
ApiEndpoint g_api;
std::mutex g_api_mutex;
thread_local std::string g_http_error;

ApiEndpoint api_endpoint_snapshot() {
    std::lock_guard<std::mutex> lock(g_api_mutex);
    return g_api;
}

std::atomic<bool> g_running{true};
void on_signal(int) { g_running = false; }

std::string trim(std::string s) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), not_space));
    s.erase(std::find_if(s.rbegin(), s.rend(), not_space).base(), s.end());
    return s;
}

std::string lower_ascii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct Config {
    std::string apptoken;
    bool auto_authorize = true;
    std::string api_host = "localhost";
    int api_port = 10767;
    int connect_timeout_ms = 5000;

    // Animation / layout
    int fps = 60;
    double fade_seconds = 0.20;
    double letter_fade_seconds = 0.11;
    bool bold_text = true;
    bool letter_by_letter = true;
    bool big_font = true;
    int big_font_scale = 1;
    bool lock_focus_center = true; // keep the focused lyric vertically anchored to the viewport center
    bool context_auto = true;
    int context_before = 2;   // used when context_auto=false
    int context_after = 2;    // used when context_auto=false
    int context_max_lines = 0; // 0 = fill every row the terminal can spare
    int context_edge_margin = 1;
    int context_focus_gap = 1;
    double context_alpha = 0.46;
    // "packed" keeps history/future lines contiguous around the focus. "spread" is the old layout.
    std::string context_layout = "packed";
    bool context_spread = false; // legacy key; context_layout is authoritative
    double focus_dim_alpha = 0.34; // unsung focus stays visibly gray; never fades from black
    double layer_alpha = 0.66;
    double concurrent_alpha = 0.90; // simultaneous non-background/duet vocal brightness
    bool multilayer_lyrics = true;
    bool multilayer_auto_fit = true; // show every concurrent line that physically fits
    int max_active_layers = 3;       // legacy/manual cap when auto-fit is disabled
    int active_layer_gap = 1;        // blank rows between the large focus and active lanes
    int active_layer_spacing = 0;    // extra rows between active lanes
    int horizontal_padding = 4;
    bool alternate_screen = true;
    // true = never paint a background color; inherit the terminal profile background.
    // This lets Windows Terminal acrylic/opacity, Kitty transparency, etc. show through.
    bool use_terminal_background = true;
    int background_r = 0, background_g = 0, background_b = 0;
    bool synchronized_output = true;
    int color_steps = 24;
    int resize_poll_ms = 250; // legacy setting; viewport is sampled every rendered frame
    int config_reload_ms = 250;

    // Kept for old configs. It is intentionally NOT used to repeat characters/rows.
    int text_scale = 1;
    bool show_previous = true;
    bool show_next = true;
    int line_spacing = 1;

    // Waiting / instrumental animation
    bool waiting_animation = true;
    double waiting_min_gap = 0.65;
    double waiting_dot_period = 0.85;
    int waiting_bounce_rows = 2;
    double waiting_explode_seconds = 0.36;
    int waiting_explode_columns = 11;

    // Smooth focus-line transition particles.
    std::string line_transition_style = "grow"; // none | burst | wave | grow | swipe_left | swipe_right | slide_left | slide_right | slide_up | slide_down | dissolve | ripple | curtain
    double line_transition_seconds = 0.34;
    int line_transition_columns = 18;
    int line_transition_rows = 3;
    int line_transition_particles = 14;
    std::string line_transition_easing = "ease_in_out_cubic"; // linear | smoothstep | smootherstep | ease_out_cubic | ease_in_out_cubic | ease_out_quint
    double transition_soft_edge_cells = 2.5;
    bool transition_motion_blur = true;
    double transition_motion_blur_strength = 0.42;
    bool vertical_slide_morph = true; // slide_up/down grows from inactive gray text into the large focus lyric
    double vertical_slide_start_scale = 0.38;
    double vertical_slide_source_alpha = 0.82;
    int vertical_slide_source_gap = 1;

    // Playback synchronization runs independently from rendering.
    // sync_poll_ms is the actual phase-lock cadence; playback_poll_ms remains
    // as a legacy config key so existing config files keep loading cleanly.
    int sync_poll_ms = 50;
    int sync_deadzone_ms = 2;
    int sync_seek_threshold_ms = 220;
    int sync_max_rtt_ms = 120;
    double sync_correction = 1.0;
    std::string sync_sample_point = "response"; // response | midpoint
    bool sync_resync_on_state_change = true;
    int playback_poll_ms = 700;
    int lyrics_poll_ms = 1200;
    int sync_offset_ms = 0; // positive = show lyrics earlier, negative = later
    int track_change_poll_ms = 70;
    double track_change_sync_seconds = 1.6;
    int lyrics_change_retry_ms = 100;
    bool estimate_unsynced = true;

    // Role-specific lyric colours.
    int focus_r = 255, focus_g = 255, focus_b = 255;
    int context_r = 145, context_g = 145, context_b = 145;
    int concurrent_r = 215, concurrent_g = 225, concurrent_b = 255;
    int background_vocal_r = 150, background_vocal_g = 170, background_vocal_b = 205;
    int waiting_r = 200, waiting_g = 215, waiting_b = 255;
    int transition_r = 255, transition_g = 185, transition_b = 110;
    int status_r = 185, status_g = 185, status_b = 185;

    // Legacy aliases. Kept so older configs still load.
    int primary_r = 255, primary_g = 255, primary_b = 255;
    int secondary_r = 150, secondary_g = 150, secondary_b = 150;
};

bool parse_bool_text(const std::string& value, bool fallback) {
    std::string v = lower_ascii(trim(value));
    if (v == "true" || v == "yes" || v == "on" || v == "1") return true;
    if (v == "false" || v == "no" || v == "off" || v == "0") return false;
    return fallback;
}

std::filesystem::path config_file_path() {
#ifdef _WIN32
    if (const char* appdata = std::getenv("APPDATA"); appdata && *appdata)
        return std::filesystem::path(appdata) / "CiderTerminalLyrics" / "config.ini";
    if (const char* profile = std::getenv("USERPROFILE"); profile && *profile)
        return std::filesystem::path(profile) / "AppData" / "Roaming" / "CiderTerminalLyrics" / "config.ini";
    return std::filesystem::path("config.ini");
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home && *home)
        return std::filesystem::path(home) / "Library" / "Application Support" / "CiderTerminalLyrics" / "config.ini";
    return std::filesystem::path("config.ini");
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return std::filesystem::path(xdg) / "cider-terminal-lyrics" / "config.ini";
    if (const char* home = std::getenv("HOME"); home && *home)
        return std::filesystem::path(home) / ".config" / "cider-terminal-lyrics" / "config.ini";
    return std::filesystem::path("config.ini");
#endif
}

void clamp_config(Config& c) {
    if (trim(c.api_host).empty()) c.api_host = "localhost";
    c.api_port = std::clamp(c.api_port, 1, 65535);
    c.connect_timeout_ms = std::clamp(c.connect_timeout_ms, 500, 30000);
    c.fps = std::clamp(c.fps, 30, 144);
    c.fade_seconds = std::clamp(c.fade_seconds, 0.03, 2.0);
    c.letter_fade_seconds = std::clamp(c.letter_fade_seconds, 0.02, 0.6);
    c.big_font_scale = std::clamp(c.big_font_scale, 1, 2);
    c.context_before = std::clamp(c.context_before, 0, 100);
    c.context_after = std::clamp(c.context_after, 0, 100);
    c.context_max_lines = std::clamp(c.context_max_lines, 0, 500);
    c.context_edge_margin = std::clamp(c.context_edge_margin, 0, 12);
    c.context_focus_gap = std::clamp(c.context_focus_gap, 0, 8);
    c.context_alpha = std::clamp(c.context_alpha, 0.05, 1.0);
    c.context_layout = lower_ascii(trim(c.context_layout));
    if (c.context_layout != "spread") c.context_layout = "packed";
    c.focus_dim_alpha = std::clamp(c.focus_dim_alpha, 0.02, 0.95);
    c.layer_alpha = std::clamp(c.layer_alpha, 0.05, 0.95);
    c.concurrent_alpha = std::clamp(c.concurrent_alpha, 0.10, 1.0);
    c.max_active_layers = std::clamp(c.max_active_layers, 0, 24);
    c.active_layer_gap = std::clamp(c.active_layer_gap, 0, 6);
    c.active_layer_spacing = std::clamp(c.active_layer_spacing, 0, 4);
    c.text_scale = std::clamp(c.text_scale, 1, 3);
    c.waiting_min_gap = std::clamp(c.waiting_min_gap, 0.2, 8.0);
    c.waiting_dot_period = std::clamp(c.waiting_dot_period, 0.25, 3.0);
    c.waiting_bounce_rows = std::clamp(c.waiting_bounce_rows, 0, 4);
    c.waiting_explode_seconds = std::clamp(c.waiting_explode_seconds, 0.08, 1.5);
    c.waiting_explode_columns = std::clamp(c.waiting_explode_columns, 2, 40);
    c.line_transition_style = lower_ascii(trim(c.line_transition_style));
    static const std::set<std::string> transition_styles{
        "none", "burst", "wave", "grow", "swipe_left", "swipe_right",
        "slide_left", "slide_right", "slide_up", "slide_down", "dissolve", "ripple", "curtain"
    };
    if (!transition_styles.count(c.line_transition_style)) c.line_transition_style = "grow";
    c.line_transition_seconds = std::clamp(c.line_transition_seconds, 0.08, 1.5);
    c.line_transition_columns = std::clamp(c.line_transition_columns, 2, 80);
    c.line_transition_rows = std::clamp(c.line_transition_rows, 0, 10);
    c.line_transition_particles = std::clamp(c.line_transition_particles, 4, 64);
    c.line_transition_easing = lower_ascii(trim(c.line_transition_easing));
    static const std::set<std::string> transition_easings{
        "linear", "smoothstep", "smootherstep", "ease_out_cubic", "ease_in_out_cubic", "ease_out_quint"
    };
    if (!transition_easings.count(c.line_transition_easing)) c.line_transition_easing = "ease_in_out_cubic";
    c.transition_soft_edge_cells = std::clamp(c.transition_soft_edge_cells, 0.0, 12.0);
    c.transition_motion_blur_strength = std::clamp(c.transition_motion_blur_strength, 0.0, 1.0);
    c.vertical_slide_start_scale = std::clamp(c.vertical_slide_start_scale, 0.15, 0.95);
    c.vertical_slide_source_alpha = std::clamp(c.vertical_slide_source_alpha, 0.05, 1.0);
    c.vertical_slide_source_gap = std::clamp(c.vertical_slide_source_gap, 0, 8);
    c.color_steps = std::clamp(c.color_steps, 8, 64);
    c.resize_poll_ms = std::clamp(c.resize_poll_ms, 100, 2000);
    c.config_reload_ms = std::clamp(c.config_reload_ms, 50, 5000);
    c.sync_poll_ms = std::clamp(c.sync_poll_ms, 30, 1000);
    c.sync_deadzone_ms = std::clamp(c.sync_deadzone_ms, 0, 80);
    c.sync_seek_threshold_ms = std::clamp(c.sync_seek_threshold_ms, 100, 2000);
    c.sync_max_rtt_ms = std::clamp(c.sync_max_rtt_ms, 10, 1000);
    c.sync_correction = std::clamp(c.sync_correction, 0.10, 1.0);
    c.sync_sample_point = lower_ascii(trim(c.sync_sample_point));
    if (c.sync_sample_point != "midpoint") c.sync_sample_point = "response";
    c.playback_poll_ms = std::clamp(c.playback_poll_ms, 200, 5000);
    c.lyrics_poll_ms = std::clamp(c.lyrics_poll_ms, 700, 10000);
    c.sync_offset_ms = std::clamp(c.sync_offset_ms, -3000, 3000);
    c.track_change_poll_ms = std::clamp(c.track_change_poll_ms, 30, 500);
    c.track_change_sync_seconds = std::clamp(c.track_change_sync_seconds, 0.2, 5.0);
    c.lyrics_change_retry_ms = std::clamp(c.lyrics_change_retry_ms, 50, 1000);
    c.line_spacing = std::clamp(c.line_spacing, 1, 6);
    c.horizontal_padding = std::clamp(c.horizontal_padding, 0, 24);
    c.focus_r = std::clamp(c.focus_r, 0, 255);
    c.focus_g = std::clamp(c.focus_g, 0, 255);
    c.focus_b = std::clamp(c.focus_b, 0, 255);
    c.context_r = std::clamp(c.context_r, 0, 255);
    c.context_g = std::clamp(c.context_g, 0, 255);
    c.context_b = std::clamp(c.context_b, 0, 255);
    c.concurrent_r = std::clamp(c.concurrent_r, 0, 255);
    c.concurrent_g = std::clamp(c.concurrent_g, 0, 255);
    c.concurrent_b = std::clamp(c.concurrent_b, 0, 255);
    c.background_vocal_r = std::clamp(c.background_vocal_r, 0, 255);
    c.background_vocal_g = std::clamp(c.background_vocal_g, 0, 255);
    c.background_vocal_b = std::clamp(c.background_vocal_b, 0, 255);
    c.waiting_r = std::clamp(c.waiting_r, 0, 255);
    c.waiting_g = std::clamp(c.waiting_g, 0, 255);
    c.waiting_b = std::clamp(c.waiting_b, 0, 255);
    c.transition_r = std::clamp(c.transition_r, 0, 255);
    c.transition_g = std::clamp(c.transition_g, 0, 255);
    c.transition_b = std::clamp(c.transition_b, 0, 255);
    c.status_r = std::clamp(c.status_r, 0, 255);
    c.status_g = std::clamp(c.status_g, 0, 255);
    c.status_b = std::clamp(c.status_b, 0, 255);
    c.primary_r = std::clamp(c.primary_r, 0, 255);
    c.primary_g = std::clamp(c.primary_g, 0, 255);
    c.primary_b = std::clamp(c.primary_b, 0, 255);
    c.secondary_r = std::clamp(c.secondary_r, 0, 255);
    c.secondary_g = std::clamp(c.secondary_g, 0, 255);
    c.secondary_b = std::clamp(c.secondary_b, 0, 255);
    c.background_r = std::clamp(c.background_r, 0, 255);
    c.background_g = std::clamp(c.background_g, 0, 255);
    c.background_b = std::clamp(c.background_b, 0, 255);
}

void save_config(const Config& c, const std::filesystem::path& path) {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return;

    f << "# Cider Terminal Lyrics v2.4 configuration\n"
         "# This file is live-reloaded while the app is running.\n"
         "# Edit + save it; most changes appear within config_reload_ms.\n"
         "# Every setting below documents its accepted values/range.\n\n"

         "# (string; Cider token with playback + lyrics scopes, blank = authorize automatically)\n"
         "apptoken=" << c.apptoken << "\n"
         "# (true,false)\n"
         "auto_authorize=" << (c.auto_authorize ? "true" : "false") << "\n\n"

         "# Cider API connection\n"
         "# (hostname or IP)\n"
         "api_host=" << c.api_host << "\n"
         "# (1-65535)\n"
         "api_port=" << c.api_port << "\n"
         "# (500-30000)\n"
         "connect_timeout_ms=" << c.connect_timeout_ms << "\n\n"

         "# Live config reload\n"
         "# (50-5000)\n"
         "config_reload_ms=" << c.config_reload_ms << "\n\n"

         "# Renderer\n"
         "# (30-144)\n"
         "fps=" << c.fps << "\n"
         "# (0.03-2.0)\n"
         "fade_seconds=" << c.fade_seconds << "\n"
         "# (0.02-0.6)\n"
         "letter_fade_seconds=" << c.letter_fade_seconds << "\n"
         "# (true,false)\n"
         "bold_text=" << (c.bold_text ? "true" : "false") << "\n"
         "# (true,false)\n"
         "letter_by_letter=" << (c.letter_by_letter ? "true" : "false") << "\n"
         "# (true,false)\n"
         "synchronized_output=" << (c.synchronized_output ? "true" : "false") << "\n"
         "# (8-64)\n"
         "color_steps=" << c.color_steps << "\n"
         "# (100-2000; legacy, viewport is sampled every frame)\n"
         "resize_poll_ms=" << c.resize_poll_ms << "\n\n"

         "# Main active lyric\n"
         "# (true,false)\n"
         "big_font=" << (c.big_font ? "true" : "false") << "\n"
         "# (1,2)\n"
         "big_font_scale=" << c.big_font_scale << "\n"
         "# (true,false)\n"
         "lock_focus_center=" << (c.lock_focus_center ? "true" : "false") << "\n"
         "# (0.02-0.95)\n"
         "focus_dim_alpha=" << c.focus_dim_alpha << "\n"
         "# (0-24)\n"
         "horizontal_padding=" << c.horizontal_padding << "\n\n"

         "# Gray/history/future context\n"
         "# (true,false)\n"
         "context_auto=" << (c.context_auto ? "true" : "false") << "\n"
         "# (0-100; used when context_auto=false)\n"
         "context_before=" << c.context_before << "\n"
         "# (0-100; used when context_auto=false)\n"
         "context_after=" << c.context_after << "\n"
         "# (0-500; 0 = terminal-height limit only)\n"
         "context_max_lines=" << c.context_max_lines << "\n"
         "# (0-12)\n"
         "context_edge_margin=" << c.context_edge_margin << "\n"
         "# (0-8)\n"
         "context_focus_gap=" << c.context_focus_gap << "\n"
         "# (0.05-1.0)\n"
         "context_alpha=" << c.context_alpha << "\n"
         "# (packed,spread)\n"
         "context_layout=" << c.context_layout << "\n"
         "# (true,false; legacy compatibility only)\n"
         "context_spread=" << (c.context_spread ? "true" : "false") << "\n"
         "# (true,false)\n"
         "show_previous=" << (c.show_previous ? "true" : "false") << "\n"
         "# (true,false)\n"
         "show_next=" << (c.show_next ? "true" : "false") << "\n"
         "# (1-6)\n"
         "line_spacing=" << c.line_spacing << "\n\n"

         "# Concurrent/background/duet vocals\n"
         "# (true,false)\n"
         "multilayer_lyrics=" << (c.multilayer_lyrics ? "true" : "false") << "\n"
         "# (true,false)\n"
         "multilayer_auto_fit=" << (c.multilayer_auto_fit ? "true" : "false") << "\n"
         "# (0-24; only used when multilayer_auto_fit=false)\n"
         "max_active_layers=" << c.max_active_layers << "\n"
         "# (0.05-0.95)\n"
         "layer_alpha=" << c.layer_alpha << "\n"
         "# (0.10-1.0)\n"
         "concurrent_alpha=" << c.concurrent_alpha << "\n"
         "# (0-6)\n"
         "active_layer_gap=" << c.active_layer_gap << "\n"
         "# (0-4)\n"
         "active_layer_spacing=" << c.active_layer_spacing << "\n\n"

         "# Instrumental / waiting animation\n"
         "# (true,false)\n"
         "waiting_animation=" << (c.waiting_animation ? "true" : "false") << "\n"
         "# (0.2-8.0 seconds)\n"
         "waiting_min_gap=" << c.waiting_min_gap << "\n"
         "# (0.25-3.0 seconds)\n"
         "waiting_dot_period=" << c.waiting_dot_period << "\n"
         "# (0-4 rows)\n"
         "waiting_bounce_rows=" << c.waiting_bounce_rows << "\n"
         "# (0.08-1.5 seconds)\n"
         "waiting_explode_seconds=" << c.waiting_explode_seconds << "\n"
         "# (2-40 columns)\n"
         "waiting_explode_columns=" << c.waiting_explode_columns << "\n\n"

         "# Normal line-change animation\n"
         "# (none,burst,wave,grow,swipe_left,swipe_right,slide_left,slide_right,slide_up,slide_down,dissolve,ripple,curtain)\n"
         "line_transition_style=" << c.line_transition_style << "\n"
         "# (0.08-1.5 seconds)\n"
         "line_transition_seconds=" << c.line_transition_seconds << "\n"
         "# (2-80 columns)\n"
         "line_transition_columns=" << c.line_transition_columns << "\n"
         "# (0-10 rows)\n"
         "line_transition_rows=" << c.line_transition_rows << "\n"
         "# (4-64 particles)\n"
         "line_transition_particles=" << c.line_transition_particles << "\n"
         "# (linear,smoothstep,smootherstep,ease_out_cubic,ease_in_out_cubic,ease_out_quint)\n"
         "line_transition_easing=" << c.line_transition_easing << "\n"
         "# (0.0-12.0 terminal cells; 0 = hard edge)\n"
         "transition_soft_edge_cells=" << c.transition_soft_edge_cells << "\n"
         "# (true,false)\n"
         "transition_motion_blur=" << (c.transition_motion_blur ? "true" : "false") << "\n"
         "# (0.0-1.0)\n"
         "transition_motion_blur_strength=" << c.transition_motion_blur_strength << "\n"
         "# (true,false; only slide_up/slide_down: morph inactive gray text into the large active lyric)\n"
         "vertical_slide_morph=" << (c.vertical_slide_morph ? "true" : "false") << "\n"
         "# (0.15-0.95; starting size of the large lyric during the vertical morph)\n"
         "vertical_slide_start_scale=" << c.vertical_slide_start_scale << "\n"
         "# (0.05-1.0; brightness of the small inactive text at the start of the morph)\n"
         "vertical_slide_source_alpha=" << c.vertical_slide_source_alpha << "\n"
         "# (0-8 rows; extra starting gap from the focused block)\n"
         "vertical_slide_source_gap=" << c.vertical_slide_source_gap << "\n\n"

         "# Role-specific RGB lyric colours\n"
         "# (0-255)\nfocus_r=" << c.focus_r << "\n# (0-255)\nfocus_g=" << c.focus_g << "\n# (0-255)\nfocus_b=" << c.focus_b << "\n"
         "# (0-255)\ncontext_r=" << c.context_r << "\n# (0-255)\ncontext_g=" << c.context_g << "\n# (0-255)\ncontext_b=" << c.context_b << "\n"
         "# (0-255)\nconcurrent_r=" << c.concurrent_r << "\n# (0-255)\nconcurrent_g=" << c.concurrent_g << "\n# (0-255)\nconcurrent_b=" << c.concurrent_b << "\n"
         "# (0-255)\nbackground_vocal_r=" << c.background_vocal_r << "\n# (0-255)\nbackground_vocal_g=" << c.background_vocal_g << "\n# (0-255)\nbackground_vocal_b=" << c.background_vocal_b << "\n"
         "# (0-255)\nwaiting_r=" << c.waiting_r << "\n# (0-255)\nwaiting_g=" << c.waiting_g << "\n# (0-255)\nwaiting_b=" << c.waiting_b << "\n"
         "# (0-255)\ntransition_r=" << c.transition_r << "\n# (0-255)\ntransition_g=" << c.transition_g << "\n# (0-255)\ntransition_b=" << c.transition_b << "\n"
         "# (0-255)\nstatus_r=" << c.status_r << "\n# (0-255)\nstatus_g=" << c.status_g << "\n# (0-255)\nstatus_b=" << c.status_b << "\n\n"

         "# Playback synchronization\n"
         "# (-3000..3000 milliseconds; positive = lyrics earlier)\n"
         "sync_offset_ms=" << c.sync_offset_ms << "\n"
         "# (30-1000 milliseconds; 50 recommended for pause/resume accuracy)\n"
         "sync_poll_ms=" << c.sync_poll_ms << "\n"
         "# (0-80 milliseconds)\n"
         "sync_deadzone_ms=" << c.sync_deadzone_ms << "\n"
         "# (100-2000 milliseconds)\n"
         "sync_seek_threshold_ms=" << c.sync_seek_threshold_ms << "\n"
         "# (10-1000 milliseconds)\n"
         "sync_max_rtt_ms=" << c.sync_max_rtt_ms << "\n"
         "# (0.10-1.0)\n"
         "sync_correction=" << c.sync_correction << "\n"
         "# (response,midpoint; response is recommended for Cider)\n"
         "sync_sample_point=" << c.sync_sample_point << "\n"
         "# (true,false; snap the media clock when playing/paused/stopped changes)\n"
         "sync_resync_on_state_change=" << (c.sync_resync_on_state_change ? "true" : "false") << "\n"
         "# (30-500 milliseconds; temporary fast sampling after song changes)\n"
         "track_change_poll_ms=" << c.track_change_poll_ms << "\n"
         "# (0.2-5.0 seconds)\n"
         "track_change_sync_seconds=" << c.track_change_sync_seconds << "\n"
         "# (50-1000 milliseconds; retry cadence while new-song lyrics are loading)\n"
         "lyrics_change_retry_ms=" << c.lyrics_change_retry_ms << "\n"
         "# (200-5000 milliseconds; legacy compatibility)\n"
         "playback_poll_ms=" << c.playback_poll_ms << "\n"
         "# (700-10000 milliseconds; steady-state lyric refresh)\n"
         "lyrics_poll_ms=" << c.lyrics_poll_ms << "\n\n"

         "# Terminal / fallback behavior\n"
         "# (true,false)\n"
         "estimate_unsynced=" << (c.estimate_unsynced ? "true" : "false") << "\n"
         "# (true,false)\n"
         "alternate_screen=" << (c.alternate_screen ? "true" : "false") << "\n"
         "# (true,false; true preserves terminal acrylic/transparency)\n"
         "use_terminal_background=" << (c.use_terminal_background ? "true" : "false") << "\n"
         "# (0-255)\nbackground_r=" << c.background_r << "\n# (0-255)\nbackground_g=" << c.background_g << "\n# (0-255)\nbackground_b=" << c.background_b << "\n"
         "# (1-3; legacy compatibility, does not duplicate characters)\n"
         "text_scale=" << c.text_scale << "\n\n"

         "# Legacy color aliases (kept for old configs; role-specific colors above are used for rendering)\n"
         "# (0-255)\nprimary_r=" << c.primary_r << "\n# (0-255)\nprimary_g=" << c.primary_g << "\n# (0-255)\nprimary_b=" << c.primary_b << "\n"
         "# (0-255)\nsecondary_r=" << c.secondary_r << "\n# (0-255)\nsecondary_g=" << c.secondary_g << "\n# (0-255)\nsecondary_b=" << c.secondary_b << "\n";

    f.close();
#ifndef _WIN32
    chmod(path.string().c_str(), S_IRUSR | S_IWUSR);
#endif
}

Config load_config(const std::filesystem::path& path, bool create_if_missing = true) {
    Config c;
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (create_if_missing) save_config(c, path);
        return c;
    }
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = lower_ascii(trim(line.substr(0, eq)));
        std::string value = trim(line.substr(eq + 1));
        try {
            if (key == "apptoken") c.apptoken = value;
            else if (key == "auto_authorize") c.auto_authorize = parse_bool_text(value, c.auto_authorize);
            else if (key == "api_host") c.api_host = value;
            else if (key == "api_port") c.api_port = std::stoi(value);
            else if (key == "connect_timeout_ms") c.connect_timeout_ms = std::stoi(value);
            else if (key == "fps") c.fps = std::stoi(value);
            else if (key == "fade_seconds") c.fade_seconds = std::stod(value);
            else if (key == "letter_fade_seconds") c.letter_fade_seconds = std::stod(value);
            else if (key == "text_scale") c.text_scale = std::stoi(value);
            else if (key == "big_font") c.big_font = parse_bool_text(value, c.big_font);
            else if (key == "big_font_scale") c.big_font_scale = std::stoi(value);
            else if (key == "lock_focus_center") c.lock_focus_center = parse_bool_text(value, c.lock_focus_center);
            else if (key == "context_auto") c.context_auto = parse_bool_text(value, c.context_auto);
            else if (key == "context_before") c.context_before = std::stoi(value);
            else if (key == "context_after") c.context_after = std::stoi(value);
            else if (key == "context_max_lines") c.context_max_lines = std::stoi(value);
            else if (key == "context_edge_margin") c.context_edge_margin = std::stoi(value);
            else if (key == "context_focus_gap") c.context_focus_gap = std::stoi(value);
            else if (key == "context_alpha") c.context_alpha = std::stod(value);
            else if (key == "context_layout") c.context_layout = value;
            else if (key == "context_spread") c.context_spread = parse_bool_text(value, c.context_spread);
            else if (key == "focus_dim_alpha") c.focus_dim_alpha = std::stod(value);
            else if (key == "layer_alpha") c.layer_alpha = std::stod(value);
            else if (key == "concurrent_alpha") c.concurrent_alpha = std::stod(value);
            else if (key == "multilayer_lyrics") c.multilayer_lyrics = parse_bool_text(value, c.multilayer_lyrics);
            else if (key == "multilayer_auto_fit") c.multilayer_auto_fit = parse_bool_text(value, c.multilayer_auto_fit);
            else if (key == "max_active_layers") c.max_active_layers = std::stoi(value);
            else if (key == "active_layer_gap") c.active_layer_gap = std::stoi(value);
            else if (key == "active_layer_spacing") c.active_layer_spacing = std::stoi(value);
            else if (key == "synchronized_output") c.synchronized_output = parse_bool_text(value, c.synchronized_output);
            else if (key == "color_steps") c.color_steps = std::stoi(value);
            else if (key == "resize_poll_ms") c.resize_poll_ms = std::stoi(value);
            else if (key == "config_reload_ms") c.config_reload_ms = std::stoi(value);
            else if (key == "bold_text") c.bold_text = parse_bool_text(value, c.bold_text);
            else if (key == "waiting_animation") c.waiting_animation = parse_bool_text(value, c.waiting_animation);
            else if (key == "waiting_min_gap") c.waiting_min_gap = std::stod(value);
            else if (key == "waiting_dot_period") c.waiting_dot_period = std::stod(value);
            else if (key == "waiting_bounce_rows") c.waiting_bounce_rows = std::stoi(value);
            else if (key == "waiting_explode_seconds") c.waiting_explode_seconds = std::stod(value);
            else if (key == "waiting_explode_columns") c.waiting_explode_columns = std::stoi(value);
            else if (key == "line_transition_style") c.line_transition_style = value;
            else if (key == "line_transition_seconds") c.line_transition_seconds = std::stod(value);
            else if (key == "line_transition_columns") c.line_transition_columns = std::stoi(value);
            else if (key == "line_transition_rows") c.line_transition_rows = std::stoi(value);
            else if (key == "line_transition_particles") c.line_transition_particles = std::stoi(value);
            else if (key == "line_transition_easing") c.line_transition_easing = value;
            else if (key == "transition_soft_edge_cells") c.transition_soft_edge_cells = std::stod(value);
            else if (key == "transition_motion_blur") c.transition_motion_blur = parse_bool_text(value, c.transition_motion_blur);
            else if (key == "transition_motion_blur_strength") c.transition_motion_blur_strength = std::stod(value);
            else if (key == "vertical_slide_morph") c.vertical_slide_morph = parse_bool_text(value, c.vertical_slide_morph);
            else if (key == "vertical_slide_start_scale") c.vertical_slide_start_scale = std::stod(value);
            else if (key == "vertical_slide_source_alpha") c.vertical_slide_source_alpha = std::stod(value);
            else if (key == "vertical_slide_source_gap") c.vertical_slide_source_gap = std::stoi(value);
            else if (key == "sync_poll_ms") c.sync_poll_ms = std::stoi(value);
            else if (key == "sync_deadzone_ms") c.sync_deadzone_ms = std::stoi(value);
            else if (key == "sync_seek_threshold_ms") c.sync_seek_threshold_ms = std::stoi(value);
            else if (key == "sync_max_rtt_ms") c.sync_max_rtt_ms = std::stoi(value);
            else if (key == "sync_correction") c.sync_correction = std::stod(value);
            else if (key == "sync_sample_point") c.sync_sample_point = value;
            else if (key == "sync_resync_on_state_change") c.sync_resync_on_state_change = parse_bool_text(value, c.sync_resync_on_state_change);
            else if (key == "playback_poll_ms") c.playback_poll_ms = std::stoi(value);
            else if (key == "lyrics_poll_ms") c.lyrics_poll_ms = std::stoi(value);
            else if (key == "sync_offset_ms") c.sync_offset_ms = std::stoi(value);
            else if (key == "track_change_poll_ms") c.track_change_poll_ms = std::stoi(value);
            else if (key == "track_change_sync_seconds") c.track_change_sync_seconds = std::stod(value);
            else if (key == "lyrics_change_retry_ms") c.lyrics_change_retry_ms = std::stoi(value);
            else if (key == "letter_by_letter") c.letter_by_letter = parse_bool_text(value, c.letter_by_letter);
            else if (key == "estimate_unsynced") c.estimate_unsynced = parse_bool_text(value, c.estimate_unsynced);
            else if (key == "show_previous") c.show_previous = parse_bool_text(value, c.show_previous);
            else if (key == "show_next") c.show_next = parse_bool_text(value, c.show_next);
            else if (key == "line_spacing") c.line_spacing = std::stoi(value);
            else if (key == "horizontal_padding") c.horizontal_padding = std::stoi(value);
            else if (key == "alternate_screen") c.alternate_screen = parse_bool_text(value, c.alternate_screen);
            else if (key == "use_terminal_background") c.use_terminal_background = parse_bool_text(value, c.use_terminal_background);
            else if (key == "background_r") c.background_r = std::stoi(value);
            else if (key == "background_g") c.background_g = std::stoi(value);
            else if (key == "background_b") c.background_b = std::stoi(value);
            else if (key == "focus_r") c.focus_r = std::stoi(value);
            else if (key == "focus_g") c.focus_g = std::stoi(value);
            else if (key == "focus_b") c.focus_b = std::stoi(value);
            else if (key == "context_r") c.context_r = std::stoi(value);
            else if (key == "context_g") c.context_g = std::stoi(value);
            else if (key == "context_b") c.context_b = std::stoi(value);
            else if (key == "concurrent_r") c.concurrent_r = std::stoi(value);
            else if (key == "concurrent_g") c.concurrent_g = std::stoi(value);
            else if (key == "concurrent_b") c.concurrent_b = std::stoi(value);
            else if (key == "background_vocal_r") c.background_vocal_r = std::stoi(value);
            else if (key == "background_vocal_g") c.background_vocal_g = std::stoi(value);
            else if (key == "background_vocal_b") c.background_vocal_b = std::stoi(value);
            else if (key == "waiting_r") c.waiting_r = std::stoi(value);
            else if (key == "waiting_g") c.waiting_g = std::stoi(value);
            else if (key == "waiting_b") c.waiting_b = std::stoi(value);
            else if (key == "transition_r") c.transition_r = std::stoi(value);
            else if (key == "transition_g") c.transition_g = std::stoi(value);
            else if (key == "transition_b") c.transition_b = std::stoi(value);
            else if (key == "status_r") c.status_r = std::stoi(value);
            else if (key == "status_g") c.status_g = std::stoi(value);
            else if (key == "status_b") c.status_b = std::stoi(value);
            else if (key == "primary_r") c.primary_r = std::stoi(value);
            else if (key == "primary_g") c.primary_g = std::stoi(value);
            else if (key == "primary_b") c.primary_b = std::stoi(value);
            else if (key == "secondary_r") c.secondary_r = std::stoi(value);
            else if (key == "secondary_g") c.secondary_g = std::stoi(value);
            else if (key == "secondary_b") c.secondary_b = std::stoi(value);
        } catch (...) {
            // Ignore malformed individual values and keep defaults.
        }
    }
    clamp_config(c);
    return c;
}

struct ConfigStore {
    mutable std::mutex mutex;
    Config value;
    explicit ConfigStore(Config initial) : value(std::move(initial)) {}
    Config snapshot() const {
        std::lock_guard<std::mutex> lock(mutex);
        return value;
    }
    void update(const Config& next) {
        std::lock_guard<std::mutex> lock(mutex);
        value = next;
    }
};

void set_api_endpoint(const Config& c) {
    std::lock_guard<std::mutex> lock(g_api_mutex);
    g_api.host = c.api_host;
    g_api.port = c.api_port;
    g_api.timeout_ms = c.connect_timeout_ms;
}

// ------------------------------- Tiny JSON ---------------------------------
class Json {
public:
    using array = std::vector<Json>;
    using object = std::map<std::string, Json>;
    using value = std::variant<std::nullptr_t, bool, double, std::string, array, object>;

    Json() : v_(nullptr) {}
    explicit Json(std::nullptr_t) : v_(nullptr) {}
    explicit Json(bool b) : v_(b) {}
    explicit Json(double n) : v_(n) {}
    explicit Json(std::string s) : v_(std::move(s)) {}
    explicit Json(array a) : v_(std::move(a)) {}
    explicit Json(object o) : v_(std::move(o)) {}

    bool is_null() const { return std::holds_alternative<std::nullptr_t>(v_); }
    bool is_bool() const { return std::holds_alternative<bool>(v_); }
    bool is_number() const { return std::holds_alternative<double>(v_); }
    bool is_string() const { return std::holds_alternative<std::string>(v_); }
    bool is_array() const { return std::holds_alternative<array>(v_); }
    bool is_object() const { return std::holds_alternative<object>(v_); }

    bool boolean(bool fallback = false) const { return is_bool() ? std::get<bool>(v_) : fallback; }
    double number(double fallback = 0.0) const { return is_number() ? std::get<double>(v_) : fallback; }
    const std::string& string() const { static const std::string empty; return is_string() ? std::get<std::string>(v_) : empty; }
    const array& items() const { static const array empty; return is_array() ? std::get<array>(v_) : empty; }
    const object& fields() const { static const object empty; return is_object() ? std::get<object>(v_) : empty; }

    const Json* get(const std::string& key) const {
        if (!is_object()) return nullptr;
        const auto& o = std::get<object>(v_);
        auto it = o.find(key);
        return it == o.end() ? nullptr : &it->second;
    }

private:
    value v_;
};

void append_utf8(std::string& out, unsigned codepoint) {
    if (codepoint <= 0x7F) out.push_back(static_cast<char>(codepoint));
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

class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}
    Json parse() {
        skip_ws();
        Json v = parse_value();
        skip_ws();
        if (i_ != s_.size()) throw std::runtime_error("trailing JSON data");
        return v;
    }

private:
    const std::string& s_;
    size_t i_ = 0;

    void skip_ws() { while (i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_; }
    bool consume(char c) { skip_ws(); if (i_ < s_.size() && s_[i_] == c) { ++i_; return true; } return false; }
    char peek() { skip_ws(); return i_ < s_.size() ? s_[i_] : '\0'; }

    Json parse_value() {
        skip_ws();
        if (i_ >= s_.size()) throw std::runtime_error("unexpected end of JSON");
        char c = s_[i_];
        if (c == '{') return parse_object();
        if (c == '[') return parse_array();
        if (c == '"') return Json(parse_string());
        if (c == 't') { expect("true"); return Json(true); }
        if (c == 'f') { expect("false"); return Json(false); }
        if (c == 'n') { expect("null"); return Json(nullptr); }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return Json(parse_number());
        throw std::runtime_error("bad JSON value");
    }

    void expect(const char* word) {
        size_t n = std::strlen(word);
        if (s_.compare(i_, n, word) != 0) throw std::runtime_error("bad JSON literal");
        i_ += n;
    }

    Json parse_object() {
        if (!consume('{')) throw std::runtime_error("expected {");
        Json::object o;
        skip_ws();
        if (consume('}')) return Json(std::move(o));
        for (;;) {
            if (peek() != '"') throw std::runtime_error("expected object key");
            std::string key = parse_string();
            if (!consume(':')) throw std::runtime_error("expected :");
            o.emplace(std::move(key), parse_value());
            if (consume('}')) break;
            if (!consume(',')) throw std::runtime_error("expected ,");
        }
        return Json(std::move(o));
    }

    Json parse_array() {
        if (!consume('[')) throw std::runtime_error("expected [");
        Json::array a;
        skip_ws();
        if (consume(']')) return Json(std::move(a));
        for (;;) {
            a.push_back(parse_value());
            if (consume(']')) break;
            if (!consume(',')) throw std::runtime_error("expected ,");
        }
        return Json(std::move(a));
    }

    static unsigned hex4(const std::string& s, size_t pos) {
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = s[pos + static_cast<size_t>(k)];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(10 + c - 'a');
            else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(10 + c - 'A');
            else throw std::runtime_error("bad unicode escape");
        }
        return v;
    }

    std::string parse_string() {
        if (!consume('"')) throw std::runtime_error("expected string");
        std::string out;
        while (i_ < s_.size()) {
            char c = s_[i_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (i_ >= s_.size()) throw std::runtime_error("bad escape");
                char e = s_[i_++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (i_ + 4 > s_.size()) throw std::runtime_error("short unicode escape");
                        unsigned cp = hex4(s_, i_); i_ += 4;
                        if (cp >= 0xD800 && cp <= 0xDBFF && i_ + 6 <= s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
                            unsigned low = hex4(s_, i_ + 2);
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                i_ += 6;
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                            }
                        }
                        append_utf8(out, cp);
                        break;
                    }
                    default: throw std::runtime_error("unknown escape");
                }
            } else {
                out.push_back(c);
            }
        }
        throw std::runtime_error("unterminated string");
    }

    double parse_number() {
        size_t start = i_;
        if (s_[i_] == '-') ++i_;
        while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
        if (i_ < s_.size() && s_[i_] == '.') { ++i_; while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_; }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
        }
        return std::stod(s_.substr(start, i_ - start));
    }
};

std::optional<Json> parse_json(const std::string& s) {
    try { return JsonParser(s).parse(); }
    catch (...) { return std::nullopt; }
}

std::string get_string(const Json* j, const std::string& key, const std::string& fallback = {}) {
    if (!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_string()) ? v->string() : fallback;
}

double get_number(const Json* j, const std::string& key, double fallback = 0.0) {
    if (!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_number()) ? v->number() : fallback;
}

bool get_bool(const Json* j, const std::string& key, bool fallback = false) {
    if (!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_bool()) ? v->boolean() : fallback;
}

// ------------------------------- HTTP --------------------------------------
#ifdef _WIN32
using socket_t = SOCKET;
constexpr socket_t kInvalidSocket = INVALID_SOCKET;
#else
using socket_t = int;
constexpr socket_t kInvalidSocket = -1;
#endif

void close_socket(socket_t s) {
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
}

class SocketRuntime {
public:
    SocketRuntime() {
#ifdef _WIN32
        WSADATA data{};
        ok_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
#else
        ok_ = true;
#endif
    }
    ~SocketRuntime() {
#ifdef _WIN32
        if (ok_) WSACleanup();
#endif
    }
    bool ok() const { return ok_; }
private:
    bool ok_ = false;
};

struct HttpResponse {
    int status = 0;
    std::map<std::string, std::string> headers;
    std::string body;
};

bool send_all(socket_t s, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
#ifdef _WIN32
        int n = send(s, data.data() + sent, static_cast<int>(data.size() - sent), 0);
#else
        ssize_t n = send(s, data.data() + sent, data.size() - sent, 0);
#endif
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

std::optional<std::string> decode_chunked(const std::string& in) {
    std::string out;
    size_t p = 0;
    while (p < in.size()) {
        size_t eol = in.find("\r\n", p);
        if (eol == std::string::npos) return std::nullopt;
        std::string size_text = in.substr(p, eol - p);
        size_t semi = size_text.find(';');
        if (semi != std::string::npos) size_text.resize(semi);
        unsigned long n = 0;
        try { n = std::stoul(size_text, nullptr, 16); }
        catch (...) { return std::nullopt; }
        p = eol + 2;
        if (n == 0) return out;
        if (p + n + 2 > in.size()) return std::nullopt;
        out.append(in, p, n);
        p += n;
        if (in.compare(p, 2, "\r\n") != 0) return std::nullopt;
        p += 2;
    }
    return std::nullopt;
}

std::string last_socket_error_text() {
#ifdef _WIN32
    const int code = WSAGetLastError();
    char* msg = nullptr;
    DWORD n = FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, static_cast<DWORD>(code), 0,
                             reinterpret_cast<LPSTR>(&msg), 0, nullptr);
    std::string out = "WSA " + std::to_string(code);
    if (n && msg) {
        std::string detail(msg, n);
        while (!detail.empty() && (detail.back() == '\r' || detail.back() == '\n' || detail.back() == ' ')) detail.pop_back();
        if (!detail.empty()) out += " (" + detail + ")";
    }
    if (msg) LocalFree(msg);
    return out;
#else
    return std::string(std::strerror(errno));
#endif
}

std::string endpoint_label() {
    const ApiEndpoint api = api_endpoint_snapshot();
    const bool needs_brackets = api.host.find(':') != std::string::npos &&
                                !(api.host.size() >= 2 && api.host.front() == '[' && api.host.back() == ']');
    return std::string("http://") + (needs_brackets ? "[" + api.host + "]" : api.host) + ":" + std::to_string(api.port);
}

std::optional<HttpResponse> http_request(const std::string& method,
                                         const std::string& path,
                                         const std::string& token = {},
                                         const std::string& body = {},
                                         int timeout_ms = -1) {
    g_http_error.clear();
    const ApiEndpoint api = api_endpoint_snapshot();
    if (timeout_ms < 0) timeout_ms = api.timeout_ms;

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    addrinfo* list = nullptr;
    const std::string port_text = std::to_string(api.port);
    int gai = getaddrinfo(api.host.c_str(), port_text.c_str(), &hints, &list);
    if (gai != 0 || !list) {
#ifdef _WIN32
        g_http_error = "Host resolution failed for " + api.host + " (getaddrinfo " + std::to_string(gai) + ")";
#else
        g_http_error = "Host resolution failed for " + api.host + ": " + std::string(gai_strerror(gai));
#endif
        return std::nullopt;
    }

    socket_t sock = kInvalidSocket;
    std::vector<std::string> attempts;
    for (addrinfo* ai = list; ai; ai = ai->ai_next) {
        socket_t candidate = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (candidate == kInvalidSocket) continue;

#ifdef _WIN32
        DWORD timeout = static_cast<DWORD>(timeout_ms);
        setsockopt(candidate, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
        setsockopt(candidate, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
#else
        timeval tv{};
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        setsockopt(candidate, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(candidate, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif

        char numeric[NI_MAXHOST]{};
        if (getnameinfo(ai->ai_addr, static_cast<socklen_t>(ai->ai_addrlen), numeric, sizeof(numeric),
                        nullptr, 0, NI_NUMERICHOST) != 0) {
            std::strncpy(numeric, "?", sizeof(numeric) - 1);
        }

        if (connect(candidate, ai->ai_addr, static_cast<socklen_t>(ai->ai_addrlen)) == 0) {
            sock = candidate;
            break;
        }
        attempts.push_back(std::string(numeric) + " -> " + last_socket_error_text());
        close_socket(candidate);
    }
    freeaddrinfo(list);

    if (sock == kInvalidSocket) {
        std::ostringstream e;
        e << "Could not connect to " << endpoint_label();
        if (!attempts.empty()) {
            e << " [";
            for (size_t i = 0; i < attempts.size(); ++i) {
                if (i) e << "; ";
                e << attempts[i];
            }
            e << ']';
        }
        g_http_error = e.str();
        return std::nullopt;
    }

    const bool host_needs_brackets = api.host.find(':') != std::string::npos &&
                                     !(api.host.size() >= 2 && api.host.front() == '[' && api.host.back() == ']');
    const std::string host_header = host_needs_brackets ? "[" + api.host + "]" : g_api.host;

    std::ostringstream req;
    req << method << ' ' << path << " HTTP/1.1\r\n"
        << "Host: " << host_header << ':' << g_api.port << "\r\n"
        << "Accept: application/json\r\n"
        << "Accept-Encoding: identity\r\n"
        << "Connection: close\r\n";
    if (!token.empty()) req << "apptoken: " << token << "\r\n";
    if (!body.empty() || method == "POST" || method == "PUT" || method == "PATCH") {
        req << "Content-Type: application/json\r\n"
            << "Content-Length: " << body.size() << "\r\n";
    }
    req << "\r\n" << body;

    if (!send_all(sock, req.str())) {
        g_http_error = "Connected, but failed while sending the HTTP request: " + last_socket_error_text();
        close_socket(sock);
        return std::nullopt;
    }

    std::string raw;
    char buf[8192];
    for (;;) {
#ifdef _WIN32
        int n = recv(sock, buf, static_cast<int>(sizeof(buf)), 0);
#else
        ssize_t n = recv(sock, buf, sizeof(buf), 0);
#endif
        if (n == 0) break;
        if (n < 0) {
            g_http_error = "Connected, but failed while receiving the HTTP response: " + last_socket_error_text();
            close_socket(sock);
            return std::nullopt;
        }
        raw.append(buf, static_cast<size_t>(n));
    }
    close_socket(sock);

    size_t split = raw.find("\r\n\r\n");
    if (split == std::string::npos) {
        g_http_error = "Cider accepted the connection but returned an invalid HTTP response";
        return std::nullopt;
    }
    std::string head = raw.substr(0, split);
    std::string payload = raw.substr(split + 4);

    std::istringstream hs(head);
    std::string status_line;
    std::getline(hs, status_line);
    if (!status_line.empty() && status_line.back() == '\r') status_line.pop_back();
    std::istringstream sl(status_line);
    std::string http_ver;
    HttpResponse response;
    sl >> http_ver >> response.status;
    if (response.status == 0) {
        g_http_error = "Cider returned an HTTP response with no valid status code";
        return std::nullopt;
    }

    std::string line;
    while (std::getline(hs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        response.headers[lower_ascii(trim(line.substr(0, colon)))] = trim(line.substr(colon + 1));
    }

    auto te = response.headers.find("transfer-encoding");
    if (te != response.headers.end() && lower_ascii(te->second).find("chunked") != std::string::npos) {
        auto decoded = decode_chunked(payload);
        if (!decoded) {
            g_http_error = "Cider returned malformed chunked HTTP data";
            return std::nullopt;
        }
        response.body = std::move(*decoded);
    } else {
        response.body = std::move(payload);
    }
    return response;
}

std::string api_error_message(const HttpResponse& r) {
    auto j = parse_json(r.body);
    if (!j) return "HTTP " + std::to_string(r.status);
    const Json* e = j->get("error");
    if (!e || !e->is_object()) return "HTTP " + std::to_string(r.status);
    std::string code = get_string(e, "code");
    std::string message = get_string(e, "message");
    if (!code.empty() && !message.empty()) return code + ": " + message;
    return !message.empty() ? message : (!code.empty() ? code : "HTTP " + std::to_string(r.status));
}

// ----------------------------- Cider models --------------------------------
struct WordTiming {
    double start = 0.0;
    double end = 0.0;
    std::string text;
};

struct TimedGlyph {
    std::string text;
    double onset = 0.0;
};

struct LyricLine {
    double start = 0.0;
    double end = 0.0;
    std::string text;
    bool empty = false;
    bool is_duet = false;
    bool is_background = false;
    std::string song_part;
    std::vector<WordTiming> words;
    std::vector<TimedGlyph> glyphs; // render cache built after timing normalization
};

struct Lyrics {
    std::string id;
    std::string provider;
    std::string timing_type;
    std::vector<LyricLine> lines;
};

struct Playback {
    std::string state = "stopped";
    std::string track_id;
    std::string name;
    std::string artist;
    double current = 0.0;
    double duration = 0.0;
    double rate = 1.0;
};

std::optional<double> number_from_any(const Json* obj, const std::vector<std::string>& keys) {
    if (!obj) return std::nullopt;
    for (const auto& key : keys) {
        const Json* v = obj->get(key);
        if (v && v->is_number()) return v->number();
    }
    return std::nullopt;
}

std::string string_from_any(const Json* obj, const std::vector<std::string>& keys) {
    if (!obj) return {};
    for (const auto& key : keys) {
        const Json* v = obj->get(key);
        if (v && v->is_string()) return v->string();
    }
    return {};
}

std::optional<Lyrics> parse_lyrics_payload(const std::string& body) {
    auto root = parse_json(body);
    if (!root) return std::nullopt;
    const Json* data = root->get("data");
    if (!data || !data->is_object()) return std::nullopt;

    Lyrics lyrics;
    lyrics.id = get_string(data, "id");
    const Json* source = data->get("source");
    lyrics.provider = get_string(source, "provider");
    lyrics.timing_type = get_string(source, "timingType", "None");

    const Json* lines = data->get("lines");
    if (!lines || !lines->is_array()) return lyrics;

    for (const Json& item : lines->items()) {
        if (!item.is_object()) continue;
        LyricLine line;
        line.start = get_number(&item, "start", 0.0);
        line.end = get_number(&item, "end", 0.0);
        line.text = get_string(&item, "text");
        line.empty = get_bool(&item, "empty", line.text.empty());
        line.is_duet = get_bool(&item, "isDuet", false);
        line.is_background = get_bool(&item, "isBackground", false);
        line.song_part = get_string(&item, "songPart");

        const Json* words = item.get("words");
        if (words && words->is_array()) {
            for (const Json& wi : words->items()) {
                if (!wi.is_object()) continue;
                WordTiming w;
                w.text = string_from_any(&wi, {"text", "word", "value"});
                auto s = number_from_any(&wi, {"start", "startTime", "begin"});
                auto e = number_from_any(&wi, {"end", "endTime", "finish"});
                if (s) w.start = *s;
                if (e) w.end = *e;
                if (!w.text.empty() && s) line.words.push_back(std::move(w));
            }
        }
        lyrics.lines.push_back(std::move(line));
    }
    return lyrics;
}

void normalize_line_timings(Lyrics& lyrics, double duration, bool estimate_unsynced) {
    if (lyrics.lines.empty()) return;

    // Fill missing line ends from the following start.
    for (size_t i = 0; i < lyrics.lines.size(); ++i) {
        auto& line = lyrics.lines[i];
        if (line.end <= line.start) {
            for (size_t j = i + 1; j < lyrics.lines.size(); ++j) {
                if (lyrics.lines[j].start > line.start) { line.end = lyrics.lines[j].start; break; }
            }
            if (line.end <= line.start && duration > line.start) line.end = duration;
        }

        // Fill missing word ends from the next word or line end.
        for (size_t w = 0; w < line.words.size(); ++w) {
            if (line.words[w].end <= line.words[w].start) {
                if (w + 1 < line.words.size() && line.words[w + 1].start > line.words[w].start)
                    line.words[w].end = line.words[w + 1].start;
                else if (line.end > line.words[w].start)
                    line.words[w].end = line.end;
                else
                    line.words[w].end = line.words[w].start + 0.25;
            }
        }
    }

    // Unsynchronised lyrics: estimate line windows so the fallback is still line-by-line.
    bool has_real_timing = false;
    for (const auto& line : lyrics.lines) if (line.start > 0.001 || line.end > 0.001) { has_real_timing = true; break; }
    if (estimate_unsynced && !has_real_timing && duration > 1.0) {
        std::vector<size_t> visible;
        for (size_t i = 0; i < lyrics.lines.size(); ++i)
            if (!lyrics.lines[i].empty && !trim(lyrics.lines[i].text).empty()) visible.push_back(i);
        if (!visible.empty()) {
            const double start = std::min(4.0, duration * 0.04);
            const double usable = std::max(1.0, duration - start - std::min(4.0, duration * 0.03));
            const double slot = usable / static_cast<double>(visible.size());
            for (size_t n = 0; n < visible.size(); ++n) {
                auto& line = lyrics.lines[visible[n]];
                line.start = start + slot * static_cast<double>(n);
                line.end = start + slot * static_cast<double>(n + 1);
            }
        }
    }
}

std::optional<Playback> fetch_playback(const std::string& token) {
    auto r = http_request("GET", "/api/v2/playback", token);
    if (!r || r->status != 200) return std::nullopt;
    auto root = parse_json(r->body);
    if (!root) return std::nullopt;
    const Json* data = root->get("data");
    if (!data) return std::nullopt;
    Playback p;
    p.state = get_string(data, "state", "stopped");
    p.rate = get_number(data, "rate", 1.0);
    const Json* now_playing = data->get("nowPlaying");
    p.track_id = get_string(now_playing, "id");
    p.name = get_string(now_playing, "name");
    p.artist = get_string(now_playing, "artistName");
    const Json* time = data->get("time");
    p.current = get_number(time, "currentTime", 0.0);
    p.duration = get_number(time, "duration", 0.0);
    return p;
}

enum class LyricsStatus { Ok, NoTrackOrLyrics, Unauthorized, Error };
struct LyricsFetch { LyricsStatus status = LyricsStatus::Error; std::optional<Lyrics> lyrics; std::string message; };

LyricsFetch fetch_lyrics(const std::string& token) {
    auto r = http_request("GET", "/api/v2/lyrics/current?words=true", token, {}, 6000);
    if (!r) return {LyricsStatus::Error, std::nullopt, "Cider connection failed"};
    if (r->status == 200) {
        auto lyrics = parse_lyrics_payload(r->body);
        if (!lyrics) return {LyricsStatus::Error, std::nullopt, "Could not parse Cider lyrics response"};
        return {LyricsStatus::Ok, std::move(lyrics), {}};
    }
    if (r->status == 404 || r->status == 504) return {LyricsStatus::NoTrackOrLyrics, std::nullopt, api_error_message(*r)};
    if (r->status == 403) return {LyricsStatus::Unauthorized, std::nullopt, api_error_message(*r)};
    return {LyricsStatus::Error, std::nullopt, api_error_message(*r)};
}

// --------------------------- Auth / persistence -----------------------------
bool token_has_required_access(const std::string& token) {
    auto playback = http_request("GET", "/api/v2/playback/state", token);
    if (!playback || playback->status != 200) return false;

    // A 404/504 from lyrics/current still proves the token has lyrics scope;
    // it simply means there is no current lyric payload to return.
    auto lyrics = http_request("GET", "/api/v2/lyrics/current?words=false", token, {}, 6000);
    if (!lyrics) return false;
    return lyrics->status == 200 || lyrics->status == 404 || lyrics->status == 504;
}

std::optional<std::string> request_token() {
    std::cerr << "Cider needs permission for playback position + lyrics.\n"
                 "Approve the request in Cider...\n";
    const std::string body = R"({"app_name":"Cider Terminal Lyrics","scopes":["playback","lyrics"]})";
    auto r = http_request("POST", "/api/v2/auth/request", {}, body, 130000);
    if (!r) { std::cerr << "Could not reach Cider during authorization.\n"; return std::nullopt; }
    if (r->status != 200) { std::cerr << "Authorization failed: " << api_error_message(*r) << "\n"; return std::nullopt; }
    auto root = parse_json(r->body);
    if (!root) { std::cerr << "Authorization returned invalid JSON.\n"; return std::nullopt; }
    const Json* data = root->get("data");
    std::string token = get_string(data, "token");
    if (token.empty()) { std::cerr << "Authorization returned no token.\n"; return std::nullopt; }

    bool playback = false, lyrics = false;
    const Json* scopes = data ? data->get("scopes") : nullptr;
    if (scopes && scopes->is_array()) {
        for (const Json& scope : scopes->items()) if (scope.is_string()) {
            playback = playback || scope.string() == "playback";
            lyrics = lyrics || scope.string() == "lyrics";
        }
        if (!playback || !lyrics) {
            std::cerr << "The approved token is missing playback or lyrics scope.\n";
            return std::nullopt;
        }
    }
    return token;
}

std::optional<std::string> ensure_token(Config& config, const std::filesystem::path& config_path) {
    if (!config.apptoken.empty()) {
        if (token_has_required_access(config.apptoken)) return config.apptoken;
        std::cerr << "The apptoken in the config file was rejected by Cider.\n"
                  << "Config: " << config_path.string() << "\n";
        if (!config.auto_authorize) return std::nullopt;
    } else if (!config.auto_authorize) {
        std::cerr << "No apptoken is configured. Add one to:\n" << config_path.string() << "\n";
        return std::nullopt;
    }

    auto requested = request_token();
    if (!requested) return std::nullopt;
    config.apptoken = *requested;
    save_config(config, config_path);
    std::cerr << "Saved the Cider apptoken to:\n" << config_path.string() << "\n";
    return requested;
}

// ------------------------------- Terminal ----------------------------------
struct TermSize {
    int cols = 80;
    int rows = 24;
    bool operator==(const TermSize& o) const { return cols == o.cols && rows == o.rows; }
    bool operator!=(const TermSize& o) const { return !(*this == o); }
};

#ifdef _WIN32
TermSize terminal_size_from_handle(HANDLE h, TermSize fallback = {}) {
    TermSize out = fallback;
    if (h == nullptr || h == INVALID_HANDLE_VALUE) return out;

    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (GetConsoleScreenBufferInfo(h, &info)) {
        // srWindow is the visible viewport. dwSize can include the scrollback buffer
        // in the classic Windows console and therefore is not suitable for layout.
        const int view_cols = static_cast<int>(info.srWindow.Right - info.srWindow.Left + 1);
        const int view_rows = static_cast<int>(info.srWindow.Bottom - info.srWindow.Top + 1);
        if (view_cols > 0) out.cols = view_cols;
        if (view_rows > 0) out.rows = view_rows;
    }
    out.cols = std::max(20, out.cols);
    out.rows = std::max(8, out.rows);
    return out;
}
#endif

TermSize terminal_size() {
    TermSize out;
#ifdef _WIN32
    // CONOUT$ is more reliable than a cached/stdout handle under Windows Terminal,
    // ConPTY and shells that temporarily wrap STDOUT. Fall back to STDOUT if opening
    // CONOUT$ is unavailable.
    static HANDLE conout = [] {
        return CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    }();
    if (conout != INVALID_HANDLE_VALUE)
        out = terminal_size_from_handle(conout, out);
    else
        out = terminal_size_from_handle(GetStdHandle(STD_OUTPUT_HANDLE), out);
#else
    // stdout is normally the tty. The fallbacks matter when stdout is wrapped by
    // a launcher while stderr/stdin remain attached to the actual terminal.
    winsize ws{};
    int fds[] = { STDOUT_FILENO, STDERR_FILENO, STDIN_FILENO };
    for (int fd : fds) {
        if (ioctl(fd, TIOCGWINSZ, &ws) == 0 && ws.ws_col && ws.ws_row) {
            out.cols = ws.ws_col;
            out.rows = ws.ws_row;
            break;
        }
    }
    out.cols = std::max(20, out.cols);
    out.rows = std::max(8, out.rows);
#endif
    return out;
}

class Terminal {
public:
    explicit Terminal(const Config& config)
        : alternate_screen_(config.alternate_screen),
          use_terminal_background_(config.use_terminal_background),
          background_r_(config.background_r), background_g_(config.background_g), background_b_(config.background_b) {
#ifdef _WIN32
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
        if (ansi_) {
            std::string init;
            if (alternate_screen_) init += "\x1b[?1049h";
            init += "\x1b[0m";
            if (use_terminal_background_) init += "\x1b[49m";
            else init += "\x1b[48;2;" + std::to_string(background_r_) + ';' +
                         std::to_string(background_g_) + ';' + std::to_string(background_b_) + 'm';
            init += "\x1b[?25l\x1b[2J\x1b[H";
            std::cout.write(init.data(), static_cast<std::streamsize>(init.size()));
            std::cout.flush();
        }
    }
    ~Terminal() {
        if (ansi_) {
            std::string done = "\x1b[0m\x1b[?25h";
            if (alternate_screen_) done += "\x1b[?1049l";
            std::cout.write(done.data(), static_cast<std::streamsize>(done.size()));
            std::cout.flush();
        }
#ifdef _WIN32
        if (h_ != INVALID_HANDLE_VALUE && old_mode_) SetConsoleMode(h_, *old_mode_);
#endif
    }
    bool ansi() const { return ansi_; }

    void apply_config(const Config& config) {
        if (!ansi_) return;
        if (config.alternate_screen != alternate_screen_) {
            std::string seq;
            if (config.alternate_screen) seq += "\x1b[?1049h";
            else seq += "\x1b[?1049l";
            seq += "\x1b[2J\x1b[H\x1b[?25l";
            std::cout.write(seq.data(), static_cast<std::streamsize>(seq.size()));
            std::cout.flush();
            alternate_screen_ = config.alternate_screen;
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
    HANDLE h_ = INVALID_HANDLE_VALUE;
    std::optional<DWORD> old_mode_;
#endif
};

std::vector<std::string> utf8_units(const std::string& s) {
    std::vector<std::string> out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t n = 1;
        if ((c & 0xE0) == 0xC0) n = 2;
        else if ((c & 0xF0) == 0xE0) n = 3;
        else if ((c & 0xF8) == 0xF0) n = 4;
        if (i + n > s.size()) n = 1;
        out.push_back(s.substr(i, n));
        i += n;
    }
    return out;
}

uint32_t utf8_codepoint(const std::string& u) {
    if (u.empty()) return 0;
    const auto* p = reinterpret_cast<const unsigned char*>(u.data());
    if (p[0] < 0x80) return p[0];
    if ((p[0] & 0xE0) == 0xC0 && u.size() >= 2) return ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    if ((p[0] & 0xF0) == 0xE0 && u.size() >= 3) return ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    if ((p[0] & 0xF8) == 0xF0 && u.size() >= 4) return ((p[0] & 0x07) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F);
    return p[0];
}

bool cp_in(uint32_t cp, uint32_t a, uint32_t b) { return cp >= a && cp <= b; }

int unicode_cell_width(const std::string& u) {
    uint32_t cp = utf8_codepoint(u);
    if (cp == 0) return 0;
    if (cp < 32 || (cp >= 0x7f && cp < 0xa0)) return 0;
    if (cp_in(cp,0x0300,0x036F) || cp_in(cp,0x1AB0,0x1AFF) || cp_in(cp,0x1DC0,0x1DFF) ||
        cp_in(cp,0x20D0,0x20FF) || cp_in(cp,0xFE20,0xFE2F)) return 0;
    if (cp_in(cp,0x1100,0x115F) || cp == 0x2329 || cp == 0x232A ||
        cp_in(cp,0x2E80,0xA4CF) || cp_in(cp,0xAC00,0xD7A3) || cp_in(cp,0xF900,0xFAFF) ||
        cp_in(cp,0xFE10,0xFE19) || cp_in(cp,0xFE30,0xFE6F) || cp_in(cp,0xFF00,0xFF60) ||
        cp_in(cp,0xFFE0,0xFFE6) || cp_in(cp,0x1F300,0x1FAFF) || cp_in(cp,0x20000,0x3FFFD)) return 2;
    return 1;
}

int text_cell_width(const std::string& s) {
    int width = 0;
    for (const auto& u : utf8_units(s)) width += std::max(0, unicode_cell_width(u));
    return width;
}

std::string utf8_clip_cells(const std::string& s, int max_cells) {
    if (max_cells <= 0) return {};
    std::string out;
    int used = 0;
    auto units = utf8_units(s);
    for (size_t i = 0; i < units.size(); ++i) {
        int w = std::max(0, unicode_cell_width(units[i]));
        if (used + w > max_cells) {
            if (max_cells >= 1 && used < max_cells) out += "…";
            break;
        }
        out += units[i];
        used += w;
    }
    return out;
}

size_t utf8_count(const std::string& s) { return utf8_units(s).size(); }

double smoothstep(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

double smootherstep(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * x * (x * (x * 6.0 - 15.0) + 10.0);
}

double transition_ease(double x, const std::string& mode) {
    x = std::clamp(x, 0.0, 1.0);
    if (mode == "linear") return x;
    if (mode == "smoothstep") return smoothstep(x);
    if (mode == "smootherstep") return smootherstep(x);
    if (mode == "ease_out_cubic") { const double q = 1.0 - x; return 1.0 - q*q*q; }
    if (mode == "ease_out_quint") { const double q = 1.0 - x; return 1.0 - q*q*q*q*q; }
    // ease_in_out_cubic
    return x < 0.5 ? 4.0*x*x*x : 1.0 - std::pow(-2.0*x + 2.0, 3.0) / 2.0;
}

struct CellStyle {
    int r = 0, g = 0, b = 0;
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
    Focus,
    Context,
    Concurrent,
    BackgroundVocal,
    Waiting,
    Transition,
    Status
};

std::array<int,3> role_color(ColorRole role, const Config& config) {
    switch (role) {
        case ColorRole::Focus: return {config.focus_r, config.focus_g, config.focus_b};
        case ColorRole::Context: return {config.context_r, config.context_g, config.context_b};
        case ColorRole::Concurrent: return {config.concurrent_r, config.concurrent_g, config.concurrent_b};
        case ColorRole::BackgroundVocal: return {config.background_vocal_r, config.background_vocal_g, config.background_vocal_b};
        case ColorRole::Waiting: return {config.waiting_r, config.waiting_g, config.waiting_b};
        case ColorRole::Transition: return {config.transition_r, config.transition_g, config.transition_b};
        case ColorRole::Status: return {config.status_r, config.status_g, config.status_b};
    }
    return {255,255,255};
}

CellStyle style_for_alpha(double alpha, ColorRole role, const Config& config) {
    alpha = std::clamp(alpha, 0.0, 1.0);
    const int steps = std::max(2, config.color_steps);
    alpha = std::round(alpha * (steps - 1)) / static_cast<double>(steps - 1);
    const auto rgb = role_color(role, config);
    CellStyle s;
    s.r = static_cast<int>(std::lround(rgb[0] * alpha));
    s.g = static_cast<int>(std::lround(rgb[1] * alpha));
    s.b = static_cast<int>(std::lround(rgb[2] * alpha));
    s.bold = config.bold_text && (role == ColorRole::Focus || role == ColorRole::Concurrent) && alpha > 0.72;
    return s;
}

class Screen {
public:
    Screen(int cols, int rows) : cols_(std::max(1, cols)), rows_(std::max(1, rows)), cells_(static_cast<size_t>(cols_) * rows_) {}
    int cols() const { return cols_; }
    int rows() const { return rows_; }
    const Cell& at(int row, int col) const { return cells_[index(row, col)]; }
    Cell& at(int row, int col) { return cells_[index(row, col)]; }

    int put(int row, int col, const std::string& glyph, const CellStyle& style) {
        if (row < 1 || row > rows_ || col < 1 || col > cols_ || glyph.empty()) return 0;
        int width = unicode_cell_width(glyph);
        if (width <= 0) {
            if (col > 1) at(row, col - 1).glyph += glyph;
            return 0;
        }
        width = std::min(width, 2);
        if (col + width - 1 > cols_) return 0;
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
    size_t index(int row, int col) const { return static_cast<size_t>(row - 1) * cols_ + static_cast<size_t>(col - 1); }
    int cols_ = 1, rows_ = 1;
    std::vector<Cell> cells_;
};

std::string ansi_style(const CellStyle& s, bool use_terminal_background, int bg_r, int bg_g, int bg_b) {
    std::ostringstream out;
    out << "\x1b[" << (s.bold ? "1" : "22")
        << ";38;2;" << s.r << ';' << s.g << ';' << s.b;
    if (use_terminal_background) out << ";49m";
    else out << ";48;2;" << bg_r << ';' << bg_g << ';' << bg_b << 'm';
    return out.str();
}

std::string ansi_blank_style(bool use_terminal_background, int bg_r, int bg_g, int bg_b) {
    if (use_terminal_background) return "\x1b[0m\x1b[49m";
    std::ostringstream out;
    out << "\x1b[0;48;2;" << bg_r << ';' << bg_g << ';' << bg_b << 'm';
    return out.str();
}

class DiffPresenter {
public:
    explicit DiffPresenter(const Config& config) { configure(config); }

    void configure(const Config& config) {
        const bool background_changed = use_terminal_background_ != config.use_terminal_background ||
            background_r_ != config.background_r || background_g_ != config.background_g ||
            background_b_ != config.background_b;
        sync_ = config.synchronized_output;
        use_terminal_background_ = config.use_terminal_background;
        background_r_ = config.background_r;
        background_g_ = config.background_g;
        background_b_ = config.background_b;
        if (background_changed) have_previous_ = false;
    }

    void invalidate() { have_previous_ = false; }

    void present(Screen current) {
        const bool resized = !have_previous_ || current.cols() != previous_.cols() || current.rows() != previous_.rows();
        if (resized) previous_ = Screen(current.cols(), current.rows());

        std::string payload;
        payload.reserve(static_cast<size_t>(current.cols() * 4));
        if (resized) {
            payload += ansi_blank_style(use_terminal_background_, background_r_, background_g_, background_b_);
            payload += "\x1b[2J";
        }
        bool changed_any = resized;

        for (int row = 1; row <= current.rows(); ++row) {
            int col = 1;
            while (col <= current.cols()) {
                while (col <= current.cols() && current.at(row, col) == previous_.at(row, col)) ++col;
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
                payload += "\x1b[" + std::to_string(row) + ';' + std::to_string(start) + 'H';
                bool have_style = false;
                bool blank_mode = false;
                CellStyle style{};
                int c = start;
                while (c <= end) {
                    const Cell& cell = current.at(row, c);
                    if (cell.continuation) { ++c; continue; }
                    if (cell.glyph == " ") {
                        if (!blank_mode) {
                            payload += ansi_blank_style(use_terminal_background_, background_r_, background_g_, background_b_);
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
                        payload += ansi_style(style, use_terminal_background_, background_r_, background_g_, background_b_);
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

void draw_centered_row(Screen& screen, int row, const std::string& text, double alpha,
                       ColorRole role, const Config& config) {
    if (row < 1 || row > screen.rows() || alpha < 0.008 || text.empty()) return;
    const int usable = std::max(1, screen.cols() - config.horizontal_padding * 2);
    std::string clipped = utf8_clip_cells(text, usable);
    int width = text_cell_width(clipped);
    int col = std::max(1, (screen.cols() - width) / 2 + 1);
    const CellStyle style = style_for_alpha(alpha, role, config);
    for (const auto& unit : utf8_units(clipped)) {
        int w = unicode_cell_width(unit);
        if (w <= 0) { screen.put(row, col, unit, style); continue; }
        if (unit != " ") screen.put(row, col, unit, style);
        col += w;
    }
}

bool visible_line(const LyricLine& line) {
    return !line.empty && !trim(line.text).empty();
}

bool line_active(const LyricLine& line, double t) {
    if (!visible_line(line)) return false;
    if (line.end > line.start) return t >= line.start && t < line.end;
    return t >= line.start;
}

std::vector<int> active_line_indices(const Lyrics& lyrics, double t) {
    std::vector<int> out;
    for (size_t i = 0; i < lyrics.lines.size(); ++i)
        if (line_active(lyrics.lines[i], t)) out.push_back(static_cast<int>(i));
    return out;
}

int focus_line_index(const Lyrics& lyrics, double t) {
    auto active = active_line_indices(lyrics, t);
    if (active.empty()) return -1;
    int best = -1;
    for (int idx : active) {
        const auto& line = lyrics.lines[static_cast<size_t>(idx)];
        if (line.is_background) continue;
        if (best < 0 || line.start > lyrics.lines[static_cast<size_t>(best)].start + 1e-6) best = idx;
    }
    if (best >= 0) return best;
    for (int idx : active)
        if (best < 0 || lyrics.lines[static_cast<size_t>(idx)].start > lyrics.lines[static_cast<size_t>(best)].start) best = idx;
    return best;
}

int active_line_index(const Lyrics& lyrics, double t) { return focus_line_index(lyrics, t); }

std::vector<TimedGlyph> build_glyph_schedule(const LyricLine& line) {
    auto units = utf8_units(line.text);
    std::vector<size_t> offsets;
    offsets.reserve(units.size());
    size_t byte = 0;
    for (const auto& u : units) { offsets.push_back(byte); byte += u.size(); }

    std::vector<TimedGlyph> glyphs;
    glyphs.reserve(units.size());
    for (const auto& u : units) glyphs.push_back({u, line.start});
    if (line.words.empty() || units.empty()) return glyphs;

    bool any = false;
    size_t search_pos = 0;
    size_t previous_word_end = 0;
    double previous_end_time = line.start;
    for (const auto& word : line.words) {
        size_t pos = line.text.find(word.text, search_pos);
        if (pos == std::string::npos) continue;
        size_t end_pos = pos + word.text.size();
        any = true;

        for (size_t i = 0; i < offsets.size(); ++i) {
            if (offsets[i] >= previous_word_end && offsets[i] < pos)
                glyphs[i].onset = std::max(previous_end_time, word.start - 0.025);
        }

        std::vector<size_t> in_word;
        for (size_t i = 0; i < offsets.size(); ++i)
            if (offsets[i] >= pos && offsets[i] < end_pos) in_word.push_back(i);
        double duration = std::max(0.025, word.end - word.start);
        for (size_t n = 0; n < in_word.size(); ++n) {
            double f = (static_cast<double>(n) + 0.18) / std::max(1.0, static_cast<double>(in_word.size()));
            glyphs[in_word[n]].onset = word.start + duration * std::clamp(f, 0.0, 0.96);
        }
        previous_word_end = end_pos;
        previous_end_time = std::max(word.start, word.end);
        search_pos = end_pos;
    }

    if (!any) return {};
    for (size_t i = 0; i < offsets.size(); ++i)
        if (offsets[i] >= previous_word_end) glyphs[i].onset = previous_end_time;
    return glyphs;
}

double glyph_focus_alpha(const LyricLine& line, const TimedGlyph& glyph, double t,
                         const Config& config) {
    // Never fade a newly focused line up from black. Unsung text is immediately
    // visible at focus_dim_alpha, then smoothly brightens toward white. This also
    // prevents the whole display from appearing to blink off between lines.
    if (!config.letter_by_letter || line.words.empty()) {
        double intro = smoothstep((t - line.start) / std::max(0.04, config.fade_seconds));
        return config.focus_dim_alpha + (1.0 - config.focus_dim_alpha) * intro;
    }
    double p = smoothstep((t - glyph.onset) / config.letter_fade_seconds);
    return config.focus_dim_alpha + (1.0 - config.focus_dim_alpha) * p;
}

double line_transition_progress(const LyricLine& line, double t, const Config& config);

void draw_progressive_normal_row(Screen& screen, int row, const LyricLine& line, double t,
                                 double base_alpha, double high_alpha, ColorRole role,
                                 const Config& config) {
    if (row < 1 || row > screen.rows() || line.text.empty()) return;
    std::vector<TimedGlyph> temporary;
    const std::vector<TimedGlyph>* schedule_ptr = &line.glyphs;
    if (schedule_ptr->empty()) { temporary = build_glyph_schedule(line); schedule_ptr = &temporary; }
    const auto& schedule = *schedule_ptr;
    if (schedule.empty()) {
        draw_centered_row(screen, row, line.text, high_alpha, role, config);
        return;
    }

    const double tr = line_transition_progress(line, t, config);
    double row_shift = 0.0;
    double col_shift = 0.0;
    const double remaining = 1.0 - tr;
    if (config.line_transition_style == "slide_up") row_shift = (config.line_transition_rows + 2) * remaining;
    else if (config.line_transition_style == "slide_down") row_shift = -(config.line_transition_rows + 2) * remaining;
    else if (config.line_transition_style == "slide_left") col_shift = (config.line_transition_columns + 6) * remaining;
    else if (config.line_transition_style == "slide_right") col_shift = -(config.line_transition_columns + 6) * remaining;

    const int usable = std::max(1, screen.cols() - config.horizontal_padding * 2);
    int width = 0;
    size_t visible_count = 0;
    for (const auto& g : schedule) {
        int w = std::max(0, unicode_cell_width(g.text));
        if (width + w > usable) break;
        width += w;
        ++visible_count;
    }
    const int final_start_col = std::max(1, (screen.cols() - width) / 2 + 1);
    int final_col = final_start_col;
    for (size_t gi = 0; gi < visible_count; ++gi) {
        const auto& g = schedule[gi];
        int w = unicode_cell_width(g.text);
        if (w <= 0) { continue; }
        double p = (!config.letter_by_letter || line.words.empty()) ?
            smoothstep((t - line.start) / std::max(0.04, config.fade_seconds)) :
            smoothstep((t - g.onset) / config.letter_fade_seconds);
        double a = base_alpha + (high_alpha - base_alpha) * p;
        const double q = visible_count <= 1 ? 0.5 : static_cast<double>(gi) / (visible_count - 1);
        const auto& ts = config.line_transition_style;
        double reveal_alpha = 1.0;
        if (tr < 0.999) {
            const double soft_q = std::max(0.005, config.transition_soft_edge_cells / std::max(1.0, static_cast<double>(visible_count)));
            auto soft_inside = [&](double inside) { return smoothstep((inside + soft_q) / soft_q); };
            if (ts == "swipe_left") reveal_alpha = soft_inside(tr - q);
            else if (ts == "swipe_right") reveal_alpha = soft_inside(q - (1.0 - tr));
            else if (ts == "grow" || ts == "curtain") reveal_alpha = soft_inside(tr - std::abs(q - 0.5) * 2.0);
            else if (ts == "dissolve") {
                std::uint32_t h = static_cast<std::uint32_t>((gi + 1) * 2654435761u);
                h ^= h >> 15;
                const double threshold = (h & 0xffffu) / 65535.0;
                reveal_alpha = smoothstep((tr - threshold + 0.10) / 0.10);
            } else if (ts == "ripple") {
                reveal_alpha = soft_inside(std::min(1.0, tr * 1.18) - std::abs(q - 0.5) * 2.0);
            }
        }

        if (reveal_alpha > 0.008 && g.text != " ") {
            const double tx = final_col + col_shift;
            const double ty = row + row_shift;
            const bool sliding = ts == "slide_left" || ts == "slide_right" || ts == "slide_up" || ts == "slide_down";
            if (!sliding || !config.transition_motion_blur) {
                const int rr = static_cast<int>(std::lround(ty));
                const int cc = static_cast<int>(std::lround(tx));
                if (rr >= 1 && rr <= screen.rows() && cc >= 1 && cc <= screen.cols())
                    screen.put(rr, cc, g.text, style_for_alpha(a * reveal_alpha, role, config));
            } else {
                const int x0 = static_cast<int>(std::floor(tx));
                const int y0 = static_cast<int>(std::floor(ty));
                const double fx = tx - x0, fy = ty - y0;
                const double blur = config.transition_motion_blur_strength;
                struct Tap { int dx, dy; double w; };
                const Tap taps[] = {{0,0,(1-fx)*(1-fy)}, {1,0,fx*(1-fy)}, {0,1,(1-fx)*fy}, {1,1,fx*fy}};
                const int primary_dx = fx >= 0.5 ? 1 : 0;
                const int primary_dy = fy >= 0.5 ? 1 : 0;
                for (const auto& tap : taps) {
                    if (tap.w <= 0.001) continue;
                    double factor = blur * tap.w;
                    if (tap.dx == primary_dx && tap.dy == primary_dy) factor += 1.0 - blur;
                    const double weighted = a * reveal_alpha * std::clamp(factor, 0.0, 1.0);
                    const int rr = y0 + tap.dy, cc = x0 + tap.dx;
                    if (rr >= 1 && rr <= screen.rows() && cc >= 1 && cc <= screen.cols())
                        screen.put_brighter(rr, cc, g.text, style_for_alpha(weighted, role, config));
                }
            }
        }
        final_col += w;
    }
}

std::array<std::string, 5> block_pattern(char input) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(input)));
    switch (c) {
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
        case '!': return {"010","010","010","000","010"};
        case '?': return {"110","001","010","000","010"};
        case '-': return {"000","000","111","000","000"};
        case ':': return {"000","010","000","010","000"};
        case ';': return {"000","010","000","010","100"};
        case '/': return {"001","001","010","100","100"};
        case '&': return {"010","101","010","101","011"};
        case '(': return {"010","100","100","100","010"};
        case ')': return {"010","001","001","001","010"};
        default:  return {"000","000","000","000","000"};
    }
}

bool big_font_safe_glyph(const TimedGlyph& glyph) {
    if (glyph.text == " ") return true;
    if (glyph.text.size() != 1) return false;
    const unsigned char c = static_cast<unsigned char>(glyph.text[0]);
    return c < 128 && std::isalnum(c);
}

std::vector<TimedGlyph> sanitize_big_font_glyphs(const std::vector<TimedGlyph>& input) {
    std::vector<TimedGlyph> out;
    out.reserve(input.size());
    for (const auto& glyph : input) {
        if (glyph.text == " ") {
            if (!out.empty() && out.back().text != " ") out.push_back(glyph);
            continue;
        }
        if (big_font_safe_glyph(glyph)) out.push_back(glyph);
        // Punctuation, quotes, brackets, symbols and unsupported Unicode are
        // deliberately omitted from the oversized block font. They used to
        // fall through to a box-shaped fallback that looked like random O's.
    }
    while (!out.empty() && out.back().text == " ") out.pop_back();
    return out;
}

std::vector<std::vector<TimedGlyph>> wrap_glyphs(std::vector<TimedGlyph> glyphs,
                                                  size_t max_chars, size_t max_lines) {
    std::vector<std::vector<TimedGlyph>> lines;
    if (max_chars < 4) max_chars = 4;
    size_t start = 0;
    while (start < glyphs.size() && lines.size() < max_lines) {
        while (start < glyphs.size() && glyphs[start].text == " ") ++start;
        if (start >= glyphs.size()) break;
        size_t hard_end = std::min(glyphs.size(), start + max_chars);
        size_t end = hard_end;
        if (hard_end < glyphs.size()) {
            for (size_t i = hard_end; i > start + 1; --i) {
                if (glyphs[i - 1].text == " ") { end = i - 1; break; }
            }
            if (end == start) end = hard_end;
        }
        while (end > start && glyphs[end - 1].text == " ") --end;
        lines.emplace_back(glyphs.begin() + static_cast<std::ptrdiff_t>(start),
                           glyphs.begin() + static_cast<std::ptrdiff_t>(end));
        start = (end < hard_end && end < glyphs.size() && glyphs[end].text == " ") ? end + 1 : end;
        if (start == end && start < glyphs.size()) ++start;
    }
    return lines;
}

int block_line_width(const std::vector<TimedGlyph>& glyphs, int scale) {
    if (glyphs.empty()) return 0;
    return static_cast<int>(glyphs.size()) * (3 * scale + scale) - scale;
}

double line_transition_progress(const LyricLine& line, double t, const Config& config) {
    if (config.line_transition_style == "none" || line.start <= 0.0) return 1.0;
    const double elapsed = t - line.start;
    if (elapsed <= 0.0) return 0.0;
    return transition_ease(elapsed / std::max(0.02, config.line_transition_seconds), config.line_transition_easing);
}

double transition_cell_alpha(const std::string& style, double progress,
                             int row, int col, int top, int bottom, int left, int right,
                             double soft_edge_cells) {
    if (progress >= 0.999 || style == "none" || style == "burst" || style == "wave") return 1.0;
    const double w = std::max(1, right - left + 1);
    const double h = std::max(1, bottom - top + 1);
    const double nx = (col - left + 0.5) / w;
    const double ny = (row - top + 0.5) / h;
    const double soft_x = std::max(0.001, soft_edge_cells / w);
    const double soft_y = std::max(0.001, soft_edge_cells / h);
    auto edge_alpha = [](double signed_inside, double soft) {
        if (soft <= 0.001) return signed_inside >= 0.0 ? 1.0 : 0.0;
        return smoothstep((signed_inside + soft) / soft);
    };
    if (style == "swipe_left") return edge_alpha(progress - nx, soft_x);
    if (style == "swipe_right") return edge_alpha(nx - (1.0 - progress), soft_x);
    if (style == "grow") {
        const double d = std::max(std::abs(nx - 0.5) * 2.0, std::abs(ny - 0.5) * 2.0);
        return edge_alpha(progress - d, std::max(soft_x, soft_y));
    }
    if (style == "curtain") {
        const double d = std::abs(nx - 0.5) * 2.0;
        return edge_alpha(progress - d, soft_x * 2.0);
    }
    if (style == "dissolve") {
        std::uint32_t x = static_cast<std::uint32_t>(row * 73856093u) ^
                          static_cast<std::uint32_t>(col * 19349663u);
        x ^= x >> 13; x *= 1274126177u; x ^= x >> 16;
        const double threshold = (x & 0xffffu) / 65535.0;
        const double soft = std::max(0.04, std::min(0.30, soft_edge_cells * 0.04));
        return smoothstep((progress - threshold + soft) / soft);
    }
    if (style == "ripple") {
        const double dx = (nx - 0.5) * 1.55;
        const double dy = (ny - 0.5) * 2.0;
        const double distance = std::sqrt(dx * dx + dy * dy);
        return edge_alpha(progress * 1.25 - distance, std::max(soft_x, soft_y));
    }
    return 1.0;
}

int draw_big_focus(Screen& screen, int top, const LyricLine& line, double t, const Config& config) {
    std::vector<TimedGlyph> schedule = line.glyphs.empty() ? build_glyph_schedule(line) : line.glyphs;
    if (schedule.empty()) for (const auto& u : utf8_units(line.text)) schedule.push_back({u, line.start});
    schedule = sanitize_big_font_glyphs(schedule);
    if (schedule.empty()) return 0;

    const int scale = std::max(1, config.big_font_scale);
    const int cell_w = 4 * scale;
    const int usable = std::max(16, screen.cols() - config.horizontal_padding * 2);
    const size_t max_chars = static_cast<size_t>(std::max(4, usable / cell_w));
    const size_t max_lines = static_cast<size_t>(std::clamp((screen.rows() - 8) / (5 * scale + 1), 1, 3));
    auto wrapped = wrap_glyphs(std::move(schedule), max_chars, max_lines);
    if (wrapped.empty()) return 0;

    const int line_gap = 1;
    const int total_h = static_cast<int>(wrapped.size()) * (5 * scale) +
                        std::max(0, static_cast<int>(wrapped.size()) - 1) * line_gap;
    int max_width = 1;
    for (const auto& logical : wrapped) max_width = std::max(max_width, block_line_width(logical, scale));
    const int box_left = std::max(1, (screen.cols() - max_width) / 2 + 1);
    const int box_right = std::min(screen.cols(), box_left + max_width - 1);
    const int box_top = top;
    const int box_bottom = std::min(screen.rows(), top + total_h - 1);
    const double tr = line_transition_progress(line, t, config);
    const std::string& style_name = config.line_transition_style;

    // Slide styles use fractional terminal-cell motion. The renderer distributes a moving
    // block across neighbouring cells, which removes the harsh one-cell stepping that
    // terminals normally produce at 60 FPS.
    double slide_dx = 0.0, slide_dy = 0.0;
    double morph_scale = 1.0;
    const bool vertical_morph = config.vertical_slide_morph &&
        (style_name == "slide_up" || style_name == "slide_down") && tr < 0.999;
    const double box_center_x = (box_left + box_right) * 0.5;
    const double box_center_y = (box_top + box_bottom) * 0.5;
    if (tr < 0.999) {
        const double remaining = 1.0 - tr;
        if (vertical_morph) {
            const double inactive_center = style_name == "slide_up"
                ? static_cast<double>(box_bottom + config.context_focus_gap + config.vertical_slide_source_gap + 1)
                : static_cast<double>(box_top - config.context_focus_gap - config.vertical_slide_source_gap - 1);
            slide_dy = (inactive_center - box_center_y) * remaining;
            morph_scale = config.vertical_slide_start_scale +
                (1.0 - config.vertical_slide_start_scale) * tr;

            // Preserve the visual continuity of the gray inactive lyric: it starts at the
            // context-sized row, follows the same eased motion toward the focus anchor, and
            // fades out while the large block lyric expands/fades in over it.
            const double source_row = inactive_center + (box_center_y - inactive_center) * tr;
            const double source_fade = config.vertical_slide_source_alpha *
                (1.0 - smootherstep(std::clamp(tr / 0.72, 0.0, 1.0)));
            draw_centered_row(screen, static_cast<int>(std::lround(source_row)), line.text,
                              source_fade, ColorRole::Context, config);
        } else {
            if (style_name == "slide_up") slide_dy = (config.line_transition_rows + 4) * remaining;
            else if (style_name == "slide_down") slide_dy = -(config.line_transition_rows + 4) * remaining;
        }
        if (style_name == "slide_left") slide_dx = (config.line_transition_columns + 8) * remaining;
        else if (style_name == "slide_right") slide_dx = -(config.line_transition_columns + 8) * remaining;
    }

    int y = top;
    for (const auto& logical : wrapped) {
        const int width = block_line_width(logical, scale);
        const int left = std::max(1, (screen.cols() - width) / 2 + 1);
        for (size_t gi = 0; gi < logical.size(); ++gi) {
            const auto& g = logical[gi];
            char c = (g.text.size() == 1 && static_cast<unsigned char>(g.text[0]) < 128) ? g.text[0] : '?';
            auto pat = block_pattern(c);
            double alpha = glyph_focus_alpha(line, g, t, config);
            if (style_name == "grow" || style_name == "swipe_left" || style_name == "swipe_right" ||
                style_name == "slide_left" || style_name == "slide_right" ||
                style_name == "slide_up" || style_name == "slide_down" || style_name == "dissolve" ||
                style_name == "ripple" || style_name == "curtain") {
                // Keep the transition soft rather than suddenly popping the revealed pixels to full brightness.
                if (vertical_morph)
                    alpha *= 0.18 + 0.82 * smootherstep(tr);
                else
                    alpha *= 0.40 + 0.60 * std::clamp(tr * 1.35, 0.0, 1.0);
            }
            const int gx = left + static_cast<int>(gi) * cell_w;
            for (int py = 0; py < 5; ++py) {
                for (int sy = 0; sy < scale; ++sy) {
                    const int final_row = y + py * scale + sy;
                    for (int px = 0; px < 3; ++px) {
                        if (pat[static_cast<size_t>(py)][static_cast<size_t>(px)] != '1') continue;
                        for (int sx = 0; sx < scale; ++sx) {
                            const int final_col = gx + px * scale + sx;
                            const double mask_alpha = transition_cell_alpha(
                                style_name, tr, final_row, final_col, box_top, box_bottom,
                                box_left, box_right, config.transition_soft_edge_cells);
                            if (mask_alpha < 0.01) continue;

                            const double tx = box_center_x + (final_col - box_center_x) * morph_scale + slide_dx;
                            const double ty = box_center_y + (final_row - box_center_y) * morph_scale + slide_dy;
                            const bool sliding = style_name == "slide_left" || style_name == "slide_right" ||
                                                 style_name == "slide_up" || style_name == "slide_down";
                            if (!sliding || !config.transition_motion_blur) {
                                const int row = static_cast<int>(std::lround(ty));
                                const int col = static_cast<int>(std::lround(tx));
                                const CellStyle st = style_for_alpha(alpha * mask_alpha, ColorRole::Focus, config);
                                if (row >= 1 && row <= screen.rows() && col >= 1 && col <= screen.cols())
                                    screen.put(row, col, "█", st);
                            } else {
                                const int x0 = static_cast<int>(std::floor(tx));
                                const int y0 = static_cast<int>(std::floor(ty));
                                const double fx = tx - x0;
                                const double fy = ty - y0;
                                const double blur = config.transition_motion_blur_strength;
                                struct Tap { int dx, dy; double w; };
                                const Tap taps[] = {
                                    {0,0,(1.0-fx)*(1.0-fy)}, {1,0,fx*(1.0-fy)},
                                    {0,1,(1.0-fx)*fy},       {1,1,fx*fy}
                                };
                                const int primary_dx = fx >= 0.5 ? 1 : 0;
                                const int primary_dy = fy >= 0.5 ? 1 : 0;
                                for (const auto& tap : taps) {
                                    if (tap.w <= 0.001) continue;
                                    double factor = blur * tap.w;
                                    if (tap.dx == primary_dx && tap.dy == primary_dy) factor += 1.0 - blur;
                                    const double weighted = alpha * mask_alpha * std::clamp(factor, 0.0, 1.0);
                                    const CellStyle st = style_for_alpha(weighted, ColorRole::Focus, config);
                                    const int row = y0 + tap.dy, col = x0 + tap.dx;
                                    if (row >= 1 && row <= screen.rows() && col >= 1 && col <= screen.cols())
                                        screen.put_brighter(row, col, "█", st);
                                }
                            }
                        }
                    }
                }
            }
        }
        y += 5 * scale + line_gap;
    }
    return y - top - line_gap;
}

struct GapInfo {
    int previous = -1;
    int next = -1;
    double start = 0.0;
    double end = 0.0;
};

std::vector<int> primary_visible_indices(const Lyrics& lyrics) {
    std::vector<int> out;
    for (size_t i = 0; i < lyrics.lines.size(); ++i)
        if (visible_line(lyrics.lines[i]) && !lyrics.lines[i].is_background) out.push_back(static_cast<int>(i));
    if (out.empty()) {
        for (size_t i = 0; i < lyrics.lines.size(); ++i)
            if (visible_line(lyrics.lines[i])) out.push_back(static_cast<int>(i));
    }
    return out;
}

// Pick a stable focus even in the tiny provider timing gaps that commonly exist
// between consecutive lines. Long gaps are handled by the waiting animation, but
// short gaps should never clear the screen to black.
int display_focus_line_index(const Lyrics& lyrics, double t, double waiting_min_gap) {
    int active = focus_line_index(lyrics, t);
    if (active >= 0) return active;

    auto seq = primary_visible_indices(lyrics);
    if (seq.empty()) return -1;

    int previous = -1;
    int next = -1;
    for (int idx : seq) {
        const auto& line = lyrics.lines[static_cast<size_t>(idx)];
        if (line.start <= t) previous = idx;
        if (line.start > t) { next = idx; break; }
    }

    if (previous >= 0 && next >= 0) {
        const auto& a = lyrics.lines[static_cast<size_t>(previous)];
        const auto& b = lyrics.lines[static_cast<size_t>(next)];
        double gap_start = a.end > a.start ? a.end : a.start;
        double gap = b.start - gap_start;
        if (gap < waiting_min_gap) return previous;
        return -1;
    }
    if (previous >= 0) return previous;

    // Before the first lyric, keep it visible in gray if the lead-in is too short
    // to deserve the dedicated waiting animation.
    if (next >= 0 && lyrics.lines[static_cast<size_t>(next)].start < waiting_min_gap) return next;
    return -1;
}

std::optional<GapInfo> waiting_gap_at(const Lyrics& lyrics, double t, double min_gap) {
    if (!active_line_indices(lyrics, t).empty()) return std::nullopt;
    auto visible = primary_visible_indices(lyrics);
    if (visible.empty()) return std::nullopt;
    const auto& first = lyrics.lines[static_cast<size_t>(visible.front())];
    if (first.start >= min_gap && t >= 0.0 && t < first.start)
        return GapInfo{-1, visible.front(), 0.0, first.start};
    for (size_t n = 0; n + 1 < visible.size(); ++n) {
        int a = visible[n], b = visible[n + 1];
        double start = lyrics.lines[static_cast<size_t>(a)].end;
        double end = lyrics.lines[static_cast<size_t>(b)].start;
        if (end - start >= min_gap && t >= start && t < end)
            return GapInfo{a, b, start, end};
    }
    return std::nullopt;
}

std::optional<GapInfo> gap_before_line(const Lyrics& lyrics, int line_index, double min_gap) {
    if (line_index < 0 || static_cast<size_t>(line_index) >= lyrics.lines.size()) return std::nullopt;
    int previous = -1;
    for (int i = line_index - 1; i >= 0; --i) {
        if (visible_line(lyrics.lines[static_cast<size_t>(i)]) && !lyrics.lines[static_cast<size_t>(i)].is_background) {
            previous = i;
            break;
        }
    }
    double start = previous >= 0 ? lyrics.lines[static_cast<size_t>(previous)].end : 0.0;
    double end = lyrics.lines[static_cast<size_t>(line_index)].start;
    if (end - start >= min_gap) return GapInfo{previous, line_index, start, end};
    return std::nullopt;
}

void draw_point(Screen& screen, int row, int col, const std::string& glyph, double alpha,
                const Config& config, ColorRole role = ColorRole::Waiting) {
    if (row < 1 || row > screen.rows() || col < 1 || col > screen.cols() || alpha < 0.008) return;
    screen.put(row, col, glyph, style_for_alpha(alpha, role, config));
}

void draw_waiting_dots(Screen& screen, int center, double t, const GapInfo& gap, const Config& config) {
    constexpr double pi = 3.14159265358979323846;
    double elapsed = std::max(0.0, t - gap.start);
    double intro = smoothstep(elapsed / std::max(0.05, config.fade_seconds));
    double base_phase = elapsed / config.waiting_dot_period * (2.0 * pi);
    const int spacing = 6;
    const int center_col = screen.cols() / 2 + 1;
    for (int i = 0; i < 3; ++i) {
        double phase = base_phase - static_cast<double>(i) * 0.88;
        double wave = (std::sin(phase) + 1.0) * 0.5;
        double bounce = smootherstep(wave);
        int lift = static_cast<int>(std::lround(config.waiting_bounce_rows * bounce));
        int row = center - lift;
        int col = center_col + (i - 1) * spacing;
        std::string glyph = bounce > 0.72 ? "●" : (bounce > 0.30 ? "•" : "·");
        double alpha = intro * (0.30 + 0.70 * bounce);
        draw_point(screen, row, col, glyph, alpha, config, ColorRole::Waiting);
    }
}

void draw_wait_explosion(Screen& screen, int center, const Lyrics& lyrics, int line_index,
                         double t, const Config& config) {
    if (!config.waiting_animation) return;
    auto gap = gap_before_line(lyrics, line_index, config.waiting_min_gap);
    if (!gap) return;
    double elapsed = t - gap->end;
    if (elapsed < 0.0 || elapsed > config.waiting_explode_seconds) return;
    double p = std::clamp(elapsed / config.waiting_explode_seconds, 0.0, 1.0);
    double move = smootherstep(p);
    double alpha = 1.0 - smoothstep(p);
    int center_col = screen.cols() / 2 + 1;
    static const std::array<std::pair<int,int>, 9> dirs{{
        {-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1},{0,-2}
    }};
    for (size_t i = 0; i < dirs.size(); ++i) {
        auto [dx0, dy0] = dirs[i];
        int dx = static_cast<int>(std::lround(dx0 * config.waiting_explode_columns * move));
        int dy = static_cast<int>(std::lround(dy0 * (config.waiting_bounce_rows + 1) * 0.65 * move));
        std::string glyph = p < 0.30 ? "●" : (p < 0.67 ? "•" : "·");
        draw_point(screen, center + dy, center_col + dx, glyph,
                   alpha * (0.72 + 0.28 * ((i % 3) / 2.0)), config, ColorRole::Transition);
    }
}

void draw_line_transition(Screen& screen, int center_row, const LyricLine& line,
                          double t, const Config& config) {
    if ((config.line_transition_style != "burst" && config.line_transition_style != "wave") || line.start <= 0.0) return;
    const double elapsed = t - line.start;
    if (elapsed < 0.0 || elapsed > config.line_transition_seconds) return;
    const double p = std::clamp(elapsed / config.line_transition_seconds, 0.0, 1.0);
    const double move = smootherstep(p);
    const double alpha = 1.0 - smoothstep(p);
    const int center_col = screen.cols() / 2 + 1;

    if (config.line_transition_style == "wave") {
        const int half = std::max(2, config.line_transition_columns);
        const int points = std::max(4, config.line_transition_particles);
        constexpr double pi = 3.14159265358979323846;
        for (int i = 0; i < points; ++i) {
            const double q = points <= 1 ? 0.5 : static_cast<double>(i) / (points - 1);
            const double x = (q * 2.0 - 1.0) * half;
            const double y = std::sin(q * pi * 4.0 - p * pi * 2.0) * config.line_transition_rows * (1.0 - p);
            draw_point(screen, center_row + static_cast<int>(std::lround(y)),
                       center_col + static_cast<int>(std::lround(x)),
                       (i % 3 == 0 ? "*" : "."), alpha * (0.55 + 0.45 * std::sin(q * pi)),
                       config, ColorRole::Transition);
        }
        return;
    }

    // "burst": deterministic radial particles so the animation is stable frame-to-frame.
    constexpr double pi = 3.14159265358979323846;
    const int points = std::max(4, config.line_transition_particles);
    for (int i = 0; i < points; ++i) {
        const double angle = (2.0 * pi * i) / points + (i % 2 ? 0.17 : -0.09);
        const double radial = 0.35 + 0.65 * ((i % 5) / 4.0);
        const int dx = static_cast<int>(std::lround(std::cos(angle) * config.line_transition_columns * radial * move));
        const int dy = static_cast<int>(std::lround(std::sin(angle) * config.line_transition_rows * radial * move));
        const char* glyph = p < 0.28 ? "*" : (p < 0.68 ? "+" : ".");
        draw_point(screen, center_row + dy, center_col + dx, glyph,
                   alpha * (0.62 + 0.38 * radial), config, ColorRole::Transition);
    }
}


struct ContextPlan {
    int before = 0;
    int after = 0;
    int focus_top = 1;
};

struct VisualState {
    std::string lyrics_key;
    // Signed lane number: negative = above the big focus, positive = below it.
    // Keeping this mapping between frames stops overlapping vocals from swapping rows.
    std::map<int, int> active_lane_for_line;
};

struct ActiveLayerPlacement {
    int index = -1;
    int lane = 0;
    int row = 1;
};

std::string visual_lyrics_key(const Lyrics& lyrics) {
    std::ostringstream out;
    out << lyrics.id << '\x1f' << lyrics.provider << '\x1f' << lyrics.timing_type
        << '\x1f' << lyrics.lines.size();
    return out.str();
}

ContextPlan make_context_plan(int screen_rows, int focus_height,
                              int upper_extra_rows, int lower_extra_rows,
                              int available_before, int available_after,
                              const Config& config) {
    ContextPlan plan;
    available_before = config.show_previous ? std::max(0, available_before) : 0;
    available_after = config.show_next ? std::max(0, available_after) : 0;
    const int edge = std::max(0, config.context_edge_margin);
    const int step = std::max(1, config.line_spacing);
    const int usable_rows = std::max(1, screen_rows - edge * 2);
    focus_height = std::clamp(focus_height, 1, usable_rows);
    upper_extra_rows = std::max(0, upper_extra_rows);
    lower_extra_rows = std::max(0, lower_extra_rows);

    // Keep the large active lyric anchored to the viewport center. Context lines and
    // simultaneous vocals consume space around this anchor; they never move the anchor.
    int centered_top = std::max(1, (screen_rows - focus_height) / 2 + 1);
    centered_top = std::clamp(centered_top, edge + 1,
                              std::max(edge + 1, screen_rows - edge - focus_height + 1));
    plan.focus_top = centered_top;

    const int top_near = plan.focus_top - upper_extra_rows - config.context_focus_gap - 1;
    const int top_far = edge + 1;
    const int bottom_near = plan.focus_top + focus_height + lower_extra_rows + config.context_focus_gap;
    const int bottom_far = screen_rows - edge;

    auto side_capacity = [&](int near_row, int far_row) -> int {
        if (near_row < 1 || far_row < 1) return 0;
        int span = std::abs(near_row - far_row);
        if (config.context_layout == "spread") return span + 1;
        return span / step + 1;
    };

    int cap_before = top_near >= top_far ? side_capacity(top_near, top_far) : 0;
    int cap_after = bottom_near <= bottom_far ? side_capacity(bottom_near, bottom_far) : 0;

    if (config.context_auto) {
        plan.before = std::min(available_before, cap_before);
        plan.after = std::min(available_after, cap_after);
    } else {
        plan.before = std::min({config.context_before, available_before, cap_before});
        plan.after = std::min({config.context_after, available_after, cap_after});
    }

    if (config.context_max_lines > 0) {
        while (plan.before + plan.after > config.context_max_lines) {
            if (plan.before > plan.after && plan.before > 0) --plan.before;
            else if (plan.after > 0) --plan.after;
            else if (plan.before > 0) --plan.before;
            else break;
        }
    }
    return plan;
}

int spread_row_near_to_far(int ordinal, int count, int near_row, int far_row) {
    if (count <= 0) return near_row;
    if (count == 1) return (near_row + far_row) / 2;
    double f = static_cast<double>(ordinal - 1) / static_cast<double>(count - 1);
    return static_cast<int>(std::lround(near_row + (far_row - near_row) * f));
}

std::pair<std::vector<int>, std::vector<int>> context_candidates(
        const Lyrics& lyrics, int focus_idx, const std::set<int>& excluded) {
    std::vector<int> before, after;
    auto seq = primary_visible_indices(lyrics);
    auto it = std::find(seq.begin(), seq.end(), focus_idx);
    if (it == seq.end()) return {before, after};
    const int pos = static_cast<int>(std::distance(seq.begin(), it));
    for (int p = pos - 1; p >= 0; --p) {
        int idx = seq[static_cast<size_t>(p)];
        if (!excluded.count(idx)) before.push_back(idx); // nearest first
    }
    for (int p = pos + 1; p < static_cast<int>(seq.size()); ++p) {
        int idx = seq[static_cast<size_t>(p)];
        if (!excluded.count(idx)) after.push_back(idx); // nearest first
    }
    return {before, after};
}

std::vector<int> unique_active_layers(const Lyrics& lyrics, int focus_idx, double t) {
    std::vector<int> candidates;
    std::set<std::string> seen;
    for (int idx : active_line_indices(lyrics, t)) {
        if (idx == focus_idx) continue;
        const auto& line = lyrics.lines[static_cast<size_t>(idx)];
        // Providers occasionally duplicate an identical concurrent line. Treat that as one
        // vocal layer so two copies do not fight over rows or visibly flash.
        std::ostringstream key;
        key << line.text << '\x1f' << std::fixed << std::setprecision(3)
            << line.start << '\x1f' << line.end << '\x1f'
            << line.is_background << '\x1f' << line.is_duet;
        if (seen.insert(key.str()).second) candidates.push_back(idx);
    }
    return candidates;
}

std::vector<ActiveLayerPlacement> plan_active_layers(
        const Lyrics& lyrics, int focus_idx, double t,
        int focus_top, int focus_height, int screen_rows,
        const Config& config, VisualState& visual,
        int& upper_reserved_rows, int& lower_reserved_rows) {
    upper_reserved_rows = 0;
    lower_reserved_rows = 0;
    if (!config.multilayer_lyrics) {
        visual.active_lane_for_line.clear();
        return {};
    }

    const std::string key = visual_lyrics_key(lyrics);
    if (visual.lyrics_key != key) {
        visual.lyrics_key = key;
        visual.active_lane_for_line.clear();
    }

    auto candidates = unique_active_layers(lyrics, focus_idx, t);
    if (candidates.empty()) {
        visual.active_lane_for_line.clear();
        return {};
    }

    const int edge = std::max(0, config.context_edge_margin);
    const int gap = std::max(0, config.active_layer_gap);
    const int step = 1 + std::max(0, config.active_layer_spacing);
    const int first_above = focus_top - gap - 1;
    const int first_below = focus_top + focus_height + gap;
    const int top_capacity = first_above >= edge + 1
        ? 1 + (first_above - (edge + 1)) / step : 0;
    const int bottom_capacity = first_below <= screen_rows - edge
        ? 1 + ((screen_rows - edge) - first_below) / step : 0;
    const int physical_capacity = top_capacity + bottom_capacity;
    if (physical_capacity <= 0) {
        visual.active_lane_for_line.clear();
        return {};
    }

    // Stable priority: concurrent lead/duet lines before background ad-libs, then source order.
    std::stable_sort(candidates.begin(), candidates.end(), [&](int a, int b) {
        const auto& A = lyrics.lines[static_cast<size_t>(a)];
        const auto& B = lyrics.lines[static_cast<size_t>(b)];
        auto rank = [](const LyricLine& x) {
            if (!x.is_background && !x.is_duet) return 0;
            if (x.is_duet && !x.is_background) return 1;
            return 2;
        };
        if (rank(A) != rank(B)) return rank(A) < rank(B);
        if (std::abs(A.start - B.start) > 1e-6) return A.start < B.start;
        return a < b;
    });

    int visible_limit = physical_capacity;
    if (!config.multilayer_auto_fit && config.max_active_layers > 0)
        visible_limit = std::min(visible_limit, config.max_active_layers);
    if (static_cast<int>(candidates.size()) > visible_limit)
        candidates.resize(static_cast<size_t>(visible_limit));

    std::set<int> selected(candidates.begin(), candidates.end());
    for (auto it = visual.active_lane_for_line.begin(); it != visual.active_lane_for_line.end();) {
        const int lane = it->second;
        const bool valid_side = lane < 0 ? -lane <= top_capacity : lane <= bottom_capacity;
        if (!selected.count(it->first) || lane == 0 || !valid_side) it = visual.active_lane_for_line.erase(it);
        else ++it;
    }

    std::set<int> used;
    for (const auto& [idx, lane] : visual.active_lane_for_line) used.insert(lane);

    auto first_free = [&](int sign) -> int {
        const int cap = sign < 0 ? top_capacity : bottom_capacity;
        for (int n = 1; n <= cap; ++n) {
            int lane = sign * n;
            if (!used.count(lane)) return lane;
        }
        return 0;
    };

    for (int idx : candidates) {
        if (visual.active_lane_for_line.count(idx)) continue;
        const auto& line = lyrics.lines[static_cast<size_t>(idx)];
        // Old/concurrent lead lines naturally sit above; background vocals naturally sit below.
        int preferred = line.is_background ? +1 : (idx < focus_idx ? -1 : +1);
        if (line.is_duet && !line.is_background && idx < focus_idx) preferred = -1;
        int lane = first_free(preferred);
        if (lane == 0) lane = first_free(-preferred);
        if (lane != 0) {
            visual.active_lane_for_line[idx] = lane;
            used.insert(lane);
        }
    }

    std::vector<ActiveLayerPlacement> out;
    for (int idx : candidates) {
        auto it = visual.active_lane_for_line.find(idx);
        if (it == visual.active_lane_for_line.end()) continue;
        int lane = it->second;
        int row = lane < 0
            ? first_above - ((-lane) - 1) * step
            : first_below + (lane - 1) * step;
        if (row < edge + 1 || row > screen_rows - edge) continue;
        out.push_back({idx, lane, row});
        int reserved = gap + 1 + (std::abs(lane) - 1) * step;
        if (lane < 0) upper_reserved_rows = std::max(upper_reserved_rows, reserved);
        else lower_reserved_rows = std::max(lower_reserved_rows, reserved);
    }
    return out;
}

void draw_context_around(Screen& screen, const Lyrics& lyrics,
                         int focus_top, int focus_height,
                         int upper_reserved_rows, int lower_reserved_rows,
                         const std::vector<int>& before_indices,
                         const std::vector<int>& after_indices,
                         const ContextPlan& plan, const Config& config) {
    const int step = std::max(1, config.line_spacing);
    const int edge = std::max(0, config.context_edge_margin);

    const int top_near = focus_top - upper_reserved_rows - config.context_focus_gap - 1;
    const int top_far = edge + 1;
    for (int d = 1; d <= plan.before && d <= static_cast<int>(before_indices.size()); ++d) {
        const auto& line = lyrics.lines[static_cast<size_t>(before_indices[static_cast<size_t>(d - 1)])];
        double a = config.context_alpha * std::max(0.42, 1.0 - 0.10 * (d - 1));
        int row = config.context_layout == "spread"
            ? spread_row_near_to_far(d, plan.before, top_near, top_far)
            : top_near - (d - 1) * step;
        draw_centered_row(screen, row, line.text, a, ColorRole::Context, config);
    }

    const int bottom_near = focus_top + focus_height + lower_reserved_rows + config.context_focus_gap;
    const int bottom_far = screen.rows() - edge;
    for (int d = 1; d <= plan.after && d <= static_cast<int>(after_indices.size()); ++d) {
        const auto& line = lyrics.lines[static_cast<size_t>(after_indices[static_cast<size_t>(d - 1)])];
        double a = config.context_alpha * std::max(0.42, 1.0 - 0.10 * (d - 1));
        int row = config.context_layout == "spread"
            ? spread_row_near_to_far(d, plan.after, bottom_near, bottom_far)
            : bottom_near + (d - 1) * step;
        draw_centered_row(screen, row, line.text, a, ColorRole::Context, config);
    }
}

void draw_wait_context(Screen& screen, const Lyrics& lyrics, const GapInfo& gap,
                       int wait_top, int wait_height, const ContextPlan& plan,
                       const Config& config) {
    auto seq = primary_visible_indices(lyrics);
    int prev_pos = -1, next_pos = -1;
    for (size_t i = 0; i < seq.size(); ++i) {
        if (seq[i] == gap.previous) prev_pos = static_cast<int>(i);
        if (seq[i] == gap.next) next_pos = static_cast<int>(i);
    }
    const int step = std::max(1, config.line_spacing);
    const int edge = std::max(0, config.context_edge_margin);

    if (prev_pos >= 0) {
        const int near_row = wait_top - config.context_focus_gap - 1;
        const int far_row = edge + 1;
        int count = std::min(plan.before, prev_pos + 1);
        for (int d = 0; d < count; ++d) {
            int idx = seq[static_cast<size_t>(prev_pos - d)];
            int row = config.context_layout == "spread"
                ? spread_row_near_to_far(d + 1, count, near_row, far_row)
                : wait_top - config.context_focus_gap - 1 - d * step;
            double a = config.context_alpha * std::max(0.42, 1.0 - 0.10 * d);
            draw_centered_row(screen, row, lyrics.lines[static_cast<size_t>(idx)].text, a, ColorRole::Context, config);
        }
    }
    if (next_pos >= 0) {
        int count = std::min(plan.after, static_cast<int>(seq.size()) - next_pos);
        const int near_row = wait_top + wait_height + config.context_focus_gap;
        const int far_row = screen.rows() - edge;
        for (int d = 0; d < count; ++d) {
            int idx = seq[static_cast<size_t>(next_pos + d)];
            int row = config.context_layout == "spread"
                ? spread_row_near_to_far(d + 1, count, near_row, far_row)
                : wait_top + wait_height + config.context_focus_gap + d * step;
            double a = config.context_alpha * std::max(0.42, 1.0 - 0.10 * d);
            draw_centered_row(screen, row, lyrics.lines[static_cast<size_t>(idx)].text, a, ColorRole::Context, config);
        }
    }
}

Screen compose_frame(const Lyrics* lyrics, double t, const std::string& status,
                     const Config& config, TermSize size, VisualState& visual) {
    Screen screen(size.cols, size.rows);
    if (!lyrics || lyrics->lines.empty()) {
        visual.active_lane_for_line.clear();
        visual.lyrics_key.clear();
        draw_centered_row(screen, std::max(1, size.rows / 2),
                          status.empty() ? "Waiting for lyrics…" : status, 0.76, ColorRole::Status, config);
        return screen;
    }

    if (config.waiting_animation) {
        if (auto gap = waiting_gap_at(*lyrics, t, config.waiting_min_gap)) {
            visual.active_lane_for_line.clear();
            auto seq = primary_visible_indices(*lyrics);
            int prev_pos = -1, next_pos = -1;
            for (size_t i = 0; i < seq.size(); ++i) {
                if (seq[i] == gap->previous) prev_pos = static_cast<int>(i);
                if (seq[i] == gap->next) next_pos = static_cast<int>(i);
            }
            int available_before = prev_pos >= 0 ? prev_pos + 1 : 0;
            int available_after = next_pos >= 0 ? static_cast<int>(seq.size()) - next_pos : 0;
            int wait_height = std::max(1, config.waiting_bounce_rows + 1);
            ContextPlan plan = make_context_plan(size.rows, wait_height, 0, 0,
                                                 available_before, available_after, config);
            int wait_top = plan.focus_top;
            int center = wait_top + config.waiting_bounce_rows;
            draw_wait_context(screen, *lyrics, *gap, wait_top, wait_height, plan, config);
            draw_waiting_dots(screen, center, t, *gap, config);
            return screen;
        }
    }

    int idx = display_focus_line_index(*lyrics, t, config.waiting_min_gap);
    if (idx < 0) return screen;
    const auto& focus = lyrics->lines[static_cast<size_t>(idx)];

    // Determine the big focus height using exactly the same wrapping rules as draw_big_focus.
    int scale = std::max(1, config.big_font_scale);
    int usable = std::max(16, size.cols - config.horizontal_padding * 2);
    size_t max_chars = static_cast<size_t>(std::max(4, usable / (4 * scale)));
    size_t chars = utf8_count(focus.text);
    int logical_lines = static_cast<int>(std::max<size_t>(1, (chars + max_chars - 1) / max_chars));
    logical_lines = std::min(logical_lines, std::clamp((size.rows - 8) / (5 * scale + 1), 1, 3));
    int estimated_h = config.big_font ? logical_lines * (5 * scale) + (logical_lines - 1) : 1;

    // The focus anchor depends only on the focus height, never on history/future or on
    // how many concurrent vocals are present. This is what prevents vertical bobbing.
    ContextPlan anchor = make_context_plan(size.rows, estimated_h, 0, 0, 0, 0, config);
    int focus_top = anchor.focus_top;

    int actual_h = 1;
    if (config.big_font) actual_h = std::max(1, draw_big_focus(screen, focus_top, focus, t, config));
    else draw_progressive_normal_row(screen, focus_top, focus, t,
                                     config.focus_dim_alpha, 1.0, ColorRole::Focus, config);

    if (actual_h != estimated_h) {
        // Resize/wrap edge case. Re-anchor by the actual block height, still exactly centered.
        anchor = make_context_plan(size.rows, actual_h, 0, 0, 0, 0, config);
        focus_top = anchor.focus_top;
        screen = Screen(size.cols, size.rows);
        if (config.big_font) actual_h = std::max(1, draw_big_focus(screen, focus_top, focus, t, config));
        else draw_progressive_normal_row(screen, focus_top, focus, t,
                                         config.focus_dim_alpha, 1.0, ColorRole::Focus, config);
    }

    // Keep every simultaneous vocal that fits. Each line gets a persistent signed lane,
    // so a busy background-vocal section cannot reorder/flicker from frame to frame.
    int upper_reserved = 0, lower_reserved = 0;
    auto placements = plan_active_layers(*lyrics, idx, t, focus_top, actual_h, size.rows,
                                         config, visual, upper_reserved, lower_reserved);
    for (const auto& placement : placements) {
        const auto& line = lyrics->lines[static_cast<size_t>(placement.index)];
        const bool concurrent_primary = !line.is_background;
        const double high = concurrent_primary ? config.concurrent_alpha : config.layer_alpha;
        const double base = concurrent_primary
            ? std::max(config.focus_dim_alpha, high * 0.42)
            : high * 0.35;
        draw_progressive_normal_row(screen, placement.row, line, t, base, high,
                                    concurrent_primary ? ColorRole::Concurrent : ColorRole::BackgroundVocal, config);
    }

    // Active lines are NOT repeated again as gray context. This was a source of visual
    // duplication and row fighting when providers returned several duet/background lines.
    std::set<int> excluded;
    for (int a : active_line_indices(*lyrics, t)) excluded.insert(a);
    excluded.insert(idx);
    auto [before_indices, after_indices] = context_candidates(*lyrics, idx, excluded);

    ContextPlan context_plan = make_context_plan(size.rows, actual_h,
                                                 upper_reserved, lower_reserved,
                                                 static_cast<int>(before_indices.size()),
                                                 static_cast<int>(after_indices.size()), config);
    draw_context_around(screen, *lyrics, focus_top, actual_h,
                        upper_reserved, lower_reserved,
                        before_indices, after_indices, context_plan, config);

    if (!gap_before_line(*lyrics, idx, config.waiting_min_gap))
        draw_line_transition(screen, focus_top + actual_h / 2, focus, t, config);
    draw_wait_explosion(screen, focus_top + actual_h / 2, *lyrics, idx, t, config);
    return screen;
}

void render_plain_change(const Lyrics* lyrics, double t, int& last_index, const std::string& status) {
    if (!lyrics || lyrics->lines.empty()) {
        if (last_index != -999) { std::cout << status << '\n' << std::flush; last_index = -999; }
        return;
    }
    int idx = active_line_index(*lyrics, t);
    if (idx >= 0 && idx != last_index) {
        std::cout << lyrics->lines[static_cast<size_t>(idx)].text << '\n' << std::flush;
        last_index = idx;
    }
}

// ------------------------- Asynchronous Cider I/O --------------------------
struct SharedRuntime {
    std::mutex mutex;
    std::condition_variable cv;
    Playback playback;
    bool have_playback = false;
    Clock::time_point playback_sample_time = Clock::now();
    std::shared_ptr<const Lyrics> lyrics;
    std::string status = "Waiting for a song…";
    std::string track_key;
    std::uint64_t track_generation = 0;
    Clock::time_point last_track_change = Clock::now() - std::chrono::hours(1);
};

std::string playback_track_key(const Playback& p) {
    if (!p.track_id.empty()) return "id:" + p.track_id;
    if (!p.name.empty() || !p.artist.empty()) {
        std::ostringstream s;
        s << "meta:" << p.name << '\x1f' << p.artist << '\x1f' << std::fixed << std::setprecision(2) << p.duration;
        return s.str();
    }
    return {};
}

void sleep_interruptibly_until(Clock::time_point target) {
    while (g_running) {
        auto now = Clock::now();
        if (now >= target) return;
        auto remain = target - now;
        if (remain > std::chrono::milliseconds(50)) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        else std::this_thread::sleep_until(target);
    }
}

void playback_worker(SharedRuntime& shared, ConfigStore& configs) {
    while (g_running) {
        const Config config = configs.snapshot();
        const auto cycle_start = Clock::now();
        const auto request_start = cycle_start;
        auto fetched = fetch_playback(config.apptoken);
        const auto request_end = Clock::now();
        const double round_trip = std::chrono::duration<double>(request_end - request_start).count();
        bool track_changed = false;
        bool state_changed = false;
        Clock::time_point last_change;

        if (fetched) {
            const std::string new_key = playback_track_key(*fetched);
            const double rate = std::clamp(fetched->rate, 0.25, 4.0);

            // Cider's aggregate playback response is generated near the response side of the
            // localhost request. Treating currentTime as a midpoint sample was making the local
            // clock lead the real player on some systems. "response" therefore anchors the
            // sample exactly at request_end; midpoint remains available as a compatibility knob.
            double observed_at_end = fetched->current;
            if (fetched->state == "playing" && config.sync_sample_point == "midpoint")
                observed_at_end += round_trip * 0.5 * rate;

            {
                std::lock_guard<std::mutex> lock(shared.mutex);
                const bool had_playback = shared.have_playback;
                const bool same_track = !new_key.empty() && new_key == shared.track_key;
                track_changed = !new_key.empty() && !shared.track_key.empty() && new_key != shared.track_key;
                state_changed = had_playback && fetched->state != shared.playback.state;

                if (fetched->state == "playing") {
                    // Always build the new anchor from the latest Cider observation. This makes
                    // the clock bounded by one polling interval instead of accumulating phase
                    // error. A pause/resume, seek, or track change snaps immediately.
                    if (had_playback && same_track && shared.playback.state == "playing" &&
                        !track_changed && !(state_changed && config.sync_resync_on_state_change)) {
                        const double predicted = shared.playback.current +
                            std::chrono::duration<double>(request_end - shared.playback_sample_time).count() *
                            std::clamp(shared.playback.rate, 0.25, 4.0);
                        const double error = observed_at_end - predicted;
                        const double abs_error_ms = std::abs(error) * 1000.0;
                        if (abs_error_ms >= static_cast<double>(config.sync_seek_threshold_ms)) {
                            fetched->current = observed_at_end; // seek/discontinuity
                        } else if (abs_error_ms <= static_cast<double>(config.sync_deadzone_ms)) {
                            fetched->current = predicted;       // suppress only tiny sample jitter
                        } else {
                            fetched->current = predicted + error * std::clamp(config.sync_correction, 0.10, 1.0);
                        }
                    } else {
                        fetched->current = observed_at_end;
                    }
                } else {
                    // Critical pause fix: paused/stopped playback is an exact frozen media-time
                    // observation. Never carry the previous running anchor across a state change.
                    fetched->current = std::max(0.0, fetched->current);
                }

                if (track_changed) {
                    shared.lyrics.reset();
                    shared.status = "Loading lyrics…";
                    shared.last_track_change = request_end;
                    ++shared.track_generation;
                }

                if (!new_key.empty()) shared.track_key = new_key;
                shared.playback = *fetched;
                shared.have_playback = true;
                shared.playback_sample_time = request_end;
                if (fetched->state == "stopped" && !shared.lyrics) shared.status = "Waiting for a song…";
                last_change = shared.last_track_change;
            }
            if (track_changed || state_changed) shared.cv.notify_all();
        } else {
            std::lock_guard<std::mutex> lock(shared.mutex);
            last_change = shared.last_track_change;
        }

        const bool fast_lock = std::chrono::duration<double>(Clock::now() - last_change).count()
                               < config.track_change_sync_seconds;
        const int poll_ms = fast_lock ? std::min(config.track_change_poll_ms, config.sync_poll_ms)
                                      : config.sync_poll_ms;
        sleep_interruptibly_until(cycle_start + std::chrono::milliseconds(poll_ms));
    }
}

void lyrics_worker(SharedRuntime& shared, ConfigStore& configs) {
    std::uint64_t seen_generation = static_cast<std::uint64_t>(-1);
    while (g_running) {
        const Config config = configs.snapshot();

        std::string key_before;
        double duration = 0.0;
        std::string playback_state;
        std::string track_id_before;
        std::uint64_t generation = 0;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            key_before = shared.track_key;
            duration = shared.playback.duration;
            playback_state = shared.playback.state;
            track_id_before = shared.playback.track_id;
            generation = shared.track_generation;
        }

        // Fetch immediately on a new track. In steady state this is just the normal
        // lyrics refresh, but a track-change notification wakes this worker instantly.
        auto result = fetch_lyrics(config.apptoken);
        if (!g_running) break;

        bool stale = false;
        bool loaded = false;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            stale = generation != shared.track_generation ||
                    (!key_before.empty() && !shared.track_key.empty() && key_before != shared.track_key);
            if (!stale) {
                if (result.status == LyricsStatus::Ok && result.lyrics) {
                    // /lyrics/current can briefly expose the previous warm-cache entry
                    // during a track hand-off. If both sides provide catalog IDs, reject
                    // that stale payload instead of animating it against the new clock.
                    if (!track_id_before.empty() && !result.lyrics->id.empty() &&
                        track_id_before != result.lyrics->id) {
                        shared.lyrics.reset();
                        shared.status = "Loading lyrics…";
                    } else {
                    normalize_line_timings(*result.lyrics, duration, config.estimate_unsynced);
                    for (auto& line : result.lyrics->lines) line.glyphs = build_glyph_schedule(line);
                    shared.lyrics = std::make_shared<Lyrics>(std::move(*result.lyrics));
                    shared.status.clear();
                    loaded = true;
                    }
                } else if (result.status == LyricsStatus::NoTrackOrLyrics) {
                    shared.lyrics.reset();
                    shared.status = playback_state == "stopped" ? "Waiting for a song…" : "Loading lyrics…";
                } else if (result.status == LyricsStatus::Unauthorized) {
                    shared.status = "Cider token no longer has lyrics access";
                } else if (!result.message.empty() && !shared.lyrics) {
                    shared.status = result.message;
                }
            }
            seen_generation = shared.track_generation;
        }

        // Wait for either the next normal refresh OR an immediate track-change signal.
        const int wait_ms = (!loaded && playback_state == "playing")
            ? config.lyrics_change_retry_ms
            : config.lyrics_poll_ms;
        std::unique_lock<std::mutex> lock(shared.mutex);
        shared.cv.wait_for(lock, std::chrono::milliseconds(wait_ms), [&] {
            return !g_running || shared.track_generation != seen_generation;
        });
    }
}

bool self_test() {
    auto j = parse_json(R"({"data":{"id":"x","source":{"timingType":"Word"},"lines":[{"start":1.0,"end":3.0,"text":"hello world","words":[{"start":1.0,"end":2.0,"text":"hello"},{"start":2.0,"end":3.0,"text":"world"}]}]}})");
    if (!j) return false;
    auto l = parse_lyrics_payload(R"({"data":{"id":"x","source":{"timingType":"Word"},"lines":[{"start":1.0,"end":3.0,"text":"hello world","words":[{"start":1.0,"end":2.0,"text":"hello"},{"start":2.0,"end":3.0,"text":"world"}]}]}})");
    if (!l || l->lines.size() != 1 || l->lines[0].words.size() != 2) return false;
    auto schedule = build_glyph_schedule(l->lines[0]);
    if (schedule.size() != utf8_count("hello world") || schedule.front().onset < 0.99) return false;

    // Oversized block text must never render punctuation/symbol fallbacks.
    LyricLine symbols; symbols.start = 1.0; symbols.end = 2.0; symbols.text = R"(("I'M") -- OK?! ✓)";
    auto safe = sanitize_big_font_glyphs(build_glyph_schedule(symbols));
    std::string safe_text;
    for (const auto& g : safe) safe_text += g.text;
    if (safe_text.find("IM") == std::string::npos || safe_text.find("OK") == std::string::npos) return false;
    if (safe_text.find_first_of("()\"'!?-.,") != std::string::npos) return false;
    for (const auto& g : safe) if (!big_font_safe_glyph(g)) return false;

    Lyrics gap_test;
    { LyricLine x; x.start=1.0; x.end=2.0; x.text="one"; gap_test.lines.push_back(x); }
    { LyricLine x; x.start=2.0; x.end=4.0; x.text=""; x.empty=true; gap_test.lines.push_back(x); }
    { LyricLine x; x.start=4.0; x.end=5.0; x.text="two"; gap_test.lines.push_back(x); }
    auto gap = waiting_gap_at(gap_test, 3.0, 0.65);
    if (!gap || gap->previous != 0 || gap->next != 2) return false;
    auto before = gap_before_line(gap_test, 2, 0.65);
    if (!before || std::abs(before->start - 2.0) > 0.001 || std::abs(before->end - 4.0) > 0.001) return false;

    Lyrics overlap;
    { LyricLine x; x.start=1.0; x.end=4.0; x.text="lead"; overlap.lines.push_back(x); }
    { LyricLine x; x.start=2.0; x.end=3.0; x.text="background"; x.is_background=true; overlap.lines.push_back(x); }
    auto active = active_line_indices(overlap, 2.5);
    if (active.size() != 2 || focus_line_index(overlap, 2.5) != 0) return false;

    Config cfg;
    Screen a(80, 24), b(80, 24);
    draw_centered_row(a, 12, "Unicode ✓ lyric", 0.5, ColorRole::Context, cfg);
    draw_centered_row(b, 12, "Unicode ✓ lyric", 0.5, ColorRole::Context, cfg);
    for (int c = 1; c <= 80; ++c) if (a.at(12,c) != b.at(12,c)) return false;

    // Auto context must use substantially more than the old fixed 2+2 layout
    // when the terminal has room, and context_max_lines must cap it cleanly.
    cfg.context_auto = true;
    cfg.context_max_lines = 0;
    auto auto_plan = make_context_plan(30, 5, 0, 0, 20, 20, cfg);
    if (auto_plan.before + auto_plan.after <= 4) return false;
    if (auto_plan.focus_top < 1 || auto_plan.focus_top > 30) return false;
    cfg.context_max_lines = 6;
    auto capped_plan = make_context_plan(30, 5, 0, 0, 20, 20, cfg);
    if (capped_plan.before + capped_plan.after > 6) return false;

    // The focused lyric must stay on the exact same vertical anchor regardless
    // of how much history/future context exists around it.
    cfg.context_max_lines = 0;
    auto centered_full = make_context_plan(41, 5, 0, 0, 20, 20, cfg);
    auto centered_top_heavy = make_context_plan(41, 5, 0, 0, 20, 0, cfg);
    auto centered_bottom_heavy = make_context_plan(41, 5, 0, 0, 0, 20, cfg);
    if (centered_full.focus_top != centered_top_heavy.focus_top ||
        centered_full.focus_top != centered_bottom_heavy.focus_top) return false;
    if (centered_full.focus_top + 2 != 21) return false;

    // Short inter-line gaps must keep a stable focus instead of producing a blank frame.
    Lyrics short_gap;
    { LyricLine x; x.start=1.0; x.end=2.0; x.text="old"; short_gap.lines.push_back(x); }
    { LyricLine x; x.start=2.25; x.end=3.5; x.text="new"; short_gap.lines.push_back(x); }
    if (display_focus_line_index(short_gap, 2.10, 0.65) != 0) return false;
    if (display_focus_line_index(short_gap, 2.30, 0.65) != 1) return false;

    // New focus transition masks must grow monotonically and finish fully visible.
    if (transition_cell_alpha("grow", 0.15, 5, 10, 1, 10, 1, 20, 0.0) < 0.5) return false;
    if (transition_cell_alpha("grow", 0.15, 1, 1, 1, 10, 1, 20, 0.0) > 0.5) return false;
    if (transition_cell_alpha("swipe_left", 1.0, 5, 20, 1, 10, 1, 20, 0.0) < 0.99) return false;
    if (transition_cell_alpha("swipe_right", 1.0, 5, 1, 1, 10, 1, 20, 0.0) < 0.99) return false;
    if (transition_cell_alpha("curtain", 1.0, 5, 1, 1, 10, 1, 20, 0.0) < 0.99) return false;

    // Spread rows should reach both ends of a side region when multiple context lines exist.
    if (spread_row_near_to_far(1, 4, 20, 2) != 20) return false;
    if (spread_row_near_to_far(4, 4, 20, 2) != 2) return false;

    // Busy concurrent-vocal sections must keep stable, unique lanes and auto-fit more
    // than the historical fixed three-layer limit when the terminal has room.
    Lyrics busy;
    { LyricLine x; x.start=1.0; x.end=8.0; x.text="lead"; busy.lines.push_back(x); }
    for (int n = 0; n < 7; ++n) {
        LyricLine x; x.start=1.5 + n * 0.01; x.end=7.0; x.text="bg" + std::to_string(n);
        x.is_background = true; busy.lines.push_back(x);
    }
    cfg.multilayer_auto_fit = true;
    cfg.max_active_layers = 3; // ignored in auto-fit mode
    VisualState visual;
    int upper = 0, lower = 0;
    auto lanes1 = plan_active_layers(busy, 0, 2.0, 18, 5, 45, cfg, visual, upper, lower);
    if (lanes1.size() <= 3) return false;
    std::set<int> rows1;
    for (const auto& p : lanes1) if (!rows1.insert(p.row).second) return false;
    auto saved = visual.active_lane_for_line;
    int upper2 = 0, lower2 = 0;
    auto lanes2 = plan_active_layers(busy, 0, 2.1, 18, 5, 45, cfg, visual, upper2, lower2);
    if (lanes2.size() != lanes1.size() || visual.active_lane_for_line != saved) return false;

    // Active overlapping primary lines are removed from gray context so they cannot
    // appear twice (once active and once as history/future).
    Lyrics context_overlap;
    { LyricLine x; x.start=1; x.end=5; x.text="old active"; context_overlap.lines.push_back(x); }
    { LyricLine x; x.start=2; x.end=6; x.text="focus"; context_overlap.lines.push_back(x); }
    { LyricLine x; x.start=7; x.end=8; x.text="future"; context_overlap.lines.push_back(x); }
    std::set<int> excluded{0,1};
    auto [before_ctx, after_ctx] = context_candidates(context_overlap, 1, excluded);
    if (!before_ctx.empty() || after_ctx.size() != 1 || after_ctx[0] != 2) return false;
    return true;
}

} // namespace

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    const auto config_path = config_file_path();
    if (argc > 1 && std::string(argv[1]) == "--self-test") {
        bool ok = self_test();
        std::cout << (ok ? "self-test: ok\n" : "self-test: failed\n");
        return ok ? 0 : 1;
    }
    if (argc > 1 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        std::cout << "Cider Terminal Lyrics\n\n"
                     "Run Cider first, then launch this program. Settings and apptoken\n"
                     "are read from the per-user config file. If apptoken is blank and\n"
                     "auto_authorize=true, Cider will show an authorization request.\n\n"
                     "  --config       Print the config file path\n"
                     "  --init-config  Create a default config if it does not exist\n"
                     "  --probe        Test the configured Cider API connection\n"
                     "  --terminal-size Print the currently detected terminal viewport\n"
                     "  --self-test    Run parser/render/timing checks\n";
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "--config") {
        std::cout << config_path.string() << '\n';
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "--terminal-size") {
        const TermSize size = terminal_size();
        std::cout << size.cols << 'x' << size.rows << '\n';
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "--init-config") {
        (void)load_config(config_path, true);
        std::cout << "Config: " << config_path.string() << '\n';
        return 0;
    }

    Config config = load_config(config_path, true);
    save_config(config, config_path);
    set_api_endpoint(config);

    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif

    SocketRuntime sockets;
    if (!sockets.ok()) {
        std::cerr << "Could not initialize networking.\n";
        return 1;
    }

    auto info = http_request("GET", "/api/v2/client/info", config.apptoken);
    if (!info) {
        std::cerr << "Cider API connection failed.\n"
                  << "Endpoint: " << endpoint_label() << "\n"
                  << "Reason: " << (g_http_error.empty() ? "unknown network error" : g_http_error) << "\n"
                  << "Config: " << config_path.string() << "\n"
                  << "Tip: keep api_host=localhost unless you intentionally changed Cider's host.\n";
        return 1;
    }

    if (argc > 1 && std::string(argv[1]) == "--probe") {
        std::cout << "Cider responded at " << endpoint_label() << "\n"
                  << "HTTP status: " << info->status << "\n";
        if (info->status == 200) std::cout << "Connection and configured token are accepted.\n";
        else if (info->status == 401 || info->status == 403)
            std::cout << "Network connection works; Cider rejected or requires the apptoken.\n";
        else
            std::cout << "Network connection works; Cider returned: " << api_error_message(*info) << "\n";
        std::cout << "Config: " << config_path.string() << "\n";
        return 0;
    }

    auto token = ensure_token(config, config_path);
    if (!token) return 1;
    config.apptoken = *token;

    ConfigStore config_store(config);
    Terminal terminal(config);
    SharedRuntime shared;
    std::thread playback_thread(playback_worker, std::ref(shared), std::ref(config_store));
    std::thread lyrics_thread(lyrics_worker, std::ref(shared), std::ref(config_store));

    DiffPresenter presenter(config);
    VisualState visual_state;
    TermSize size = terminal_size();
    auto next_frame = Clock::now();
    int plain_last_index = -1000;
    auto next_config_check = Clock::now();
    std::error_code config_ec;
    auto last_config_write = std::filesystem::last_write_time(config_path, config_ec);

    while (g_running) {
        auto now = Clock::now();

        if (now >= next_config_check) {
            next_config_check = now + std::chrono::milliseconds(config.config_reload_ms);
            std::error_code ec;
            const auto write_time = std::filesystem::last_write_time(config_path, ec);
            if (!ec && write_time != last_config_write) {
                Config reloaded = load_config(config_path, false);
                config = reloaded;
                config_store.update(config);
                set_api_endpoint(config);
                presenter.configure(config);
                presenter.invalidate();
                terminal.apply_config(config);
                last_config_write = write_time;
            }
        }

        // Viewport size is deliberately sampled every frame. TIOCGWINSZ and
        // GetConsoleScreenBufferInfo are tiny local OS calls, while caching the size
        // caused layouts to remain stuck at the dimensions from before a resize in
        // some Windows Terminal/ConPTY setups. DiffPresenter still redraws only when
        // cells actually change, so this does not turn resizing into a full repaint
        // during normal playback.
        const TermSize live_size = terminal_size();
        if (live_size != size) size = live_size;

        Playback playback;
        bool have_playback = false;
        Clock::time_point sample_time = now;
        std::shared_ptr<const Lyrics> lyrics;
        std::string status;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            playback = shared.playback;
            have_playback = shared.have_playback;
            sample_time = shared.playback_sample_time;
            lyrics = shared.lyrics;
            status = shared.status;
        }

        double t = playback.current;
        if (have_playback && playback.state == "playing")
            t += std::chrono::duration<double>(now - sample_time).count() * playback.rate;
        t += static_cast<double>(config.sync_offset_ms) / 1000.0;
        if (playback.duration > 0.0) t = std::clamp(t, 0.0, playback.duration);
        else t = std::max(0.0, t);

        if (terminal.ansi()) presenter.present(compose_frame(lyrics.get(), t, status, config, size, visual_state));
        else render_plain_change(lyrics.get(), t, plain_last_index, status);

        const int active_fps = (have_playback && playback.state == "playing") ? config.fps : std::min(config.fps, 15);
        const auto frame_duration = std::chrono::microseconds(1000000 / std::max(1, active_fps));
        next_frame += frame_duration;
        std::this_thread::sleep_until(next_frame);
        if (Clock::now() > next_frame + frame_duration * 4) next_frame = Clock::now();
    }

    shared.cv.notify_all();
    if (playback_thread.joinable()) playback_thread.join();
    if (lyrics_thread.joinable()) lyrics_thread.join();
    return 0;
}
