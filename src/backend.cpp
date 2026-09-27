#ifdef CIDER_APPLICATION_BUILD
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
#include <functional>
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
#  include <fcntl.h>
#endif
namespace cider {
using Clock = std::chrono::steady_clock;
struct Config {
    std::string apptoken;
    bool auto_authorize = true;
    std::string api_host = "localhost";
    int api_port = 10767;
    int connect_timeout_ms = 5000;
    int fps = 60;
    double fade_seconds = 0.20;
    double letter_fade_seconds = 0.11;
    bool bold_text = true;
    bool letter_by_letter = true;
    bool big_font = true;
    double big_font_scale = 1;
    bool big_font_auto_fit = true;
    std::string big_font_style = "5x7";
    double big_font_width_scale = 0;
    double big_font_height_scale = 0;
    int big_font_letter_spacing = 1;
    int big_font_line_gap = 1;
    bool lock_focus_center = true;
    bool context_auto = true;
    int context_before = 2;
    int context_after = 2;
    int context_max_lines = 0;
    int context_edge_margin = 1;
    int context_focus_gap = 1;
    double context_alpha = 0.46;
    std::string context_layout = "packed";
    bool context_spread = false;
    double focus_dim_alpha = 0.34;
    double layer_alpha = 0.66;
    double concurrent_alpha = 0.90;
    bool multilayer_lyrics = true;
    std::string layer_transition_style = "explode";
    double layer_transition_seconds = 0.42;
    double layer_explode_columns = 12.0;
    double layer_explode_rows = 2.0;
    double layer_fade_seconds = 0.16;
    bool multilayer_auto_fit = true;
    int max_active_layers = 3;
    int active_layer_gap = 1;
    int active_layer_spacing = 0;
    int horizontal_padding = 4;
    bool alternate_screen = true;
    bool use_terminal_background = true;
    int background_r = 0,background_g = 0,background_b = 0;
    bool synchronized_output = true;
    int color_steps = 24;
    int resize_poll_ms = 250;
    int config_reload_ms = 250;
    int text_scale = 1;
    bool show_previous = true;
    bool show_next = true;
    int line_spacing = 1;
    bool waiting_animation = true;
    double waiting_min_gap = 0.65;
    double waiting_dot_period = 0.85;
    int waiting_bounce_rows = 2;
    double waiting_explode_seconds = 0.36;
    int waiting_explode_columns = 11;
    std::string song_transition_style = "match";
    double song_transition_seconds = 0.70;
    std::string line_transition_style = "burst";
    double line_transition_seconds = 0.34;
    int line_transition_columns = 18;
    int line_transition_rows = 3;
    int line_transition_particles = 14;
    std::string line_transition_easing = "ease_in_out_cubic";
    double transition_soft_edge_cells = 2.5;
    bool transition_motion_blur = true;
    double transition_motion_blur_strength = 0.42;
    bool vertical_slide_morph = true;
    double vertical_slide_start_scale = 0.38;
    double vertical_slide_source_alpha = 0.82;
    int vertical_slide_source_gap = 1;
    int sync_poll_ms = 50;
    int sync_deadzone_ms = 2;
    int sync_seek_threshold_ms = 220;
    int sync_max_rtt_ms = 120;
    double sync_correction = 1.0;
    std::string sync_sample_point = "response";
    bool sync_resync_on_state_change = true;
    int playback_poll_ms = 700;
    int lyrics_poll_ms = 1200;
    int sync_offset_ms = 0;
    int track_change_poll_ms = 70;
    double track_change_sync_seconds = 1.6;
    int lyrics_change_retry_ms = 100;
    bool estimate_unsynced = true;
    int focus_r = 255,focus_g = 255,focus_b = 255;
    int context_r = 145,context_g = 145,context_b = 145;
    int concurrent_r = 215,concurrent_g = 225,concurrent_b = 255;
    int background_vocal_r = 150,background_vocal_g = 170,background_vocal_b = 205;
    int waiting_r = 200,waiting_g = 215,waiting_b = 255;
    int transition_r = 255,transition_g = 185,transition_b = 110;
    int status_r = 185,status_g = 185,status_b = 185;
    int primary_r = 255,primary_g = 255,primary_b = 255;
    int secondary_r = 150,secondary_g = 150,secondary_b = 150;
};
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
class SocketRuntime {
public:
    SocketRuntime() {
#ifdef _WIN32
        WSADATA data{};
        ok_ = WSAStartup(MAKEWORD(2,2),&data) == 0;
#else
        ok_ = true;
#endif
    }
    ~SocketRuntime() {
#ifdef _WIN32
        if(ok_) WSACleanup();
#endif
    }
    bool ok() const { return ok_; }
private:
    bool ok_ = false;
};
struct HttpResponse {
    int status = 0;
    std::map<std::string,std::string> headers;
    std::string body;
};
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
    std::vector<TimedGlyph> glyphs;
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
    std::string album;
    double observation_rtt = -1.0;
    double metadata_current = -1.0;
    Clock::time_point observed_at{};
    bool transition_pending = false;
    bool track_change_pending = false;
    double current = 0.0;
    double duration = 0.0;
    double rate = 1.0;
};
struct SharedRuntime {
    std::mutex mutex;
    std::condition_variable cv;
    Playback playback;
    bool have_playback = false;
    Clock::time_point playback_sample_time = Clock::now();
    double clock_correction = 0.0;
    double last_raw_position = -1.0;
    std::shared_ptr<const Lyrics> lyrics;
    std::vector<std::pair<std::string,std::shared_ptr<const Lyrics>>> lyrics_cache;
    std::string previous_lyrics_id;
    std::string previous_lyrics_signature;
    std::string status = "Waiting for a song…";
    std::string track_key;
    std::string pending_track_key;
    int pending_track_samples = 0;
    std::optional<Clock::time_point> pending_restart;
    std::uint64_t track_generation = 0;
    Clock::time_point last_track_change = Clock::now() - std::chrono::hours(1);
};
extern std::atomic<bool> g_running;
extern thread_local std::string g_http_error;
void on_signal(int);
std::string trim(std::string s);
std::string lower_ascii(std::string s);
std::filesystem::path config_file_path();
void clamp_config(Config& c);
void save_config(const Config& c,const std::filesystem::path& path);
Config load_config(const std::filesystem::path& path,bool create_if_missing = true);
void set_api_endpoint(const Config& c);
std::optional<HttpResponse> http_request(const std::string& method,const std::string& path,const std::string& token = {},const std::string& body = {},int timeout_ms = -1,const std::function<bool()>& cancelled = {});
std::string endpoint_label();
std::string api_error_message(const HttpResponse& r);
std::optional<std::string> ensure_token(Config& config,const std::filesystem::path& path);
std::optional<Lyrics> parse_lyrics_payload(const std::string& body);
void normalize_line_timings(Lyrics& lyrics,double duration,bool estimate_unsynced);
std::vector<std::string> utf8_units(const std::string& s);
std::vector<TimedGlyph> build_glyph_schedule(const LyricLine& line);
std::string playback_track_key(const Playback& p);
double playback_position(const Playback& playback,Clock::time_point sample,Clock::time_point now,double correction,const Config& config);
bool apply_playback(SharedRuntime& shared,Playback fetched,Clock::time_point sample,double round_trip,const Config& config);
void playback_worker(SharedRuntime& shared,ConfigStore& configs);
void lyrics_worker(SharedRuntime& shared,ConfigStore& configs);
}

