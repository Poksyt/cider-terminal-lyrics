#pragma once
// Types the whole app shares. Settings, lyrics, playback and the functions the other files need.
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
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netdb.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>
#endif
namespace cider {
using Clock = std::chrono::steady_clock;
// Every setting lives in this one table: type, name, default, min, max, comment, choices, and if 0 means "use the main value".
// The Config struct, the config file and the settings menu all come from this list.
// clang-format off
#define CIDER_CONFIG_FIELDS(X) \
X(std::string,apptoken,{},0,0,"Cider token with playback and lyrics scopes","",false) \
X(bool,auto_authorize,true,0,0,"","",false) \
X(std::string,api_host,"localhost",0,0,"Loopback only: localhost, 127.x.x.x or ::1; use a local secure tunnel for remote Cider","",false) \
X(int,api_port,10767,1,65535,"","",false) \
X(int,connect_timeout_ms,5000,500,30000,"","",false) \
X(std::string,look,"modern",0,0,"modern draws a framed player with track info and key hints; classic is the original full-screen view","modern|classic",false) \
X(std::string,view,"focus",0,0,"list scrolls through the song; focus shows the current line in big letters; compact is focus without the big font","list|focus|compact",false) \
X(std::string,list_alignment,"left",0,0,"","left|center",false) \
X(double,list_scroll_seconds,0.45,0.0,2.0,"How long the list view glides to the next line; 0 jumps instantly","",false) \
X(double,karaoke_glow,0.65,0.0,1.0,"Accent glow on the letters being sung right now; 0 disables it","",false) \
X(double,karaoke_glow_fade_seconds,0.35,0.05,2.0,"","",false) \
X(bool,show_sidebar,true,0,0,"Modern look: track info panel on the left","",false) \
X(bool,show_visualizer,true,0,0,"Modern look: audio visualizer in the sidebar","",false) \
X(std::string,visualizer_source,"cider",0,0,"cider listens to Cider only (Windows 10 2004+); system listens to everything on the default output. Linux always uses the PulseAudio/PipeWire monitor via parec","cider|system",false) \
X(std::string,album_art,"auto",0,0,"Modern look: cover art. auto picks kitty (kitty, WezTerm, Ghostty), sixel (Windows Terminal) or half-block pixels; sixel and blocks need Windows","auto|kitty|sixel|blocks|off",false) \
X(std::string,art_transition_style,"match",0,0,"How the album cover changes; match uses song_transition_style","match|none|fade|explode|grow|swipe_left|swipe_right|slide_left|slide_right|slide_up|slide_down|dissolve|ripple|curtain",false) \
X(double,art_transition_seconds,1.25,0.1,5.0,"How long the album cover takes to change","",false) \
X(bool,show_key_hints,true,0,0,"Modern look: key hints at the bottom","",false) \
X(bool,cider_branding,true,0,0,"Show the word Cider in the header and messages; off just says Lyrics","",false) \
X(int,seek_seconds,5,1,60,"Left and right arrow seek step","",false) \
X(int,accent_r,140,0,255,"Accent color for the frame, highlight bar and glow","",false) \
X(int,accent_g,92,0,255,"","",false) \
X(int,accent_b,255,0,255,"","",false) \
X(int,fps,60,30,144,"","",false) \
X(double,fade_seconds,0.20,0.03,2.0,"","",false) \
X(double,letter_fade_seconds,0.11,0.02,0.6,"","",false) \
X(bool,bold_text,true,0,0,"","",false) \
X(bool,letter_by_letter,true,0,0,"","",false) \
X(bool,big_font,true,0,0,"","",false) \
X(double,big_font_scale,1,0.1,3.0,"","",false) \
X(bool,big_font_auto_fit,true,0,0,"","",false) \
X(std::string,big_font_style,"5x7",0,0,"","3x5|5x7",false) \
X(double,big_font_width_scale,0,0.1,3.0,"","",true) \
X(double,big_font_height_scale,0,0.1,3.0,"","",true) \
X(int,big_font_letter_spacing,1,0,4,"","",false) \
X(int,big_font_line_gap,1,0,4,"","",false) \
X(bool,lock_focus_center,true,0,0,"true centers the focus; false positions it after the available history","",false) \
X(bool,context_auto,true,0,0,"","",false) \
X(int,context_before,2,0,100,"","",false) \
X(int,context_after,2,0,100,"","",false) \
X(int,context_max_lines,0,0,500,"","",false) \
X(int,context_edge_margin,1,0,12,"","",false) \
X(int,context_focus_gap,1,0,8,"","",false) \
X(double,context_alpha,0.46,0.05,1.0,"","",false) \
X(std::string,context_layout,"packed",0,0,"","packed|spread",false) \
X(bool,context_spread,false,0,0,"Compatibility alias for context_layout when context_layout is absent","",false) \
X(double,focus_dim_alpha,0.34,0.02,0.95,"","",false) \
X(double,layer_alpha,0.66,0.05,0.95,"","",false) \
X(double,concurrent_alpha,0.90,0.10,1.0,"","",false) \
X(bool,multilayer_lyrics,true,0,0,"","",false) \
X(std::string,layer_transition_style,"explode",0,0,"","none|explode|grow|dissolve|slide_left|slide_right|slide_up|slide_down|wave|burst|swipe_left|swipe_right|ripple|curtain",false) \
X(double,layer_transition_seconds,0.42,0.08,1.5,"","",false) \
X(double,layer_explode_columns,12.0,0.0,40.0,"","",false) \
X(double,layer_explode_rows,2.0,0.0,8.0,"","",false) \
X(double,layer_fade_seconds,0.16,0.02,0.8,"","",false) \
X(bool,multilayer_auto_fit,true,0,0,"","",false) \
X(int,max_active_layers,3,0,24,"0 means up to screen capacity; used when multilayer_auto_fit=false","",false) \
X(int,active_layer_gap,1,0,6,"","",false) \
X(int,active_layer_spacing,0,0,4,"","",false) \
X(int,horizontal_padding,4,0,24,"","",false) \
X(bool,alternate_screen,true,0,0,"","",false) \
X(bool,use_terminal_background,true,0,0,"","",false) \
X(int,background_r,0,0,255,"","",false) \
X(int,background_g,0,0,255,"","",false) \
X(int,background_b,0,0,255,"","",false) \
X(bool,synchronized_output,true,0,0,"","",false) \
X(int,color_steps,24,8,64,"","",false) \
X(int,resize_poll_ms,250,100,2000,"Viewport polling interval in milliseconds","",false) \
X(int,config_reload_ms,250,50,5000,"","",false) \
X(int,text_scale,1,1,3,"Compatibility alias for big_font_scale when big_font_scale is absent","",false) \
X(bool,show_previous,true,0,0,"","",false) \
X(bool,show_next,true,0,0,"","",false) \
X(int,line_spacing,1,1,6,"","",false) \
X(bool,waiting_animation,true,0,0,"","",false) \
X(double,waiting_min_gap,0.65,0.2,8.0,"","",false) \
X(double,waiting_dot_period,0.65,0.25,3.0,"","",false) \
X(int,waiting_bounce_rows,3,0,4,"","",false) \
X(double,waiting_explode_seconds,0.56,0.08,1.5,"","",false) \
X(int,waiting_explode_columns,11,2,40,"","",false) \
X(std::string,song_transition_style,"dissolve",0,0,"","match|none|fade|explode|grow|swipe_left|swipe_right|slide_left|slide_right|slide_up|slide_down|dissolve|ripple|curtain",false) \
X(double,song_transition_seconds,2.5,0.14,2.5,"","",false) \
X(std::string,line_transition_style,"slide_up",0,0,"","none|burst|wave|grow|swipe_left|swipe_right|slide_left|slide_right|slide_up|slide_down|dissolve|ripple|curtain",false) \
X(double,line_transition_seconds,0.34,0.08,1.5,"","",false) \
X(int,line_transition_columns,18,2,80,"","",false) \
X(int,line_transition_rows,3,0,10,"","",false) \
X(int,line_transition_particles,14,4,64,"","",false) \
X(std::string,line_transition_easing,"smootherstep",0,0,"","linear|smoothstep|smootherstep|ease_out_cubic|ease_in_out_cubic|ease_out_quint",false) \
X(double,transition_soft_edge_cells,2.5,0.0,12.0,"","",false) \
X(bool,transition_motion_blur,true,0,0,"","",false) \
X(double,transition_motion_blur_strength,0.42,0.0,1.0,"","",false) \
X(bool,vertical_slide_morph,true,0,0,"","",false) \
X(double,vertical_slide_start_scale,0.38,0.15,0.95,"","",false) \
X(double,vertical_slide_source_alpha,0.82,0.05,1.0,"","",false) \
X(int,vertical_slide_source_gap,1,0,8,"","",false) \
X(int,sync_poll_ms,50,30,1000,"","",false) \
X(int,sync_deadzone_ms,2,0,80,"","",false) \
X(int,sync_seek_threshold_ms,120,100,2000,"","",false) \
X(int,sync_max_rtt_ms,120,10,1000,"Maximum round-trip time used for midpoint compensation","",false) \
X(double,sync_correction,1.0,0.10,1.0,"","",false) \
X(std::string,sync_sample_point,"response",0,0,"","response|midpoint",false) \
X(bool,sync_resync_on_state_change,true,0,0,"","",false) \
X(int,playback_poll_ms,700,200,5000,"Maximum steady playback polling interval in milliseconds","",false) \
X(int,lyrics_poll_ms,1200,700,10000,"","",false) \
X(int,sync_offset_ms,0,-3000,3000,"Positive values show lyrics earlier, in milliseconds","",false) \
X(int,track_change_poll_ms,70,30,500,"","",false) \
X(double,track_change_sync_seconds,1.6,0.2,5.0,"","",false) \
X(int,lyrics_change_retry_ms,100,50,1000,"","",false) \
X(bool,estimate_unsynced,true,0,0,"","",false) \
X(int,focus_r,255,0,255,"","",false) \
X(int,focus_g,255,0,255,"","",false) \
X(int,focus_b,255,0,255,"","",false) \
X(int,context_r,145,0,255,"","",false) \
X(int,context_g,145,0,255,"","",false) \
X(int,context_b,145,0,255,"","",false) \
X(int,concurrent_r,215,0,255,"","",false) \
X(int,concurrent_g,225,0,255,"","",false) \
X(int,concurrent_b,255,0,255,"","",false) \
X(int,background_vocal_r,150,0,255,"","",false) \
X(int,background_vocal_g,170,0,255,"","",false) \
X(int,background_vocal_b,205,0,255,"","",false) \
X(int,waiting_r,200,0,255,"","",false) \
X(int,waiting_g,215,0,255,"","",false) \
X(int,waiting_b,255,0,255,"","",false) \
X(int,transition_r,255,0,255,"","",false) \
X(int,transition_g,185,0,255,"","",false) \
X(int,transition_b,110,0,255,"","",false) \
X(int,status_r,185,0,255,"","",false) \
X(int,status_g,185,0,255,"","",false) \
X(int,status_b,185,0,255,"","",false) \
X(int,primary_r,255,0,255,"Compatibility aliases: primary RGB supplies missing focus RGB; secondary RGB supplies missing context RGB","",false) \
X(int,primary_g,255,0,255,"","",false) \
X(int,primary_b,255,0,255,"","",false) \
X(int,secondary_r,150,0,255,"","",false) \
X(int,secondary_g,150,0,255,"","",false) \
X(int,secondary_b,150,0,255,"","",false) \
X(std::string,terminal_mode,"auto",0,0,"auto detects common terminals; basic uses ANSI 16-color without synchronized output; plain disables ANSI","auto|basic|truecolor|plain",false)
// clang-format on
struct Config {
#define CIDER_CONFIG_MEMBER(type, name, value, low, high, description, choices, zero) type name = value;
    CIDER_CONFIG_FIELDS(CIDER_CONFIG_MEMBER)
#undef CIDER_CONFIG_MEMBER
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
struct WordTiming {
    double start = 0.0;
    double end = 0.0;
    std::string text;
};
struct TimedGlyph {
    std::string text;
    double onset = 0.0;
    double duration = 0.0;
};
struct LyricLine {
    double start = 0.0;
    double end = 0.0;
    std::string text;
    bool empty = false;
    bool is_duet = false;
    bool is_background = false;
    std::vector<WordTiming> words;
    std::vector<TimedGlyph> glyphs;
    mutable bool glyphs_are_uniform = true;
    std::array<std::string, 2> layer_times;
};
struct Lyrics {
    std::string id;
    std::string signature;
    std::string timing_hash;
    std::string visual_key;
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
    std::string artwork_url;
    double observation_rtt = -1.0;
    Clock::time_point observed_at{};
    Clock::time_point motion_until{};
    bool transition_pending = false;
    bool end_pending = false;
    bool time_coherent = true;
    bool connection_lost = false;
    bool access_denied = false;
    std::string error_message;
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
    double previous_track_position = 0.0;
    double initial_track_position = 0.0;
    std::shared_ptr<const Lyrics> lyrics;
    std::vector<std::pair<std::string, std::shared_ptr<const Lyrics>>> lyrics_cache;
    std::vector<std::string> recent_track_ids;
    std::string previous_lyrics_signature;
    std::string status = "Waiting for a song…";
    std::string track_key;
    std::string pending_track_key;
    int pending_track_samples = 0;
    std::optional<Clock::time_point> pending_restart;
    std::uint64_t track_generation = 0;
    std::uint64_t request_epoch = 0;
    std::string candidate_lyrics_signature;
    int candidate_lyrics_samples = 0;
    Clock::time_point last_track_change = Clock::now() - std::chrono::hours(1);
    bool poll_now = false;
};
extern std::atomic<bool> g_running;
extern thread_local std::string g_http_error;
void on_signal(int);
std::string trim(std::string s);
std::string lower_ascii(std::string s);
std::filesystem::path config_file_path();
void clamp_config(Config& c);
using ConfigMember = std::variant<int Config::*, double Config::*, bool Config::*, std::string Config::*>;
struct ConfigField {
    const char* key;
    ConfigMember member;
    double minimum, maximum;
    const char* description;
    const char* choices;
    bool allow_zero;
};
const std::vector<ConfigField>& config_schema();
std::string config_value_text(const Config& c, const ConfigField& field);
// If keys is empty it only makes the file when it's missing. Otherwise it changes just those keys and keeps the rest.
bool save_config(const Config& c, const std::filesystem::path& path, const std::vector<std::string>& keys = {},
                 const std::string& expected_token = {});
Config load_config(const std::filesystem::path& path, bool create_if_missing = true, const Config* fallback = nullptr);
void set_api_endpoint(const Config& c);
std::optional<HttpResponse> http_request(const std::string& method, const std::string& path,
                                         const std::string& token = {}, const std::string& body = {},
                                         int timeout_ms = -1, const std::function<bool()>& cancelled = {});
std::string endpoint_label();
std::string api_error_message(const HttpResponse& r);
std::optional<std::string> ensure_token(Config& config, const std::filesystem::path& path);
std::optional<Lyrics> parse_lyrics_payload(const std::string& body);
void normalize_line_timings(Lyrics& lyrics, double duration, bool estimate_unsynced);
std::vector<std::string> utf8_units(const std::string& s);
std::vector<TimedGlyph> build_glyph_schedule(const LyricLine& line);
std::string playback_track_key(const Playback& p);
double sync_decay_seconds(double correction, double rate, const Config& config);
double playback_position(const Playback& playback, Clock::time_point sample, Clock::time_point now, double correction,
                         const Config& config);
bool apply_playback(SharedRuntime& shared, Playback fetched, Clock::time_point sample, double round_trip,
                    const Config& config);
void playback_worker(SharedRuntime& shared, ConfigStore& configs);
void lyrics_worker(SharedRuntime& shared, ConfigStore& configs);
struct ApiEndpoint {
    std::string host = "localhost";
    int port = 10767;
    int timeout_ms = 5000;
};
extern thread_local std::optional<ApiEndpoint> g_request_endpoint;
struct ConfigDiagnostic {
    size_t line;
    std::string key, value, reason;
};
extern thread_local std::vector<ConfigDiagnostic> g_config_diagnostics;
std::string terminal_text(std::string s);
void append_utf8(std::string& out, std::uint32_t cp);

// text.cpp: UTF8 helpers and how many cells some text takes up.
uint32_t utf8_codepoint(const std::string& u);
bool cp_in(uint32_t cp, uint32_t a, uint32_t b);
int unicode_cell_width(const std::string& u);
int text_cell_width(const std::string& s);
std::string utf8_clip_cells(const std::string& s, int max_cells);

// config.cpp: careful number reading, the JSON reader uses it too.
double finite_number(const std::string& text);

} // namespace cider