namespace cider {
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
    s.erase(s.begin(),std::find_if(s.begin(),s.end(),not_space));
    s.erase(std::find_if(s.rbegin(),s.rend(),not_space).base(),s.end());
    return s;
}
std::string lower_ascii(std::string s) {
    for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
bool parse_bool_text(const std::string& value,bool fallback) {
    std::string v = lower_ascii(trim(value));
    if(v == "true" || v == "yes" || v == "on" || v == "1") return true;
    if(v == "false" || v == "no" || v == "off" || v == "0") return false;
    return fallback;
}
std::filesystem::path config_file_path() {
#ifdef _WIN32
    if(const char* appdata = std::getenv("APPDATA"); appdata && *appdata) return std::filesystem::path(appdata) / "CiderTerminalLyrics" / "config.ini";
    if(const char* profile = std::getenv("USERPROFILE"); profile && *profile) return std::filesystem::path(profile) / "AppData" / "Roaming" / "CiderTerminalLyrics" / "config.ini";
    return std::filesystem::path("config.ini");
#elif defined(__APPLE__)
    if(const char* home = std::getenv("HOME"); home && *home) return std::filesystem::path(home) / "Library" / "Application Support" / "CiderTerminalLyrics" / "config.ini";
    return std::filesystem::path("config.ini");
#else
    if(const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) return std::filesystem::path(xdg) / "cider-terminal-lyrics" / "config.ini";
    if(const char* home = std::getenv("HOME"); home && *home) return std::filesystem::path(home) / ".config" / "cider-terminal-lyrics" / "config.ini";
    return std::filesystem::path("config.ini");
#endif
}
void clamp_config(Config& c) {
    c.layer_transition_style = lower_ascii(trim(c.layer_transition_style));
    const std::set<std::string> layer_styles{"none","explode","grow","dissolve","slide_left","slide_right","slide_up","slide_down","wave","burst","swipe_left","swipe_right","ripple","curtain"};
    if(!layer_styles.count(c.layer_transition_style)) c.layer_transition_style = "explode";
    c.layer_transition_seconds = std::clamp(c.layer_transition_seconds,0.08,1.5);
    c.layer_explode_columns = std::clamp(c.layer_explode_columns,0.0,40.0);
    c.layer_explode_rows = std::clamp(c.layer_explode_rows,0.0,8.0);
    c.layer_fade_seconds = std::clamp(c.layer_fade_seconds,0.02,0.8);
    if(trim(c.api_host).empty()) c.api_host = "localhost";
    c.api_port = std::clamp(c.api_port,1,65535);
    c.connect_timeout_ms = std::clamp(c.connect_timeout_ms,500,30000);
    c.fps = std::clamp(c.fps,30,144);
    c.fade_seconds = std::clamp(c.fade_seconds,0.03,2.0);
    c.letter_fade_seconds = std::clamp(c.letter_fade_seconds,0.02,0.6);
    c.big_font_scale = std::clamp(c.big_font_scale,0.1,3.0);
    c.big_font_style = lower_ascii(trim(c.big_font_style));
    if(c.big_font_style != "3x5" && c.big_font_style != "5x7") c.big_font_style = "5x7";
    c.big_font_width_scale = c.big_font_width_scale == 0.0 ? 0.0 : std::clamp(c.big_font_width_scale,0.1,3.0);
    c.big_font_height_scale = c.big_font_height_scale == 0.0 ? 0.0 : std::clamp(c.big_font_height_scale,0.1,3.0);
    c.big_font_letter_spacing = std::clamp(c.big_font_letter_spacing,0,4);
    c.big_font_line_gap = std::clamp(c.big_font_line_gap,0,4);
    c.context_before = std::clamp(c.context_before,0,100);
    c.context_after = std::clamp(c.context_after,0,100);
    c.context_max_lines = std::clamp(c.context_max_lines,0,500);
    c.context_edge_margin = std::clamp(c.context_edge_margin,0,12);
    c.context_focus_gap = std::clamp(c.context_focus_gap,0,8);
    c.context_alpha = std::clamp(c.context_alpha,0.05,1.0);
    c.context_layout = lower_ascii(trim(c.context_layout));
    if(c.context_layout != "spread") c.context_layout = "packed";
    c.focus_dim_alpha = std::clamp(c.focus_dim_alpha,0.02,0.95);
    c.layer_alpha = std::clamp(c.layer_alpha,0.05,0.95);
    c.concurrent_alpha = std::clamp(c.concurrent_alpha,0.10,1.0);
    c.max_active_layers = std::clamp(c.max_active_layers,0,24);
    c.active_layer_gap = std::clamp(c.active_layer_gap,0,6);
    c.active_layer_spacing = std::clamp(c.active_layer_spacing,0,4);
    c.text_scale = std::clamp(c.text_scale,1,3);
    c.waiting_min_gap = std::clamp(c.waiting_min_gap,0.2,8.0);
    c.waiting_dot_period = std::clamp(c.waiting_dot_period,0.25,3.0);
    c.waiting_bounce_rows = std::clamp(c.waiting_bounce_rows,0,4);
    c.waiting_explode_seconds = std::clamp(c.waiting_explode_seconds,0.08,1.5);
    c.waiting_explode_columns = std::clamp(c.waiting_explode_columns,2,40);
    c.line_transition_style = lower_ascii(trim(c.line_transition_style));
    static const std::set<std::string> transition_styles{
        "none","burst","wave","grow","swipe_left","swipe_right","slide_left","slide_right","slide_up","slide_down","dissolve","ripple","curtain" };
    if(!transition_styles.count(c.line_transition_style)) c.line_transition_style = "grow";
    c.line_transition_seconds = std::clamp(c.line_transition_seconds,0.08,1.5);
    c.line_transition_columns = std::clamp(c.line_transition_columns,2,80);
    c.line_transition_rows = std::clamp(c.line_transition_rows,0,10);
    c.song_transition_style = lower_ascii(trim(c.song_transition_style));
    const std::set<std::string> song_styles{"match","none","fade","explode","grow","swipe_left","swipe_right","slide_left","slide_right","slide_up","slide_down","dissolve","ripple","curtain"};
    if(!song_styles.count(c.song_transition_style)) c.song_transition_style = "match";
    c.song_transition_seconds = std::clamp(c.song_transition_seconds,0.14,2.5);
    c.line_transition_particles = std::clamp(c.line_transition_particles,4,64);
    c.line_transition_easing = lower_ascii(trim(c.line_transition_easing));
    static const std::set<std::string> transition_easings{
        "linear","smoothstep","smootherstep","ease_out_cubic","ease_in_out_cubic","ease_out_quint" };
    if(!transition_easings.count(c.line_transition_easing)) c.line_transition_easing = "ease_in_out_cubic";
    c.transition_soft_edge_cells = std::clamp(c.transition_soft_edge_cells,0.0,12.0);
    c.transition_motion_blur_strength = std::clamp(c.transition_motion_blur_strength,0.0,1.0);
    c.vertical_slide_start_scale = std::clamp(c.vertical_slide_start_scale,0.15,0.95);
    c.vertical_slide_source_alpha = std::clamp(c.vertical_slide_source_alpha,0.05,1.0);
    c.vertical_slide_source_gap = std::clamp(c.vertical_slide_source_gap,0,8);
    c.color_steps = std::clamp(c.color_steps,8,64);
    c.resize_poll_ms = std::clamp(c.resize_poll_ms,100,2000);
    c.config_reload_ms = std::clamp(c.config_reload_ms,50,5000);
    c.sync_poll_ms = std::clamp(c.sync_poll_ms,30,1000);
    c.sync_deadzone_ms = std::clamp(c.sync_deadzone_ms,0,80);
    c.sync_seek_threshold_ms = std::clamp(c.sync_seek_threshold_ms,100,2000);
    c.sync_max_rtt_ms = std::clamp(c.sync_max_rtt_ms,10,1000);
    c.sync_correction = std::clamp(c.sync_correction,0.10,1.0);
    c.sync_sample_point = lower_ascii(trim(c.sync_sample_point));
    if(c.sync_sample_point != "midpoint") c.sync_sample_point = "response";
    c.playback_poll_ms = std::clamp(c.playback_poll_ms,200,5000);
    c.lyrics_poll_ms = std::clamp(c.lyrics_poll_ms,700,10000);
    c.sync_offset_ms = std::clamp(c.sync_offset_ms,-3000,3000);
    c.track_change_poll_ms = std::clamp(c.track_change_poll_ms,30,500);
    c.track_change_sync_seconds = std::clamp(c.track_change_sync_seconds,0.2,5.0);
    c.lyrics_change_retry_ms = std::clamp(c.lyrics_change_retry_ms,50,1000);
    c.line_spacing = std::clamp(c.line_spacing,1,6);
    c.horizontal_padding = std::clamp(c.horizontal_padding,0,24);
    c.focus_r = std::clamp(c.focus_r,0,255);
    c.focus_g = std::clamp(c.focus_g,0,255);
    c.focus_b = std::clamp(c.focus_b,0,255);
    c.context_r = std::clamp(c.context_r,0,255);
    c.context_g = std::clamp(c.context_g,0,255);
    c.context_b = std::clamp(c.context_b,0,255);
    c.concurrent_r = std::clamp(c.concurrent_r,0,255);
    c.concurrent_g = std::clamp(c.concurrent_g,0,255);
    c.concurrent_b = std::clamp(c.concurrent_b,0,255);
    c.background_vocal_r = std::clamp(c.background_vocal_r,0,255);
    c.background_vocal_g = std::clamp(c.background_vocal_g,0,255);
    c.background_vocal_b = std::clamp(c.background_vocal_b,0,255);
    c.waiting_r = std::clamp(c.waiting_r,0,255);
    c.waiting_g = std::clamp(c.waiting_g,0,255);
    c.waiting_b = std::clamp(c.waiting_b,0,255);
    c.transition_r = std::clamp(c.transition_r,0,255);
    c.transition_g = std::clamp(c.transition_g,0,255);
    c.transition_b = std::clamp(c.transition_b,0,255);
    c.status_r = std::clamp(c.status_r,0,255);
    c.status_g = std::clamp(c.status_g,0,255);
    c.status_b = std::clamp(c.status_b,0,255);
    c.primary_r = std::clamp(c.primary_r,0,255);
    c.primary_g = std::clamp(c.primary_g,0,255);
    c.primary_b = std::clamp(c.primary_b,0,255);
    c.secondary_r = std::clamp(c.secondary_r,0,255);
    c.secondary_g = std::clamp(c.secondary_g,0,255);
    c.secondary_b = std::clamp(c.secondary_b,0,255);
    c.background_r = std::clamp(c.background_r,0,255);
    c.background_g = std::clamp(c.background_g,0,255);
    c.background_b = std::clamp(c.background_b,0,255);
}
void save_config(const Config& c,const std::filesystem::path& path) {
    std::error_code ec;
    if(path.has_parent_path()) std::filesystem::create_directories(path.parent_path(),ec);
    std::ofstream f(path,std::ios::binary | std::ios::trunc);
    if(!f) return;
    f << "# Cider Terminal Lyrics v3.4 configuration\n" "# This file is live-reloaded while the app is running.\n" "# Edit + save it; most changes appear within config_reload_ms.\n" "# Every setting below documents its accepted values/range.\n\n" "# (string; Cider token with playback + lyrics scopes, blank = authorize automatically)\n" "apptoken=" << c.apptoken << "\n" "# (true,false)\n" "auto_authorize=" << (c.auto_authorize ? "true" : "false") << "\n\n" "# Cider API connection\n" "# (hostname or IP)\n" "api_host=" << c.api_host << "\n" "# (1-65535)\n" "api_port=" << c.api_port << "\n" "# (500-30000)\n" "connect_timeout_ms=" << c.connect_timeout_ms << "\n\n" "# Live config reload\n" "# (50-5000)\n" "config_reload_ms=" << c.config_reload_ms << "\n\n" "# Renderer\n" "# (30-144)\n" "fps=" << c.fps << "\n" "# (0.03-2.0)\n" "fade_seconds=" << c.fade_seconds << "\n" "# (0.02-0.6)\n" "letter_fade_seconds=" << c.letter_fade_seconds << "\n" "# (true,false)\n" "bold_text=" << (c.bold_text ? "true" : "false") << "\n" "# (true,false)\n" "letter_by_letter=" << (c.letter_by_letter ? "true" : "false") << "\n" "# (true,false)\n" "synchronized_output=" << (c.synchronized_output ? "true" : "false") << "\n" "# (8-64)\n" "color_steps=" << c.color_steps << "\n" "# (100-2000; legacy, viewport is sampled every frame)\n" "resize_poll_ms=" << c.resize_poll_ms << "\n\n" "# Main active lyric\n" "# (true,false)\n" "big_font=" << (c.big_font ? "true" : "false") << "\n" "# (0.1-3.0)\n" "big_font_scale=" << c.big_font_scale << "\n" "# (true,false; shrink to fit terminal before using normal text)\n" "big_font_auto_fit=" << (c.big_font_auto_fit ? "true" : "false") << "\n" "# (3x5,5x7)\n" "big_font_style=" << c.big_font_style << "\n" "# (0 or 0.1-3.0; 0 inherits big_font_scale)\n" "big_font_width_scale=" << c.big_font_width_scale << "\n" "big_font_height_scale=" << c.big_font_height_scale << "\n" "# (0-4; unscaled cells)\n" "big_font_letter_spacing=" << c.big_font_letter_spacing << "\n" "# (0-4; terminal rows)\n" "big_font_line_gap=" << c.big_font_line_gap << "\n" "# (true,false)\n" "lock_focus_center=" << (c.lock_focus_center ? "true" : "false") << "\n" "# (0.02-0.95)\n" "focus_dim_alpha=" << c.focus_dim_alpha << "\n" "# (0-24)\n" "horizontal_padding=" << c.horizontal_padding << "\n\n" "# Gray/history/future context\n" "# (true,false)\n" "context_auto=" << (c.context_auto ? "true" : "false") << "\n" "# (0-100; used when context_auto=false)\n" "context_before=" << c.context_before << "\n" "# (0-100; used when context_auto=false)\n" "context_after=" << c.context_after << "\n" "# (0-500; 0 = terminal-height limit only)\n" "context_max_lines=" << c.context_max_lines << "\n" "# (0-12)\n" "context_edge_margin=" << c.context_edge_margin << "\n" "# (0-8)\n" "context_focus_gap=" << c.context_focus_gap << "\n" "# (0.05-1.0)\n" "context_alpha=" << c.context_alpha << "\n" "# (packed,spread)\n" "context_layout=" << c.context_layout << "\n" "# (true,false; legacy compatibility only)\n" "context_spread=" << (c.context_spread ? "true" : "false") << "\n" "# (true,false)\n" "show_previous=" << (c.show_previous ? "true" : "false") << "\n" "# (true,false)\n" "show_next=" << (c.show_next ? "true" : "false") << "\n" "# (1-6)\n" "line_spacing=" << c.line_spacing << "\n\n" "# Concurrent/background/duet vocals\n" "# (true,false)\n" "multilayer_lyrics=" << (c.multilayer_lyrics ? "true" : "false") << "\n" "# (true,false)\n" "multilayer_auto_fit=" << (c.multilayer_auto_fit ? "true" : "false") << "\n" "# (0-24; only used when multilayer_auto_fit=false)\n" "max_active_layers=" << c.max_active_layers << "\n" "# (0.05-0.95)\n" "layer_alpha=" << c.layer_alpha << "\n" "# (0.10-1.0)\n" "concurrent_alpha=" << c.concurrent_alpha << "\n" "# (0-6)\n" "active_layer_gap=" << c.active_layer_gap << "\n" "# (0-4)\n" "active_layer_spacing=" << c.active_layer_spacing << "\n\n" "# Instrumental / waiting animation\n" "# (true,false)\n" "waiting_animation=" << (c.waiting_animation ? "true" : "false") << "\n" "# (0.2-8.0 seconds)\n" "waiting_min_gap=" << c.waiting_min_gap << "\n" "# (0.25-3.0 seconds)\n" "waiting_dot_period=" << c.waiting_dot_period << "\n" "# (0-4 rows)\n" "waiting_bounce_rows=" << c.waiting_bounce_rows << "\n" "# (0.08-1.5 seconds)\n" "waiting_explode_seconds=" << c.waiting_explode_seconds << "\n" "# (2-40 columns)\n" "waiting_explode_columns=" << c.waiting_explode_columns << "\n\n" "# Whole-window song-change animation\n" "# (match,none,fade,explode,grow,swipe_left,swipe_right,slide_left,slide_right,slide_up,slide_down,dissolve,ripple,curtain)\n" "song_transition_style=" << c.song_transition_style << "\n" "# (0.14-2.5 seconds; half for fade-out and half for fade-in)\n" "song_transition_seconds=" << c.song_transition_seconds << "\n\n" "# Normal line-change animation\n" "# (none,burst,wave,grow,swipe_left,swipe_right,slide_left,slide_right,slide_up,slide_down,dissolve,ripple,curtain)\n" "line_transition_style=" << c.line_transition_style << "\n" "# (0.08-1.5 seconds)\n" "line_transition_seconds=" << c.line_transition_seconds << "\n" "# (2-80 columns)\n" "line_transition_columns=" << c.line_transition_columns << "\n" "# (0-10 rows)\n" "line_transition_rows=" << c.line_transition_rows << "\n" "# (4-64 particles)\n" "line_transition_particles=" << c.line_transition_particles << "\n" "# (linear,smoothstep,smootherstep,ease_out_cubic,ease_in_out_cubic,ease_out_quint)\n" "line_transition_easing=" << c.line_transition_easing << "\n" "# (0.0-12.0 terminal cells; 0 = hard edge)\n" "transition_soft_edge_cells=" << c.transition_soft_edge_cells << "\n" "# (true,false)\n" "transition_motion_blur=" << (c.transition_motion_blur ? "true" : "false") << "\n" "# (0.0-1.0)\n" "transition_motion_blur_strength=" << c.transition_motion_blur_strength << "\n" "# (true,false; only slide_up/slide_down: morph inactive gray text into the large active lyric)\n" "vertical_slide_morph=" << (c.vertical_slide_morph ? "true" : "false") << "\n" "# (0.15-0.95; starting size of the large lyric during the vertical morph)\n" "vertical_slide_start_scale=" << c.vertical_slide_start_scale << "\n" "# (0.05-1.0; brightness of the small inactive text at the start of the morph)\n" "vertical_slide_source_alpha=" << c.vertical_slide_source_alpha << "\n" "# (0-8 rows; extra starting gap from the focused block)\n" "vertical_slide_source_gap=" << c.vertical_slide_source_gap << "\n\n" "# Role-specific RGB lyric colours (0-255 for all RGB settings)\n" "focus_r=" << c.focus_r << "\nfocus_g=" << c.focus_g << "\nfocus_b=" << c.focus_b << "\n" "context_r=" << c.context_r << "\ncontext_g=" << c.context_g << "\ncontext_b=" << c.context_b << "\n" "concurrent_r=" << c.concurrent_r << "\nconcurrent_g=" << c.concurrent_g << "\nconcurrent_b=" << c.concurrent_b << "\n" "background_vocal_r=" << c.background_vocal_r << "\nbackground_vocal_g=" << c.background_vocal_g << "\nbackground_vocal_b=" << c.background_vocal_b << "\n" "waiting_r=" << c.waiting_r << "\nwaiting_g=" << c.waiting_g << "\nwaiting_b=" << c.waiting_b << "\n" "transition_r=" << c.transition_r << "\ntransition_g=" << c.transition_g << "\ntransition_b=" << c.transition_b << "\n" "status_r=" << c.status_r << "\nstatus_g=" << c.status_g << "\nstatus_b=" << c.status_b << "\n\n" "# Playback synchronization\n" "layer_transition_style=" << c.layer_transition_style << "\n" "layer_transition_seconds=" << c.layer_transition_seconds << "\n" "layer_explode_columns=" << c.layer_explode_columns << "\n" "layer_explode_rows=" << c.layer_explode_rows << "\n" "layer_fade_seconds=" << c.layer_fade_seconds << "\n" "# (-3000..3000 milliseconds; positive = lyrics earlier)\n" "sync_offset_ms=" << c.sync_offset_ms << "\n" "# (30-1000 milliseconds; 50 recommended for pause/resume accuracy)\n" "sync_poll_ms=" << c.sync_poll_ms << "\n" "# (0-80 milliseconds)\n" "sync_deadzone_ms=" << c.sync_deadzone_ms << "\n" "# (100-2000 milliseconds)\n" "sync_seek_threshold_ms=" << c.sync_seek_threshold_ms << "\n" "# (10-1000 milliseconds; legacy compatibility, observations are not rejected)\n" "sync_max_rtt_ms=" << c.sync_max_rtt_ms << "\n" "# (0.10-1.0)\n" "sync_correction=" << c.sync_correction << "\n" "# (response,midpoint; response is recommended for Cider)\n" "sync_sample_point=" << c.sync_sample_point << "\n" "# (true,false; legacy setting; state changes always re-anchor)\n" "sync_resync_on_state_change=" << (c.sync_resync_on_state_change ? "true" : "false") << "\n" "# (30-500 milliseconds; temporary fast sampling after song changes)\n" "track_change_poll_ms=" << c.track_change_poll_ms << "\n" "# (0.2-5.0 seconds)\n" "track_change_sync_seconds=" << c.track_change_sync_seconds << "\n" "# (50-1000 milliseconds; retry cadence while new-song lyrics are loading)\n" "lyrics_change_retry_ms=" << c.lyrics_change_retry_ms << "\n" "# (200-5000 milliseconds; legacy compatibility)\n" "playback_poll_ms=" << c.playback_poll_ms << "\n" "# (700-10000 milliseconds; steady-state lyric refresh)\n" "lyrics_poll_ms=" << c.lyrics_poll_ms << "\n\n" "# Terminal / fallback behavior\n" "# (true,false)\n" "estimate_unsynced=" << (c.estimate_unsynced ? "true" : "false") << "\n" "# (true,false)\n" "alternate_screen=" << (c.alternate_screen ? "true" : "false") << "\n" "# (true,false; true preserves terminal acrylic/transparency)\n" "use_terminal_background=" << (c.use_terminal_background ? "true" : "false") << "\n" "background_r=" << c.background_r << "\nbackground_g=" << c.background_g << "\nbackground_b=" << c.background_b << "\n" "# (1-3; legacy compatibility, does not duplicate characters)\n" "text_scale=" << c.text_scale << "\n\n" "# Legacy color aliases (kept for old configs; role-specific colors above are used for rendering)\n" "primary_r=" << c.primary_r << "\nprimary_g=" << c.primary_g << "\nprimary_b=" << c.primary_b << "\n" "secondary_r=" << c.secondary_r << "\nsecondary_g=" << c.secondary_g << "\nsecondary_b=" << c.secondary_b << "\n";
    f.close();
#ifndef _WIN32
    chmod(path.string().c_str(),S_IRUSR | S_IWUSR);
#endif
}
double finite_number(const std::string& text) {
    size_t consumed = 0;
    const double value = std::stod(text,&consumed);
    if(!std::isfinite(value) || consumed != text.size()) throw std::invalid_argument("Invalid finite number");
    return value;
}
Config load_config(const std::filesystem::path& path,bool create_if_missing) {
    Config c;
    std::ifstream f(path,std::ios::binary);
    if(!f) {
        if(create_if_missing) save_config(c,path);
        return c;
    }
    std::string line;
    while(std::getline(f,line)) {
        if(!line.empty() && line.back() == '\r') line.pop_back();
        line = trim(line);
        if(line.empty() || line[0] == '#' || line[0] == ';') continue;
        size_t eq = line.find('=');
        if(eq == std::string::npos) continue;
        std::string key = lower_ascii(trim(line.substr(0,eq)));
        std::string value = trim(line.substr(eq + 1));
        try {
            if(key == "apptoken") c.apptoken = value;
            else if(key == "auto_authorize") c.auto_authorize = parse_bool_text(value,c.auto_authorize);
            else if(key == "api_host") c.api_host = value;
            else if(key == "api_port") c.api_port = std::stoi(value);
            else if(key == "connect_timeout_ms") c.connect_timeout_ms = std::stoi(value);
            else if(key == "fps") c.fps = std::stoi(value);
            else if(key == "fade_seconds") c.fade_seconds = finite_number(value);
            else if(key == "letter_fade_seconds") c.letter_fade_seconds = finite_number(value);
            else if(key == "text_scale") c.text_scale = std::stoi(value);
            else if(key == "big_font") c.big_font = parse_bool_text(value,c.big_font);
            else if(key == "big_font_style") c.big_font_style = value;
            else if(key == "big_font_width_scale") c.big_font_width_scale = finite_number(value);
            else if(key == "big_font_height_scale") c.big_font_height_scale = finite_number(value);
            else if(key == "big_font_letter_spacing") c.big_font_letter_spacing = std::stoi(value);
            else if(key == "big_font_line_gap") c.big_font_line_gap = std::stoi(value);
            else if(key == "big_font_auto_fit") c.big_font_auto_fit = parse_bool_text(value,c.big_font_auto_fit);
            else if(key == "big_font_scale") c.big_font_scale = finite_number(value);
            else if(key == "lock_focus_center") c.lock_focus_center = parse_bool_text(value,c.lock_focus_center);
            else if(key == "context_auto") c.context_auto = parse_bool_text(value,c.context_auto);
            else if(key == "context_before") c.context_before = std::stoi(value);
            else if(key == "context_after") c.context_after = std::stoi(value);
            else if(key == "context_max_lines") c.context_max_lines = std::stoi(value);
            else if(key == "context_edge_margin") c.context_edge_margin = std::stoi(value);
            else if(key == "context_focus_gap") c.context_focus_gap = std::stoi(value);
            else if(key == "context_alpha") c.context_alpha = finite_number(value);
            else if(key == "context_layout") c.context_layout = value;
            else if(key == "context_spread") c.context_spread = parse_bool_text(value,c.context_spread);
            else if(key == "focus_dim_alpha") c.focus_dim_alpha = finite_number(value);
            else if(key == "layer_alpha") c.layer_alpha = finite_number(value);
            else if(key == "concurrent_alpha") c.concurrent_alpha = finite_number(value);
            else if(key == "multilayer_lyrics") c.multilayer_lyrics = parse_bool_text(value,c.multilayer_lyrics);
            else if(key == "multilayer_auto_fit") c.multilayer_auto_fit = parse_bool_text(value,c.multilayer_auto_fit);
            else if(key == "max_active_layers") c.max_active_layers = std::stoi(value);
            else if(key == "active_layer_gap") c.active_layer_gap = std::stoi(value);
            else if(key == "active_layer_spacing") c.active_layer_spacing = std::stoi(value);
            else if(key == "synchronized_output") c.synchronized_output = parse_bool_text(value,c.synchronized_output);
            else if(key == "color_steps") c.color_steps = std::stoi(value);
            else if(key == "resize_poll_ms") c.resize_poll_ms = std::stoi(value);
            else if(key == "config_reload_ms") c.config_reload_ms = std::stoi(value);
            else if(key == "bold_text") c.bold_text = parse_bool_text(value,c.bold_text);
            else if(key == "waiting_animation") c.waiting_animation = parse_bool_text(value,c.waiting_animation);
            else if(key == "waiting_min_gap") c.waiting_min_gap = finite_number(value);
            else if(key == "waiting_dot_period") c.waiting_dot_period = finite_number(value);
            else if(key == "waiting_bounce_rows") c.waiting_bounce_rows = std::stoi(value);
            else if(key == "waiting_explode_seconds") c.waiting_explode_seconds = finite_number(value);
            else if(key == "waiting_explode_columns") c.waiting_explode_columns = std::stoi(value);
            else if(key == "song_transition_style") c.song_transition_style = value;
            else if(key == "song_transition_seconds") c.song_transition_seconds = finite_number(value);
            else if(key == "line_transition_style") c.line_transition_style = value;
            else if(key == "line_transition_seconds") c.line_transition_seconds = finite_number(value);
            else if(key == "line_transition_columns") c.line_transition_columns = std::stoi(value);
            else if(key == "line_transition_rows") c.line_transition_rows = std::stoi(value);
            else if(key == "line_transition_particles") c.line_transition_particles = std::stoi(value);
            else if(key == "line_transition_easing") c.line_transition_easing = value;
            else if(key == "transition_soft_edge_cells") c.transition_soft_edge_cells = finite_number(value);
            else if(key == "transition_motion_blur") c.transition_motion_blur = parse_bool_text(value,c.transition_motion_blur);
            else if(key == "transition_motion_blur_strength") c.transition_motion_blur_strength = finite_number(value);
            else if(key == "vertical_slide_morph") c.vertical_slide_morph = parse_bool_text(value,c.vertical_slide_morph);
            else if(key == "vertical_slide_start_scale") c.vertical_slide_start_scale = finite_number(value);
            else if(key == "vertical_slide_source_alpha") c.vertical_slide_source_alpha = finite_number(value);
            else if(key == "vertical_slide_source_gap") c.vertical_slide_source_gap = std::stoi(value);
            else if(key == "layer_transition_style") c.layer_transition_style = value;
            else if(key == "layer_transition_seconds") c.layer_transition_seconds = finite_number(value);
            else if(key == "layer_explode_columns") c.layer_explode_columns = finite_number(value);
            else if(key == "layer_explode_rows") c.layer_explode_rows = finite_number(value);
            else if(key == "layer_fade_seconds") c.layer_fade_seconds = finite_number(value);
            else if(key == "sync_poll_ms") c.sync_poll_ms = std::stoi(value);
            else if(key == "sync_deadzone_ms") c.sync_deadzone_ms = std::stoi(value);
            else if(key == "sync_seek_threshold_ms") c.sync_seek_threshold_ms = std::stoi(value);
            else if(key == "sync_max_rtt_ms") c.sync_max_rtt_ms = std::stoi(value);
            else if(key == "sync_correction") c.sync_correction = finite_number(value);
            else if(key == "sync_sample_point") c.sync_sample_point = value;
            else if(key == "sync_resync_on_state_change") c.sync_resync_on_state_change = parse_bool_text(value,c.sync_resync_on_state_change);
            else if(key == "playback_poll_ms") c.playback_poll_ms = std::stoi(value);
            else if(key == "lyrics_poll_ms") c.lyrics_poll_ms = std::stoi(value);
            else if(key == "sync_offset_ms") c.sync_offset_ms = std::stoi(value);
            else if(key == "track_change_poll_ms") c.track_change_poll_ms = std::stoi(value);
            else if(key == "track_change_sync_seconds") c.track_change_sync_seconds = finite_number(value);
            else if(key == "lyrics_change_retry_ms") c.lyrics_change_retry_ms = std::stoi(value);
            else if(key == "letter_by_letter") c.letter_by_letter = parse_bool_text(value,c.letter_by_letter);
            else if(key == "estimate_unsynced") c.estimate_unsynced = parse_bool_text(value,c.estimate_unsynced);
            else if(key == "show_previous") c.show_previous = parse_bool_text(value,c.show_previous);
            else if(key == "show_next") c.show_next = parse_bool_text(value,c.show_next);
            else if(key == "line_spacing") c.line_spacing = std::stoi(value);
            else if(key == "horizontal_padding") c.horizontal_padding = std::stoi(value);
            else if(key == "alternate_screen") c.alternate_screen = parse_bool_text(value,c.alternate_screen);
            else if(key == "use_terminal_background") c.use_terminal_background = parse_bool_text(value,c.use_terminal_background);
            else if(key == "background_r") c.background_r = std::stoi(value);
            else if(key == "background_g") c.background_g = std::stoi(value);
            else if(key == "background_b") c.background_b = std::stoi(value);
            else if(key == "focus_r") c.focus_r = std::stoi(value);
            else if(key == "focus_g") c.focus_g = std::stoi(value);
            else if(key == "focus_b") c.focus_b = std::stoi(value);
            else if(key == "context_r") c.context_r = std::stoi(value);
            else if(key == "context_g") c.context_g = std::stoi(value);
            else if(key == "context_b") c.context_b = std::stoi(value);
            else if(key == "concurrent_r") c.concurrent_r = std::stoi(value);
            else if(key == "concurrent_g") c.concurrent_g = std::stoi(value);
            else if(key == "concurrent_b") c.concurrent_b = std::stoi(value);
            else if(key == "background_vocal_r") c.background_vocal_r = std::stoi(value);
            else if(key == "background_vocal_g") c.background_vocal_g = std::stoi(value);
            else if(key == "background_vocal_b") c.background_vocal_b = std::stoi(value);
            else if(key == "waiting_r") c.waiting_r = std::stoi(value);
            else if(key == "waiting_g") c.waiting_g = std::stoi(value);
            else if(key == "waiting_b") c.waiting_b = std::stoi(value);
            else if(key == "transition_r") c.transition_r = std::stoi(value);
            else if(key == "transition_g") c.transition_g = std::stoi(value);
            else if(key == "transition_b") c.transition_b = std::stoi(value);
            else if(key == "status_r") c.status_r = std::stoi(value);
            else if(key == "status_g") c.status_g = std::stoi(value);
            else if(key == "status_b") c.status_b = std::stoi(value);
            else if(key == "primary_r") c.primary_r = std::stoi(value);
            else if(key == "primary_g") c.primary_g = std::stoi(value);
            else if(key == "primary_b") c.primary_b = std::stoi(value);
            else if(key == "secondary_r") c.secondary_r = std::stoi(value);
            else if(key == "secondary_g") c.secondary_g = std::stoi(value);
            else if(key == "secondary_b") c.secondary_b = std::stoi(value);
        } catch(...) {
        }
    }
    clamp_config(c);
    return c;
}
void set_api_endpoint(const Config& c) {
    std::lock_guard<std::mutex> lock(g_api_mutex);
    g_api.host = c.api_host;
    g_api.port = c.api_port;
    g_api.timeout_ms = c.connect_timeout_ms;
}
class Json {
public:
    using array = std::vector<Json>;
    using object = std::map<std::string,Json>;
    using value = std::variant<std::nullptr_t,bool,double,std::string,array,object>;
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
        if(!is_object()) return nullptr;
        const auto& o = std::get<object>(v_);
        auto it = o.find(key);
        return it == o.end() ? nullptr : &it->second;
    }
private:
    value v_;
};
void append_utf8(std::string& out,unsigned codepoint) {
    if(codepoint <= 0x7F) out.push_back(static_cast<char>(codepoint));
    else if(codepoint <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if(codepoint <= 0xFFFF) {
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
        if(i_ != s_.size()) throw std::runtime_error("trailing JSON data");
        return v;
    }
private:
    const std::string& s_;
    size_t i_ = 0;
    void skip_ws() { while(i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_; }
    bool consume(char c) { skip_ws(); if(i_ < s_.size() && s_[i_] == c) { ++i_; return true; } return false; }
    char peek() { skip_ws(); return i_ < s_.size() ? s_[i_] : '\0'; }
    Json parse_value() {
        skip_ws();
        if(i_ >= s_.size()) throw std::runtime_error("unexpected end of JSON");
        char c = s_[i_];
        if(c == '{') return parse_object();
        if(c == '[') return parse_array();
        if(c == '"') return Json(parse_string());
        if(c == 't') { expect("true"); return Json(true); }
        if(c == 'f') { expect("false"); return Json(false); }
        if(c == 'n') { expect("null"); return Json(nullptr); }
        if(c == '-' || std::isdigit(static_cast<unsigned char>(c))) return Json(parse_number());
        throw std::runtime_error("bad JSON value");
    }
    void expect(const char* word) {
        size_t n = std::strlen(word);
        if(s_.compare(i_,n,word) != 0) throw std::runtime_error("bad JSON literal");
        i_ += n;
    }
    Json parse_object() {
        if(!consume('{')) throw std::runtime_error("expected {");
        Json::object o;
        skip_ws();
        if(consume('}')) return Json(std::move(o));
        for(;;) {
            if(peek() != '"') throw std::runtime_error("expected object key");
            std::string key = parse_string();
            if(!consume(':')) throw std::runtime_error("expected :");
            o.emplace(std::move(key),parse_value());
            if(consume('}')) break;
            if(!consume(',')) throw std::runtime_error("expected ,");
        }
        return Json(std::move(o));
    }
    Json parse_array() {
        if(!consume('[')) throw std::runtime_error("expected [");
        Json::array a;
        skip_ws();
        if(consume(']')) return Json(std::move(a));
        for(;;) {
            a.push_back(parse_value());
            if(consume(']')) break;
            if(!consume(',')) throw std::runtime_error("expected ,");
        }
        return Json(std::move(a));
    }
    static unsigned hex4(const std::string& s,size_t pos) {
        unsigned v = 0;
        for(int k = 0; k < 4; ++k) {
            char c = s[pos + static_cast<size_t>(k)];
            v <<= 4;
            if(c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if(c >= 'a' && c <= 'f') v |= static_cast<unsigned>(10 + c - 'a');
            else if(c >= 'A' && c <= 'F') v |= static_cast<unsigned>(10 + c - 'A');
            else throw std::runtime_error("bad unicode escape");
        }
        return v;
    }
    std::string parse_string() {
        if(!consume('"')) throw std::runtime_error("expected string");
        std::string out;
        while(i_ < s_.size()) {
            char c = s_[i_++];
            if(c == '"') return out;
            if(c == '\\') {
                if(i_ >= s_.size()) throw std::runtime_error("bad escape");
                char e = s_[i_++];
                switch(e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if(i_ + 4 > s_.size()) throw std::runtime_error("short unicode escape");
                        unsigned cp = hex4(s_,i_); i_ += 4;
                        if(cp >= 0xD800 && cp <= 0xDBFF && i_ + 6 <= s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
                            unsigned low = hex4(s_,i_ + 2);
                            if(low >= 0xDC00 && low <= 0xDFFF) {
                                i_ += 6;
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                            }
                        }
                        append_utf8(out,cp);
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
        if(s_[i_] == '-') ++i_;
        while(i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
        if(i_ < s_.size() && s_[i_] == '.') { ++i_; while(i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_; }
        if(i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if(i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            while(i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
        }
        return finite_number(s_.substr(start,i_ - start));
    }
};
std::optional<Json> parse_json(const std::string& s) {
    try { return JsonParser(s).parse(); }
    catch(...) { return std::nullopt; }
}
std::string get_string(const Json* j,const std::string& key,const std::string& fallback = {}) {
    if(!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_string()) ? v->string() : fallback;
}
double get_number(const Json* j,const std::string& key,double fallback = 0.0) {
    if(!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_number()) ? v->number() : fallback;
}
bool get_bool(const Json* j,const std::string& key,bool fallback = false) {
    if(!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_bool()) ? v->boolean() : fallback;
}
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
bool send_all(socket_t s,const std::string& data) {
    size_t sent = 0;
    while(sent < data.size()) {
#ifdef _WIN32
        int n = send(s,data.data() + sent,static_cast<int>(data.size() - sent),0);
#else
        ssize_t n = send(s,data.data() + sent,data.size() - sent,0);
#endif
        if(n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}
std::optional<std::string> decode_chunked(const std::string& in) {
    std::string out;
    size_t p = 0;
    while(p < in.size()) {
        size_t eol = in.find("\r\n",p);
        if(eol == std::string::npos) return std::nullopt;
        std::string size_text = in.substr(p,eol - p);
        size_t semi = size_text.find(';');
        if(semi != std::string::npos) size_text.resize(semi);
        unsigned long n = 0;
        try { n = std::stoul(size_text,nullptr,16); }
        catch(...) { return std::nullopt; }
        p = eol + 2;
        if(n == 0) return out;
        if(p + n + 2 > in.size()) return std::nullopt;
        out.append(in,p,n);
        p += n;
        if(in.compare(p,2,"\r\n") != 0) return std::nullopt;
        p += 2;
    }
    return std::nullopt;
}
std::string last_socket_error_text() {
#ifdef _WIN32
    const int code = WSAGetLastError();
    char* msg = nullptr;
    DWORD n = FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,static_cast<DWORD>(code),0,reinterpret_cast<LPSTR>(&msg),0,nullptr);
    std::string out = "WSA " + std::to_string(code);
    if(n && msg) {
        std::string detail(msg,n);
        while(!detail.empty() && (detail.back() == '\r' || detail.back() == '\n' || detail.back() == ' ')) detail.pop_back();
        if(!detail.empty()) out += " (" + detail + ")";
    }
    if(msg) LocalFree(msg);
    return out;
#else
    return std::string(std::strerror(errno));
#endif
}
std::string endpoint_label() {
    const ApiEndpoint api = api_endpoint_snapshot();
    const bool needs_brackets = api.host.find(':') != std::string::npos && !(api.host.size() >= 2 && api.host.front() == '[' && api.host.back() == ']');
    return std::string("http://") + (needs_brackets ? "[" + api.host + "]" : api.host) + ":" + std::to_string(api.port);
}
bool connect_with_timeout(socket_t sock,const sockaddr* address,socklen_t length,int timeout_ms) {
#ifdef _WIN32
    u_long mode = 1;
    if(ioctlsocket(sock,FIONBIO,&mode) != 0) return false;
#else
    const int flags = fcntl(sock,F_GETFL,0);
    if(flags < 0 || fcntl(sock,F_SETFL,flags | O_NONBLOCK) < 0) return false;
#endif
    bool connected = connect(sock,address,length) == 0;
#ifdef _WIN32
    const bool pending = !connected && WSAGetLastError() == WSAEWOULDBLOCK;
#else
    const bool pending = !connected && errno == EINPROGRESS;
#endif
    if(pending) {
        fd_set writable,errors;
        FD_ZERO(&writable); FD_ZERO(&errors); FD_SET(sock,&writable); FD_SET(sock,&errors);
        timeval timeout{}; timeout.tv_sec = timeout_ms / 1000; timeout.tv_usec = (timeout_ms % 1000) * 1000;
        if(select(static_cast<int>(sock + 1),nullptr,&writable,&errors,&timeout) > 0) {
            int error = 0; socklen_t size = sizeof(error);
            connected = getsockopt(sock,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size) == 0 && error == 0;
        }
    }
#ifdef _WIN32
    mode = 0;
    if(ioctlsocket(sock,FIONBIO,&mode) != 0) return false;
#else
    if(fcntl(sock,F_SETFL,flags) < 0) return false;
#endif
    return connected;
}
std::optional<HttpResponse> http_request(const std::string& method,const std::string& path,const std::string& token,const std::string& body,int timeout_ms,const std::function<bool()>& cancelled) {
    g_http_error.clear();
    const ApiEndpoint api = api_endpoint_snapshot();
    if(timeout_ms < 0) timeout_ms = api.timeout_ms;
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* list = nullptr;
    const std::string port_text = std::to_string(api.port);
    int gai = getaddrinfo(api.host.c_str(),port_text.c_str(),&hints,&list);
    if(gai != 0 || !list) {
#ifdef _WIN32
        g_http_error = "Host resolution failed for " + api.host + " (getaddrinfo " + std::to_string(gai) + ")";
#else
        g_http_error = "Host resolution failed for " + api.host + ": " + std::string(gai_strerror(gai));
#endif
        return std::nullopt;
    }
    socket_t sock = kInvalidSocket;
    std::vector<std::string> attempts;
    for(addrinfo* ai = list; ai; ai = ai->ai_next) {
        socket_t candidate = socket(ai->ai_family,ai->ai_socktype,ai->ai_protocol);
        if(candidate == kInvalidSocket) continue;
#ifdef _WIN32
        DWORD timeout = static_cast<DWORD>(timeout_ms);
        setsockopt(candidate,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout));
        setsockopt(candidate,SOL_SOCKET,SO_SNDTIMEO,reinterpret_cast<const char*>(&timeout),sizeof(timeout));
#else
        timeval tv{};
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        setsockopt(candidate,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv));
        setsockopt(candidate,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof(tv));
#endif
        char numeric[NI_MAXHOST]{};
        if(getnameinfo(ai->ai_addr,static_cast<socklen_t>(ai->ai_addrlen),numeric,sizeof(numeric),nullptr,0,NI_NUMERICHOST) != 0) {
            std::strncpy(numeric,"?",sizeof(numeric) - 1);
        }
        if(connect_with_timeout(candidate,ai->ai_addr,static_cast<socklen_t>(ai->ai_addrlen),timeout_ms)) {
            sock = candidate;
            break;
        }
        attempts.push_back(std::string(numeric) + " -> " + last_socket_error_text());
        close_socket(candidate);
    }
    freeaddrinfo(list);
    if(sock == kInvalidSocket) {
        std::ostringstream e;
        e << "Could not connect to " << endpoint_label();
        if(!attempts.empty()) {
            e << " [";
            for(size_t i = 0; i < attempts.size(); ++i) {
                if(i) e << "; ";
                e << attempts[i];
            }
            e << ']';
        }
        g_http_error = e.str();
        return std::nullopt;
    }
    const bool host_needs_brackets = api.host.find(':') != std::string::npos && !(api.host.size() >= 2 && api.host.front() == '[' && api.host.back() == ']');
    const std::string host_header = host_needs_brackets ? "[" + api.host + "]" : api.host;
    std::ostringstream req;
    req << method << ' ' << path << " HTTP/1.1\r\n" << "Host: " << host_header << ':' << api.port << "\r\n" << "Accept: application/json\r\n" << "Accept-Encoding: identity\r\n" << "Connection: close\r\n";
    if(!token.empty()) req << "apptoken: " << token << "\r\n";
    if(!body.empty() || method == "POST" || method == "PUT" || method == "PATCH") {
        req << "Content-Type: application/json\r\n" << "Content-Length: " << body.size() << "\r\n";
    }
    req << "\r\n" << body;
    if(!send_all(sock,req.str())) {
        g_http_error = "Connected, but failed while sending the HTTP request: " + last_socket_error_text();
        close_socket(sock);
        return std::nullopt;
    }
    std::string raw;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    size_t body_start = std::string::npos;
    std::optional<size_t> content_length;
    bool chunked = false;
    char buf[8192];
    for(;;) {
        if(!g_running || (cancelled && cancelled())) { close_socket(sock); return std::nullopt; }
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if(remaining <= 0) { g_http_error = "HTTP response timed out"; close_socket(sock); return std::nullopt; }
        fd_set readable; FD_ZERO(&readable); FD_SET(sock,&readable);
        timeval wait{}; wait.tv_usec = static_cast<long>(std::min<std::int64_t>(50,remaining) * 1000);
        const int ready = select(static_cast<int>(sock + 1),&readable,nullptr,nullptr,&wait);
        if(ready == 0) continue;
        if(ready < 0) {
#ifndef _WIN32
            if(errno == EINTR) continue;
#endif
            g_http_error = last_socket_error_text(); close_socket(sock); return std::nullopt;
        }
#ifdef _WIN32
        int n = recv(sock,buf,static_cast<int>(sizeof(buf)),0);
#else
        ssize_t n = recv(sock,buf,sizeof(buf),0);
#endif
        if(n == 0) break;
        if(n < 0) {
            g_http_error = "Connected, but failed while receiving the HTTP response: " + last_socket_error_text();
            close_socket(sock);
            return std::nullopt;
        }
        raw.append(buf,static_cast<size_t>(n));
        if(raw.size() > 16 * 1024 * 1024) { g_http_error = "HTTP response exceeds 16 MiB"; close_socket(sock); return std::nullopt; }
        if(body_start == std::string::npos) {
            const size_t end = raw.find("\r\n\r\n");
            if(end != std::string::npos) {
                body_start = end + 4;
                std::istringstream headers(raw.substr(0,end));
                std::string header;
                while(std::getline(headers,header)) {
                    const size_t colon = header.find(':');
                    if(colon == std::string::npos) continue;
                    const std::string name = lower_ascii(trim(header.substr(0,colon))),value = lower_ascii(trim(header.substr(colon + 1)));
                    if(name == "content-length") { try { content_length = static_cast<size_t>(std::stoull(value)); } catch(...) { g_http_error = "Invalid HTTP content length"; close_socket(sock); return std::nullopt; } }
                    if(name == "transfer-encoding") chunked = value.find("chunked") != std::string::npos;
                }
            }
        }
        if(body_start != std::string::npos && ((!chunked && content_length && raw.size() - body_start >= *content_length) || (chunked && decode_chunked(raw.substr(body_start))))) break;
    }
    close_socket(sock);
    size_t split = raw.find("\r\n\r\n");
    if(split == std::string::npos) {
        g_http_error = "Cider accepted the connection but returned an invalid HTTP response";
        return std::nullopt;
    }
    std::string head = raw.substr(0,split);
    std::string payload = raw.substr(split + 4);
    std::istringstream hs(head);
    std::string status_line;
    std::getline(hs,status_line);
    if(!status_line.empty() && status_line.back() == '\r') status_line.pop_back();
    std::istringstream sl(status_line);
    std::string http_ver;
    HttpResponse response;
    sl >> http_ver >> response.status;
    if(response.status == 0) {
        g_http_error = "Cider returned an HTTP response with no valid status code";
        return std::nullopt;
    }
    std::string line;
    while(std::getline(hs,line)) {
        if(!line.empty() && line.back() == '\r') line.pop_back();
        size_t colon = line.find(':');
        if(colon == std::string::npos) continue;
        response.headers[lower_ascii(trim(line.substr(0,colon)))] = trim(line.substr(colon + 1));
    }
    auto te = response.headers.find("transfer-encoding");
    if(te != response.headers.end() && lower_ascii(te->second).find("chunked") != std::string::npos) {
        auto decoded = decode_chunked(payload);
        if(!decoded) {
            g_http_error = "Cider returned malformed chunked HTTP data";
            return std::nullopt;
        }
        response.body = std::move(*decoded);
    } else {
        if(content_length && payload.size() < *content_length) { g_http_error = "Incomplete HTTP response"; return std::nullopt; }
        if(content_length) payload.resize(*content_length);
        response.body = std::move(payload);
    }
    return response;
}
std::string api_error_message(const HttpResponse& r) {
    auto j = parse_json(r.body);
    if(!j) return "HTTP " + std::to_string(r.status);
    const Json* e = j->get("error");
    if(!e || !e->is_object()) return "HTTP " + std::to_string(r.status);
    std::string code = get_string(e,"code");
    std::string message = get_string(e,"message");
    if(!code.empty() && !message.empty()) return code + ": " + message;
    return !message.empty() ? message : (!code.empty() ? code : "HTTP " + std::to_string(r.status));
}
std::optional<double> number_from_any(const Json* obj,const std::vector<std::string>& keys) {
    if(!obj) return std::nullopt;
    for(const auto& key : keys) {
        const Json* v = obj->get(key);
        if(v && v->is_number()) return v->number();
    }
    return std::nullopt;
}
std::string string_from_any(const Json* obj,const std::vector<std::string>& keys) {
    if(!obj) return {};
    for(const auto& key : keys) {
        const Json* v = obj->get(key);
        if(v && v->is_string()) return v->string();
    }
    return {};
}
std::optional<Lyrics> parse_lyrics_payload(const std::string& body) {
    auto root = parse_json(body);
    if(!root) return std::nullopt;
    const Json* data = root->get("data");
    if(!data || !data->is_object()) return std::nullopt;
    Lyrics lyrics;
    lyrics.id = get_string(data,"id");
    const Json* source = data->get("source");
    lyrics.provider = get_string(source,"provider");
    lyrics.timing_type = get_string(source,"timingType","None");
    const Json* lines = data->get("lines");
    if(!lines || !lines->is_array()) return lyrics;
    for(const Json& item : lines->items()) {
        if(!item.is_object()) continue;
        LyricLine line;
        line.start = get_number(&item,"start",0.0);
        line.end = get_number(&item,"end",0.0);
        line.text = get_string(&item,"text");
        line.empty = get_bool(&item,"empty",line.text.empty());
        line.is_duet = get_bool(&item,"isDuet",false);
        line.is_background = get_bool(&item,"isBackground",false);
        line.song_part = get_string(&item,"songPart");
        const Json* words = item.get("words");
        if(words && words->is_array()) {
            for(const Json& wi : words->items()) {
                if(!wi.is_object()) continue;
                WordTiming w;
                w.text = string_from_any(&wi,{"text","word","value"});
                auto s = number_from_any(&wi,{"start","startTime","begin"});
                auto e = number_from_any(&wi,{"end","endTime","finish"});
                if(s) w.start = *s;
                if(e) w.end = *e;
                if(!w.text.empty() && s) line.words.push_back(std::move(w));
            }
        }
        lyrics.lines.push_back(std::move(line));
    }
    return lyrics;
}
void normalize_line_timings(Lyrics& lyrics,double duration,bool estimate_unsynced) {
    if(lyrics.lines.empty()) return;
    bool has_real_timing = false;
    for(const auto& line:lyrics.lines) if(line.start > 0.001 || line.end > 0.001) has_real_timing = true;
    std::stable_sort(lyrics.lines.begin(),lyrics.lines.end(),[](const LyricLine& a,const LyricLine& b){return a.start < b.start;});
    for(size_t i = 0; i < lyrics.lines.size(); ++i) {
        auto& line = lyrics.lines[i];
        std::stable_sort(line.words.begin(),line.words.end(),[](const WordTiming& a,const WordTiming& b){return a.start < b.start;});
        if(line.end <= line.start) {
            for(size_t j = i + 1; j < lyrics.lines.size(); ++j) {
                if(lyrics.lines[j].start > line.start) { line.end = lyrics.lines[j].start; break; }
            }
            if(line.end <= line.start && duration > line.start) line.end = duration;
        }
        for(size_t w = 0; w < line.words.size(); ++w) {
            if(line.words[w].end <= line.words[w].start) {
                if(w + 1 < line.words.size() && line.words[w + 1].start > line.words[w].start) line.words[w].end = line.words[w + 1].start;
                else if(line.end > line.words[w].start) line.words[w].end = line.end;
                else line.words[w].end = line.words[w].start + 0.25;
            }
        }
    }
    if(estimate_unsynced && !has_real_timing && duration > 1.0) {
        std::vector<size_t> visible;
        for(size_t i = 0; i < lyrics.lines.size(); ++i) if(!lyrics.lines[i].empty && !trim(lyrics.lines[i].text).empty()) visible.push_back(i);
        if(!visible.empty()) {
            const double start = std::min(4.0,duration * 0.04);
            const double usable = std::max(1.0,duration - start - std::min(4.0,duration * 0.03));
            const double slot = usable / static_cast<double>(visible.size());
            for(size_t n = 0; n < visible.size(); ++n) {
                auto& line = lyrics.lines[visible[n]];
                line.start = start + slot * static_cast<double>(n);
                line.end = start + slot * static_cast<double>(n + 1);
            }
        }
    }
}
std::optional<Playback> fetch_playback(const std::string& token) {
    const auto request_start = Clock::now();
    auto r = http_request("GET","/api/v2/playback",token);
    const auto request_end = Clock::now();
    if(!r || r->status != 200) return std::nullopt;
    auto root = parse_json(r->body);
    if(!root) return std::nullopt;
    const Json* data = root->get("data");
    if(!data) return std::nullopt;
    Playback p;
    p.observed_at = request_end;
    p.observation_rtt = std::chrono::duration<double>(request_end - request_start).count();
    p.state = get_string(data,"state","stopped");
    p.rate = get_number(data,"rate",1.0);
    const Json* now_playing = data->get("nowPlaying");
    p.track_id = string_from_any(now_playing,{"id","songId"});
    if(p.track_id.empty() && now_playing) p.track_id = get_string(now_playing->get("playParams"),"id");
    p.name = get_string(now_playing,"name");
    p.artist = get_string(now_playing,"artistName");
    p.album = get_string(now_playing,"albumName");
    const Json* time = data->get("time");
    auto current = number_from_any(time,{"currentTime"});
    if(!current) return std::nullopt;
    p.current = *current;
    p.metadata_current = *current;
    p.duration = get_number(time,"duration",get_number(now_playing,"durationInMillis",0.0) / 1000.0);
    const auto time_start = Clock::now();
    auto live_time = http_request("GET","/api/v2/playback/time",token);
    if(live_time && live_time->status == 200) {
        auto live_root = parse_json(live_time->body);
        const Json* live = live_root ? live_root->get("data") : nullptr;
        auto position = number_from_any(live,{"currentTime"});
        if(position && std::isfinite(*position) && *position >= 0.0) { p.current = *position; p.duration = get_number(live,"duration",p.duration); p.observed_at = Clock::now(); p.observation_rtt = std::chrono::duration<double>(p.observed_at - time_start).count(); }
    }
    if(!std::isfinite(p.current) || !std::isfinite(p.duration) || !std::isfinite(p.rate)) return std::nullopt;
    p.current = std::max(0.0,p.current);
    p.duration = std::max(0.0,p.duration);
    p.rate = std::clamp(p.rate,0.0,4.0);
    p.state = lower_ascii(p.state);
    if(p.state == "pause") p.state = "paused";
    else if(p.state == "stop") p.state = "stopped";
    else if(p.state == "play") p.state = "playing";
    if(p.state == "playing" && p.rate <= 0.0) p.rate = 1.0;
    return p;
}
enum class LyricsStatus { Ok,NoTrackOrLyrics,Unauthorized,Error };
struct LyricsFetch { LyricsStatus status = LyricsStatus::Error; std::optional<Lyrics> lyrics; std::string message; };
LyricsFetch fetch_lyrics(const std::string& token,const std::function<bool()>& cancelled = {}) {
    auto r = http_request("GET","/api/v2/lyrics/current?words=true",token,{},6000,cancelled);
    if(!r) return {LyricsStatus::Error,std::nullopt,"Cider connection failed"};
    if(r->status == 200) {
        auto lyrics = parse_lyrics_payload(r->body);
        if(!lyrics) return {LyricsStatus::Error,std::nullopt,"Could not parse Cider lyrics response"};
        return {LyricsStatus::Ok,std::move(lyrics),{}};
    }
    if(r->status == 404 || r->status == 504) return {LyricsStatus::NoTrackOrLyrics,std::nullopt,api_error_message(*r)};
    if(r->status == 401 || r->status == 403) return {LyricsStatus::Unauthorized,std::nullopt,api_error_message(*r)};
    return {LyricsStatus::Error,std::nullopt,api_error_message(*r)};
}
bool token_has_required_access(const std::string& token) {
    auto playback = http_request("GET","/api/v2/playback/state",token);
    if(!playback || playback->status != 200) return false;
    auto lyrics = http_request("GET","/api/v2/lyrics/current?words=false",token,{},6000);
    if(!lyrics) return false;
    return lyrics->status == 200 || lyrics->status == 404 || lyrics->status == 504;
}
std::optional<std::string> request_token() {
    std::cerr << "Cider needs permission for playback position + lyrics.\n" "Approve the request in Cider...\n";
    const std::string body = R"({"app_name":"Cider Terminal Lyrics","scopes":["playback","lyrics"]})";
    auto r = http_request("POST","/api/v2/auth/request",{},body,130000);
    if(!r) { std::cerr << "Could not reach Cider during authorization.\n"; return std::nullopt; }
    if(r->status != 200) { std::cerr << "Authorization failed: " << api_error_message(*r) << "\n"; return std::nullopt; }
    auto root = parse_json(r->body);
    if(!root) { std::cerr << "Authorization returned invalid JSON.\n"; return std::nullopt; }
    const Json* data = root->get("data");
    std::string token = get_string(data,"token");
    if(token.empty()) { std::cerr << "Authorization returned no token.\n"; return std::nullopt; }
    bool playback = false,lyrics = false;
    const Json* scopes = data ? data->get("scopes") : nullptr;
    if(scopes && scopes->is_array()) {
        for(const Json& scope : scopes->items()) if(scope.is_string()) {
            playback = playback || scope.string() == "playback";
            lyrics = lyrics || scope.string() == "lyrics";
        }
        if(!playback || !lyrics) {
            std::cerr << "The approved token is missing playback or lyrics scope.\n";
            return std::nullopt;
        }
    }
    return token;
}
std::optional<std::string> ensure_token(Config& config,const std::filesystem::path& config_path) {
    if(!config.apptoken.empty()) {
        if(token_has_required_access(config.apptoken)) return config.apptoken;
        std::cerr << "The apptoken in the config file was rejected by Cider.\n" << "Config: " << config_path.string() << "\n";
        if(!config.auto_authorize) return std::nullopt;
    } else if(!config.auto_authorize) {
        std::cerr << "No apptoken is configured. Add one to:\n" << config_path.string() << "\n";
        return std::nullopt;
    }
    auto requested = request_token();
    if(!requested) return std::nullopt;
    config.apptoken = *requested;
    save_config(config,config_path);
    std::cerr << "Saved the Cider apptoken to:\n" << config_path.string() << "\n";
    return requested;
}
std::string lyrics_signature(const Lyrics& lyrics) {
    if(lyrics.lines.empty()) return {};
    std::ostringstream signature;
    for(const auto& line : lyrics.lines) signature << line.text.size() << ':' << line.text << ':' << line.is_background << ':' << line.is_duet << ';';
    return signature.str();
}
std::string playback_track_key(const Playback& p) {
    if(!p.track_id.empty()) return "id:" + p.track_id;
    if(!p.name.empty() || !p.artist.empty()) {
        std::ostringstream s;
        s << "meta:" << p.name << '\x1f' << p.artist << '\x1f' << p.album;
        return s.str();
    }
    return {};
}
void sleep_interruptibly_until(Clock::time_point target) {
    while(g_running) {
        auto now = Clock::now();
        if(now >= target) return;
        auto remain = target - now;
        if(remain > std::chrono::milliseconds(50)) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        else std::this_thread::sleep_until(target);
    }
}
double playback_position(const Playback& playback,Clock::time_point sample,Clock::time_point now,double correction,const Config& config) {
    const double elapsed = std::max(0.0,std::chrono::duration<double>(now - sample).count());
    double position = playback.current;
    if(playback.state == "playing") {
        const double decay = std::max(0.08 / config.sync_correction,std::abs(correction) / std::max(0.05,playback.rate * 0.5));
        position += elapsed * playback.rate + correction * std::exp(-elapsed / decay);
    }
    return playback.duration > 0.0 ? std::clamp(position,0.0,playback.duration) : std::max(0.0,position);
}
bool apply_playback(SharedRuntime& shared,Playback fetched,Clock::time_point sample,double round_trip,const Config& config) {
    if(fetched.state == "playing" && fetched.rate <= 0.0) fetched.rate = 1.0;
    if(fetched.state != "stopped" && playback_track_key(fetched).empty() && !shared.track_key.empty()) {
        fetched.track_id = shared.playback.track_id;
        fetched.name = shared.playback.name;
        fetched.artist = shared.playback.artist;
        fetched.album = shared.playback.album;
    }
    const std::string key = playback_track_key(fetched);
    const bool was_pending = shared.playback.transition_pending;
    if(!shared.track_key.empty() && key != shared.track_key) {
        if(shared.pending_track_samples > 0 && shared.pending_track_key == key) ++shared.pending_track_samples;
        else { shared.pending_track_key = key; shared.pending_track_samples = 1; }
        shared.playback.transition_pending = true;
        shared.playback.track_change_pending = true;
        if(shared.pending_track_samples < 2) return !was_pending;
    } else { shared.pending_track_key.clear(); shared.pending_track_samples = 0; shared.playback.track_change_pending = false; }
    const double previous_position = playback_position(shared.playback,shared.playback_sample_time,sample,shared.clock_correction,config);
    const bool restarted = !key.empty() && key == shared.track_key && fetched.state != "stopped" && shared.playback.state != "stopped" && previous_position > 2.0 && fetched.current < 1.5 && previous_position - fetched.current > 2.0;
    if(restarted) {
        if(!shared.pending_restart) shared.pending_restart = sample;
        shared.playback.transition_pending = true;
        if(fetched.metadata_current >= 2.0 || std::chrono::duration<double>(sample - *shared.pending_restart).count() < 0.15) return !was_pending;
    }
    shared.pending_restart.reset();
    shared.pending_track_key.clear(); shared.pending_track_samples = 0;
    shared.playback.transition_pending = false;
    shared.playback.track_change_pending = false;
    const bool track_changed = key != shared.track_key;
    const bool state_changed = shared.have_playback && fetched.state != shared.playback.state;
    const bool continuous = shared.have_playback && !track_changed && !state_changed && fetched.state == "playing" && fetched.rate == shared.playback.rate;
    const double raw_position = fetched.current;
    const bool repeated = continuous && std::abs(raw_position - shared.last_raw_position) < 0.000001;
    shared.last_raw_position = raw_position;
    if(repeated) { shared.playback.duration = fetched.duration; return was_pending; }
    if(fetched.state == "playing" && config.sync_sample_point == "midpoint") fetched.current += (fetched.observation_rtt >= 0.0 ? fetched.observation_rtt : round_trip) * 0.5 * fetched.rate;
    const double error = previous_position - fetched.current;
    shared.clock_correction = 0.0;
    if(continuous && std::abs(error) * 1000.0 < config.sync_seek_threshold_ms) {
        if(std::abs(error) * 1000.0 <= config.sync_deadzone_ms) fetched.current = previous_position;
        else shared.clock_correction = error;
    }
    if(track_changed) {
        const bool same_recording = shared.lyrics && !fetched.name.empty() && !fetched.artist.empty() && fetched.name == shared.playback.name && fetched.artist == shared.playback.artist && fetched.album == shared.playback.album && std::abs(fetched.duration - shared.playback.duration) < 1.0;
        if(!restarted && !same_recording) {
            if(shared.lyrics) {
                shared.previous_lyrics_id = shared.lyrics->id;
                shared.previous_lyrics_signature = lyrics_signature(*shared.lyrics);
                auto& cache = shared.lyrics_cache;
                cache.erase(std::remove_if(cache.begin(),cache.end(),[&](const auto& item){return item.first == shared.track_key;}),cache.end());
                cache.emplace_back(shared.track_key,shared.lyrics);
                if(cache.size() > 8) cache.erase(cache.begin());
            }
            shared.lyrics.reset();
            for(const auto& item : shared.lyrics_cache) if(item.first == key) { shared.lyrics = item.second; break; }
        }
        shared.status = shared.lyrics ? "" : key.empty() ? "Waiting for a song…" : "Loading lyrics…";
        shared.last_track_change = sample;
        ++shared.track_generation;
    }
    shared.track_key = key;
    shared.playback = std::move(fetched);
    shared.have_playback = true;
    shared.playback_sample_time = sample;
    return track_changed || state_changed || was_pending;
}
void playback_worker(SharedRuntime& shared,ConfigStore& configs) {
    while(g_running) {
        const Config config = configs.snapshot();
        const auto start = Clock::now();
        auto fetched = fetch_playback(config.apptoken);
        const auto end = Clock::now();
        bool notify = false;
        Clock::time_point last_change;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            if(fetched) notify = apply_playback(shared,*fetched,fetched->observed_at,std::chrono::duration<double>(end - start).count(),config);
            last_change = shared.last_track_change;
        }
        if(notify) shared.cv.notify_all();
        const bool fast = std::chrono::duration<double>(end - last_change).count() < config.track_change_sync_seconds;
        sleep_interruptibly_until(start + std::chrono::milliseconds(fast ? std::min(config.track_change_poll_ms,config.sync_poll_ms) : config.sync_poll_ms));
    }
}
bool accept_lyrics(SharedRuntime& shared,Lyrics lyrics,const Config& config) {
    const std::string signature = lyrics_signature(lyrics);
    if(lyrics.lines.empty() || std::none_of(lyrics.lines.begin(),lyrics.lines.end(),[](const LyricLine& line){return !line.empty && !trim(line.text).empty();})) return false;
    if(shared.lyrics) return signature == lyrics_signature(*shared.lyrics);
    const bool previous_content = !shared.previous_lyrics_signature.empty() && signature == shared.previous_lyrics_signature;
    const bool previous_identity = lyrics.id.empty() || shared.previous_lyrics_id.empty() || lyrics.id == shared.previous_lyrics_id;
    if(previous_content && previous_identity) return false;
    normalize_line_timings(lyrics,shared.playback.duration,config.estimate_unsynced);
    for(auto& line : lyrics.lines) line.glyphs = build_glyph_schedule(line);
    shared.lyrics = std::make_shared<Lyrics>(std::move(lyrics));
    shared.status.clear();
    return true;
}
void lyrics_worker(SharedRuntime& shared,ConfigStore& configs) {
    while(g_running) {
        const Config config = configs.snapshot();
        std::uint64_t generation = 0;
        {
            std::unique_lock<std::mutex> lock(shared.mutex);
            generation = shared.track_generation;
            if(shared.track_key.empty() || shared.playback.transition_pending) { shared.cv.wait_for(lock,std::chrono::milliseconds(config.sync_poll_ms)); continue; }
        }
        auto cancelled = [&] { std::lock_guard<std::mutex> lock(shared.mutex); return shared.track_generation != generation || shared.playback.transition_pending; };
        auto result = fetch_lyrics(config.apptoken,cancelled);
        if(!g_running) break;
        bool loaded = false;
        bool settling = false;
        bool playing = false;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            if(generation != shared.track_generation || shared.playback.transition_pending) continue;
            settling = std::chrono::duration<double>(Clock::now() - shared.last_track_change).count() < config.track_change_sync_seconds;
            playing = shared.playback.state == "playing";
            if(result.status == LyricsStatus::Ok && result.lyrics) {
                const bool empty = std::none_of(result.lyrics->lines.begin(),result.lyrics->lines.end(),[](const LyricLine& line){return !line.empty && !trim(line.text).empty();});
                loaded = accept_lyrics(shared,std::move(*result.lyrics),config);
                if(!loaded && !shared.lyrics) shared.status = empty ? "No lyrics available" : "Loading lyrics…";
            } else if(result.status == LyricsStatus::NoTrackOrLyrics) {
                if(!shared.lyrics) shared.status = result.message.find("LYRICS_NOT_FOUND") != std::string::npos ? "No lyrics available" : "Loading lyrics…";
            } else if(result.status == LyricsStatus::Unauthorized) {
                if(!shared.lyrics) shared.status = "Cider token no longer has lyrics access";
            } else if(!result.message.empty() && !shared.lyrics) shared.status = result.message;
        }
        const int wait_ms = loaded ? config.lyrics_poll_ms : (playing || settling) ? config.lyrics_change_retry_ms : config.lyrics_poll_ms;
        std::unique_lock<std::mutex> lock(shared.mutex);
        shared.cv.wait_for(lock,std::chrono::milliseconds(wait_ms),[&] { return !g_running || shared.track_generation != generation || shared.playback.transition_pending; });
    }
}
std::vector<std::string> utf8_units(const std::string& s) {
    std::vector<std::string> out;
    out.reserve(s.size());
    for(size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t n = 1;
        if((c & 0xE0) == 0xC0) n = 2;
        else if((c & 0xF0) == 0xE0) n = 3;
        else if((c & 0xF8) == 0xF0) n = 4;
        if(i + n > s.size()) n = 1;
        out.push_back(s.substr(i,n));
        i += n;
    }
    return out;
}
std::vector<TimedGlyph> build_glyph_schedule(const LyricLine& line) {
    auto units = utf8_units(line.text);
    std::vector<size_t> offsets;
    offsets.reserve(units.size());
    size_t byte = 0;
    for(const auto& u : units) { offsets.push_back(byte); byte += u.size(); }
    std::vector<TimedGlyph> glyphs;
    glyphs.reserve(units.size());
    for(const auto& u : units) glyphs.push_back({u,line.start});
    if(line.words.empty() || units.empty()) return glyphs;
    bool any = false;
    size_t search_pos = 0;
    size_t previous_word_end = 0;
    double previous_end_time = line.start;
    for(const auto& word : line.words) {
        size_t pos = line.text.find(word.text,search_pos);
        if(pos == std::string::npos) continue;
        size_t end_pos = pos + word.text.size();
        any = true;
        for(size_t i = 0; i < offsets.size(); ++i) {
            if(offsets[i] >= previous_word_end && offsets[i] < pos) glyphs[i].onset = std::max(previous_end_time,word.start - 0.025);
        }
        std::vector<size_t> in_word;
        for(size_t i = 0; i < offsets.size(); ++i) if(offsets[i] >= pos && offsets[i] < end_pos) in_word.push_back(i);
        double duration = std::max(0.025,word.end - word.start);
        for(size_t n = 0; n < in_word.size(); ++n) {
            double f = (static_cast<double>(n) + 0.18) / std::max(1.0,static_cast<double>(in_word.size()));
            glyphs[in_word[n]].onset = word.start + duration * std::clamp(f,0.0,0.96);
        }
        previous_word_end = end_pos;
        previous_end_time = std::max(word.start,word.end);
        search_pos = end_pos;
    }
    if(!any) return {};
    for(size_t i = 0; i < offsets.size(); ++i) if(offsets[i] >= previous_word_end) glyphs[i].onset = previous_end_time;
    return glyphs;
}
}

#endif
