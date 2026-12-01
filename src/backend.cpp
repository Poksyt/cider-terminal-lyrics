#ifndef CIDER_BACKEND_TYPES
#define CIDER_BACKEND_TYPES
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
#  include <sys/file.h>
#  include <poll.h>
#  include <unistd.h>
#  include <fcntl.h>
#endif
namespace cider {
using Clock = std::chrono::steady_clock;
#define CIDER_CONFIG_FIELDS(X) \
X(std::string,apptoken,{},0,0,"Cider token with playback and lyrics scopes","",false) \
X(bool,auto_authorize,true,0,0,"","",false) \
X(std::string,api_host,"localhost",0,0,"Loopback only: localhost, 127.x.x.x or ::1; use a local secure tunnel for remote Cider","",false) \
X(int,api_port,10767,1,65535,"","",false) \
X(int,connect_timeout_ms,5000,500,30000,"","",false) \
X(std::string,look,"modern",0,0,"modern draws a framed player with track info and key hints; classic is the original full-screen view","modern|classic",false) \
X(std::string,view,"list",0,0,"list scrolls through the song; focus shows the current line in big letters; compact is focus without the big font","list|focus|compact",false) \
X(std::string,list_alignment,"left",0,0,"","left|center",false) \
X(double,list_scroll_seconds,0.45,0.0,2.0,"How long the list view glides to the next line; 0 jumps instantly","",false) \
X(double,karaoke_glow,0.65,0.0,1.0,"Accent glow on the letters being sung right now; 0 disables it","",false) \
X(double,karaoke_glow_fade_seconds,0.35,0.05,2.0,"","",false) \
X(bool,show_sidebar,true,0,0,"Modern look: track info panel on the left","",false) \
X(bool,show_visualizer,true,0,0,"Modern look: audio visualizer in the sidebar","",false) \
X(std::string,visualizer_source,"cider",0,0,"cider listens to Cider only (Windows 10 2004+); system listens to everything on the default output. Linux always uses the PulseAudio/PipeWire monitor via parec","cider|system",false) \
X(std::string,album_art,"auto",0,0,"Modern look: cover art. auto picks kitty (kitty, WezTerm, Ghostty), sixel (Windows Terminal) or half-block pixels; sixel and blocks need Windows","auto|kitty|sixel|blocks|off",false) \
X(bool,show_key_hints,true,0,0,"Modern look: key hints at the bottom","",false) \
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
X(double,waiting_dot_period,0.85,0.25,3.0,"","",false) \
X(int,waiting_bounce_rows,2,0,4,"","",false) \
X(double,waiting_explode_seconds,0.36,0.08,1.5,"","",false) \
X(int,waiting_explode_columns,11,2,40,"","",false) \
X(std::string,song_transition_style,"match",0,0,"","match|none|fade|explode|grow|swipe_left|swipe_right|slide_left|slide_right|slide_up|slide_down|dissolve|ripple|curtain",false) \
X(double,song_transition_seconds,0.70,0.14,2.5,"","",false) \
X(std::string,line_transition_style,"burst",0,0,"","none|burst|wave|grow|swipe_left|swipe_right|slide_left|slide_right|slide_up|slide_down|dissolve|ripple|curtain",false) \
X(double,line_transition_seconds,0.34,0.08,1.5,"","",false) \
X(int,line_transition_columns,18,2,80,"","",false) \
X(int,line_transition_rows,3,0,10,"","",false) \
X(int,line_transition_particles,14,4,64,"","",false) \
X(std::string,line_transition_easing,"ease_in_out_cubic",0,0,"","linear|smoothstep|smootherstep|ease_out_cubic|ease_in_out_cubic|ease_out_quint",false) \
X(double,transition_soft_edge_cells,2.5,0.0,12.0,"","",false) \
X(bool,transition_motion_blur,true,0,0,"","",false) \
X(double,transition_motion_blur_strength,0.42,0.0,1.0,"","",false) \
X(bool,vertical_slide_morph,true,0,0,"","",false) \
X(double,vertical_slide_start_scale,0.38,0.15,0.95,"","",false) \
X(double,vertical_slide_source_alpha,0.82,0.05,1.0,"","",false) \
X(int,vertical_slide_source_gap,1,0,8,"","",false) \
X(int,sync_poll_ms,50,30,1000,"","",false) \
X(int,sync_deadzone_ms,2,0,80,"","",false) \
X(int,sync_seek_threshold_ms,220,100,2000,"","",false) \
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
struct Config {
#define CIDER_CONFIG_MEMBER(type,name,value,low,high,description,choices,zero) type name = value;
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
    std::array<std::string,2> layer_times;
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
    std::vector<std::pair<std::string,std::shared_ptr<const Lyrics>>> lyrics_cache;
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
using ConfigMember = std::variant<int Config::*,double Config::*,bool Config::*,std::string Config::*>;
struct ConfigField { const char* key; ConfigMember member; double minimum,maximum; const char* description; const char* choices; bool allow_zero; };
const std::vector<ConfigField>& config_schema();
std::string config_value_text(const Config& c,const ConfigField& field);
// keys empty: create the file only if missing; otherwise rewrite just those keys in place, keeping comments.
bool save_config(const Config& c,const std::filesystem::path& path,const std::vector<std::string>& keys = {},const std::string& expected_token = {});
Config load_config(const std::filesystem::path& path,bool create_if_missing = true,const Config* fallback = nullptr);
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
double sync_decay_seconds(double correction,double rate,const Config& config);
double playback_position(const Playback& playback,Clock::time_point sample,Clock::time_point now,double correction,const Config& config);
bool apply_playback(SharedRuntime& shared,Playback fetched,Clock::time_point sample,double round_trip,const Config& config);
void playback_worker(SharedRuntime& shared,ConfigStore& configs);
void lyrics_worker(SharedRuntime& shared,ConfigStore& configs);
struct ApiEndpoint { std::string host = "localhost"; int port = 10767; int timeout_ms = 5000; };
extern thread_local std::optional<ApiEndpoint> g_request_endpoint;
struct ConfigDiagnostic { size_t line; std::string key,value,reason; };
extern thread_local std::vector<ConfigDiagnostic> g_config_diagnostics;
std::string terminal_text(std::string s);
void append_utf8(std::string& out,std::uint32_t cp);
}
#endif

#ifndef CIDER_DECLARATIONS_ONLY
namespace cider {
ApiEndpoint g_api;
std::mutex g_api_mutex;
thread_local std::string g_http_error;
ApiEndpoint api_endpoint_snapshot() {
    std::lock_guard<std::mutex> lock(g_api_mutex);
    return g_api;
}
thread_local std::optional<ApiEndpoint> g_request_endpoint;
static_assert(std::atomic<bool>::is_always_lock_free,"Signal handling requires lock-free atomic<bool>");
std::atomic<bool> g_running{true};
void on_signal(int) { g_running = false; }
std::string trim(std::string s) {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(),std::find_if(s.begin(),s.end(),not_space));
    s.erase(std::find_if(s.rbegin(),s.rend(),not_space).base(),s.end());
    return s;
}
std::string terminal_text(std::string s) {
    std::string out; out.reserve(s.size());
    for(size_t i = 0;i < s.size();) {
        const unsigned char first = static_cast<unsigned char>(s[i]);
        size_t count = first < 0x80 ? 1 : first >= 0xC2 && first <= 0xDF ? 2 : first >= 0xE0 && first <= 0xEF ? 3 : first >= 0xF0 && first <= 0xF4 ? 4 : 0;
        uint32_t cp = count == 1 ? first : count == 2 ? first & 31u : count == 3 ? first & 15u : first & 7u;
        bool valid = count != 0 && i + count <= s.size();
        for(size_t j = 1;valid && j < count;++j) { const unsigned char next = static_cast<unsigned char>(s[i + j]); valid = (next & 0xC0u) == 0x80u; cp = (cp << 6) | (next & 63u); }
        valid = valid && !(count == 2 && cp < 0x80) && !(count == 3 && cp < 0x800) && !(count == 4 && cp < 0x10000) && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF);
        if(!valid) { out += "�"; ++i; continue; }
        if(cp < 32 || (cp >= 0x7F && cp <= 0x9F) || cp == 0x061C || cp == 0x200E || cp == 0x200F || (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069)) out += ' ';
        else out.append(s,i,count);
        i += count;
    }
    return out;
}
std::string lower_ascii(std::string s) {
    for(char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
bool parse_bool_text(const std::string& value,bool fallback) {
    std::string v = lower_ascii(trim(value));
    if(v == "true" || v == "yes" || v == "on" || v == "1") return true;
    if(v == "false" || v == "no" || v == "off" || v == "0") return false;
    (void)fallback;
    throw std::invalid_argument("Expected true or false");
}
std::filesystem::path config_file_path() {
#ifdef _WIN32
    auto environment_path = [](const wchar_t* name) { const DWORD needed = GetEnvironmentVariableW(name,nullptr,0); if(needed == 0) return std::filesystem::path{}; std::vector<wchar_t> buffer(needed); const DWORD copied = GetEnvironmentVariableW(name,buffer.data(),needed); if(copied == 0 || copied >= needed) return std::filesystem::path{}; return std::filesystem::path(buffer.data()); };
    if(const auto appdata = environment_path(L"APPDATA"); !appdata.empty()) return appdata / "CiderTerminalLyrics" / "config.ini";
    if(const auto profile = environment_path(L"USERPROFILE"); !profile.empty()) return profile / "AppData" / "Roaming" / "CiderTerminalLyrics" / "config.ini";
    throw std::runtime_error("Cannot determine a per-user config directory; set an absolute HOME/XDG_CONFIG_HOME or APPDATA/USERPROFILE");
#elif defined(__APPLE__)
    if(const char* home = std::getenv("HOME"); home && *home) return std::filesystem::path(home) / "Library" / "Application Support" / "CiderTerminalLyrics" / "config.ini";
    throw std::runtime_error("Cannot determine a per-user config directory; set an absolute HOME/XDG_CONFIG_HOME or APPDATA/USERPROFILE");
#else
    if(const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg) return std::filesystem::path(xdg) / "cider-terminal-lyrics" / "config.ini";
    if(const char* home = std::getenv("HOME"); home && *home) return std::filesystem::path(home) / ".config" / "cider-terminal-lyrics" / "config.ini";
    throw std::runtime_error("Cannot determine a per-user config directory; set an absolute HOME/XDG_CONFIG_HOME or APPDATA/USERPROFILE");
#endif
}
const std::vector<ConfigField>& config_schema() {
    static const std::vector<ConfigField> fields{
#define CIDER_CONFIG_SCHEMA(type,name,value,low,high,description,choices,zero) {#name,&Config::name,low,high,description,choices,zero},
        CIDER_CONFIG_FIELDS(CIDER_CONFIG_SCHEMA)
#undef CIDER_CONFIG_SCHEMA
    };
    return fields;
}
void clamp_config(Config& c) {
    for(const auto& field : config_schema()) std::visit([&](auto member) {
        using T = std::decay_t<decltype(c.*member)>;
        if constexpr(std::is_same_v<T,int> || std::is_same_v<T,double>) { if(!(field.allow_zero && c.*member == 0)) c.*member = static_cast<T>(std::clamp(static_cast<double>(c.*member),field.minimum,field.maximum)); }
    },field.member);
}
std::string config_value_text(const Config& c,const ConfigField& field) {
    std::ostringstream out;
    std::visit([&](auto member) { using T = std::decay_t<decltype(c.*member)>; if constexpr(std::is_same_v<T,bool>) out << (c.*member ? "true" : "false"); else out << c.*member; },field.member);
    return out.str();
}
std::string serialize_config(const Config& c) {
    std::ostringstream out;
    out << "# Cider Terminal Lyrics configuration\n# Edit atomically to avoid applying partial saves.\n# All RGB channels accept 0-255.\n";
    for(const auto& field : config_schema()) {
        if(*field.description) out << "# " << field.description << '\n';
        if(*field.choices) out << "# " << field.choices << '\n';
        if((std::holds_alternative<int Config::*>(field.member) || std::holds_alternative<double Config::*>(field.member)) && field.maximum != 255) out << "# Range: " << field.minimum << ".." << field.maximum << (field.allow_zero ? "; 0 inherits the main scale" : "") << '\n';
        out << field.key << '=' << config_value_text(c,field) << '\n';
    }
    return out.str();
}
bool save_config(const Config& c,const std::filesystem::path& path,const std::vector<std::string>& keys,const std::string& expected_token) {
    if(!path.is_absolute()) return false;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if(ec) return false;
    auto lock_path = path; lock_path += ".lock";
#ifdef _WIN32
    struct Lock { HANDLE handle = INVALID_HANDLE_VALUE; ~Lock(){if(handle != INVALID_HANDLE_VALUE) CloseHandle(handle);} } lock;
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    while(g_running && Clock::now() < deadline) { lock.handle = CreateFileW(lock_path.c_str(),GENERIC_READ | GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr); if(lock.handle != INVALID_HANDLE_VALUE) break; std::this_thread::sleep_for(std::chrono::milliseconds(25)); }
    if(lock.handle == INVALID_HANDLE_VALUE) return false;
    const auto process_id = GetCurrentProcessId();
#else
    struct Lock { int fd = -1; ~Lock(){if(fd >= 0) { flock(fd,LOCK_UN); close(fd); }} } lock;
    lock.fd = open(lock_path.c_str(),O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW,0600);
    if(lock.fd < 0) return false;
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    while(flock(lock.fd,LOCK_EX | LOCK_NB) != 0) { if(!g_running || Clock::now() >= deadline || (errno != EWOULDBLOCK && errno != EINTR)) return false; std::this_thread::sleep_for(std::chrono::milliseconds(25)); }
    const auto process_id = getpid();
#endif
    const bool exists = std::filesystem::exists(path,ec);
    if(ec) return false;
    if(exists && keys.empty()) return true;
    auto line_for = [&](const std::string& key) { const auto field = std::find_if(config_schema().begin(),config_schema().end(),[&](const ConfigField& item){return key == item.key;}); return field == config_schema().end() ? std::string{} : key + "=" + config_value_text(c,*field); };
    std::string content;
    if(exists) {
        const auto size = std::filesystem::file_size(path,ec);
        if(ec || size > 1024 * 1024) return false;
        std::ifstream input(path,std::ios::binary);
        if(!input) return false;
        std::string original((std::istreambuf_iterator<char>(input)),{});
        if(input.bad() || original.size() > 1024 * 1024) return false;
        size_t position = 0;
        std::set<std::string> found;
        while(position < original.size()) {
            const size_t end = original.find('\n',position),count = end == std::string::npos ? original.size() - position : end - position + 1;
            const std::string line = original.substr(position,count); const size_t eq = line.find('=');
            const size_t prefix = position == 0 && line.compare(0,3,"\xEF\xBB\xBF") == 0 ? 3 : 0;
            const std::string key = eq != std::string::npos && eq >= prefix ? lower_ascii(trim(line.substr(prefix,eq - prefix))) : std::string{};
            if(std::find(keys.begin(),keys.end(),key) != keys.end()) {
                if(!found.insert(key).second || (key == "apptoken" && trim(line.substr(eq + 1)) != expected_token)) return false;
                content += line.substr(0,prefix) + line_for(key) + (line.find("\r\n") != std::string::npos ? "\r\n" : "\n");
            } else content += line;
            position += count;
        }
        for(const auto& key : keys) if(!found.count(key)) {
            if(key == "apptoken" && !expected_token.empty()) return false;
            if(!content.empty() && content.back() != '\n') content += '\n';
            content += line_for(key) + '\n';
        }
    } else content = serialize_config(c);
    static std::atomic<unsigned long> sequence{0};
    auto temporary = path; temporary += ".tmp." + std::to_string(process_id) + "." + std::to_string(sequence.fetch_add(1));
#ifdef _WIN32
    HANDLE file = CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0; const bool ok = WriteFile(file,content.data(),static_cast<DWORD>(content.size()),&written,nullptr) && written == content.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if(!ok || !MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { std::filesystem::remove(temporary,ec); return false; }
#else
    const int file = open(temporary.c_str(),O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,0600);
    if(file < 0) return false;
    size_t written = 0;
    while(written < content.size()) { const ssize_t count = write(file,content.data() + written,content.size() - written); if(count < 0 && errno == EINTR) continue; if(count <= 0) break; written += static_cast<size_t>(count); }
    const bool ok = written == content.size() && fsync(file) == 0;
    const int closed = close(file);
    if(!ok || closed != 0) { std::filesystem::remove(temporary,ec); return false; }
    std::filesystem::rename(temporary,path,ec);
    if(ec) { std::filesystem::remove(temporary,ec); return false; }
    const int directory = open(path.parent_path().c_str(),O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if(directory < 0) return false;
    const bool durable = fsync(directory) == 0; close(directory);
    if(!durable) return false;
#endif
    return true;
}
double finite_number(const std::string& text) {
    size_t consumed = 0;
    const double value = std::stod(text,&consumed);
    if(!std::isfinite(value) || consumed != text.size()) throw std::invalid_argument("Invalid finite number");
    return value;
}
int integer_number(const std::string& text) { size_t consumed = 0; const int value = std::stoi(text,&consumed); if(consumed != text.size()) throw std::invalid_argument("Invalid integer"); return value; }
thread_local std::vector<ConfigDiagnostic> g_config_diagnostics;
Config load_config(const std::filesystem::path& path,bool create_if_missing,const Config* fallback) {
    g_config_diagnostics.clear();
    Config c = fallback ? *fallback : Config{};
    std::error_code size_error;
    const bool exists = std::filesystem::exists(path,size_error);
    if(size_error || (exists && (!std::filesystem::is_regular_file(path,size_error) || std::filesystem::file_size(path,size_error) > 1024 * 1024)) || size_error) {
        g_config_diagnostics.push_back({0,{}, {},"Configuration must be a readable regular file of at most 1 MiB"});
        std::cerr << terminal_text(path.string()) << ": " << g_config_diagnostics.back().reason << '\n'; return c;
    }
    std::ifstream f(path,std::ios::binary);
    if(!f) {
        if(create_if_missing && !std::filesystem::exists(path) && save_config(c,path)) return c;
        g_config_diagnostics.push_back({0,{}, {},"Cannot read or create configuration"});
        std::cerr << terminal_text(path.string()) << ": Cannot read or create configuration\n";
        return c;
    }
    std::string line;
    size_t line_number = 0;
    std::set<std::string> seen;
    while(std::getline(f,line)) {
        ++line_number;
        if(line.size() > 16384 || line_number > 4096) { g_config_diagnostics.push_back({line_number,{}, {},"Configuration exceeds size limits"}); break; }
        if(line_number == 1 && line.compare(0,3,"\xEF\xBB\xBF") == 0) line.erase(0,3);
        line = trim(line);
        if(line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if(eq == std::string::npos) { g_config_diagnostics.push_back({line_number,{}, {},"Expected key=value"}); continue; }
        const std::string key = lower_ascii(trim(line.substr(0,eq))),value = trim(line.substr(eq + 1));
        const auto field = std::find_if(config_schema().begin(),config_schema().end(),[&](const ConfigField& item){return key == item.key;});
        if(field == config_schema().end()) continue;
        try {
            if(!seen.insert(key).second) throw std::invalid_argument("Duplicate setting");
            std::visit([&](auto member) {
                using T = std::decay_t<decltype(c.*member)>;
                if constexpr(std::is_same_v<T,std::string>) {
                    std::string text = *field->choices ? lower_ascii(value) : value;
                    if(*field->choices && ("|" + std::string(field->choices) + "|").find("|" + text + "|") == std::string::npos) throw std::invalid_argument("Unsupported option");
                    if(key == "api_host" && text.empty()) throw std::invalid_argument("Host cannot be empty");
                    c.*member = text;
                } else if constexpr(std::is_same_v<T,bool>) c.*member = parse_bool_text(value,false);
                else {
                    const T parsed = [&] { if constexpr(std::is_same_v<T,int>) return integer_number(value); else return finite_number(value); }();
                    if(!(field->allow_zero && parsed == 0) && (static_cast<double>(parsed) < field->minimum || static_cast<double>(parsed) > field->maximum)) throw std::out_of_range("Value outside allowed range");
                    c.*member = parsed;
                }
            },field->member);
        } catch(const std::exception& error) { g_config_diagnostics.push_back({line_number,key,key == "apptoken" ? "<redacted>" : terminal_text(value),error.what()}); }
    }
    if(f.bad()) g_config_diagnostics.push_back({line_number,{}, {},"Configuration read failed"});
    if(seen.count("context_spread") && !seen.count("context_layout")) c.context_layout = c.context_spread ? "spread" : "packed";
    if(seen.count("text_scale") && !seen.count("big_font_scale")) c.big_font_scale = c.text_scale;
    if(seen.count("primary_r") && !seen.count("focus_r")) c.focus_r = c.primary_r;
    if(seen.count("primary_g") && !seen.count("focus_g")) c.focus_g = c.primary_g;
    if(seen.count("primary_b") && !seen.count("focus_b")) c.focus_b = c.primary_b;
    if(seen.count("secondary_r") && !seen.count("context_r")) c.context_r = c.secondary_r;
    if(seen.count("secondary_g") && !seen.count("context_g")) c.context_g = c.secondary_g;
    if(seen.count("secondary_b") && !seen.count("context_b")) c.context_b = c.secondary_b;
    for(const auto& error : g_config_diagnostics) std::cerr << path.string() << ':' << error.line << ": " << error.key << " " << error.value << ": " << error.reason << '\n';
    return g_config_diagnostics.empty() ? c : fallback ? *fallback : Config{};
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
    unsigned depth_ = 0;
    void skip_ws() { while(i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\r' || s_[i_] == '\n')) ++i_; }
    bool consume(char c) { skip_ws(); if(i_ < s_.size() && s_[i_] == c) { ++i_; return true; } return false; }
    char peek() { skip_ws(); return i_ < s_.size() ? s_[i_] : '\0'; }
    Json parse_value() {
        skip_ws();
        if(i_ >= s_.size()) throw std::runtime_error("unexpected end of JSON");
        char c = s_[i_];
        if(c == '{' || c == '[') { if(++depth_ > 128) throw std::runtime_error("JSON nesting limit"); Json value = c == '{' ? parse_object() : parse_array(); --depth_; return value; }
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
                        if(cp >= 0xD800 && cp <= 0xDFFF) throw std::runtime_error("Unpaired Unicode surrogate");
                        append_utf8(out,cp);
                        break;
                    }
                    default: throw std::runtime_error("unknown escape");
                }
            } else {
                if(static_cast<unsigned char>(c) < 32) throw std::runtime_error("Unescaped JSON control");
                out.push_back(c);
            }
        }
        throw std::runtime_error("unterminated string");
    }
    double parse_number() {
        const size_t start = i_;
        if(s_[i_] == '-') ++i_;
        if(i_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[i_]))) throw std::runtime_error("Missing JSON integer");
        if(s_[i_] == '0') ++i_;
        else while(i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_;
        if(i_ < s_.size() && s_[i_] == '.') { const size_t digits = ++i_; while(i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_; if(i_ == digits) throw std::runtime_error("Missing JSON fraction"); }
        if(i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) { ++i_; if(i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_; const size_t digits = i_; while(i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_]))) ++i_; if(i_ == digits) throw std::runtime_error("Missing JSON exponent"); }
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
using socket_length_t = int;
constexpr socket_t kInvalidSocket = INVALID_SOCKET;
#else
using socket_t = int;
using socket_length_t = socklen_t;
constexpr socket_t kInvalidSocket = -1;
#endif
void close_socket(socket_t s) {
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
}
int wait_socket(socket_t sock,bool writing,int milliseconds) {
#ifdef _WIN32
    fd_set ready,errors; FD_ZERO(&ready); FD_ZERO(&errors); FD_SET(sock,&ready); FD_SET(sock,&errors);
    timeval timeout{}; timeout.tv_sec = milliseconds / 1000; timeout.tv_usec = (milliseconds % 1000) * 1000;
    return select(0,writing ? nullptr : &ready,writing ? &ready : nullptr,&errors,&timeout);
#else
    pollfd descriptor{sock,static_cast<short>(writing ? POLLOUT : POLLIN),0};
    return poll(&descriptor,1,milliseconds);
#endif
}
bool socket_retryable() {
#ifdef _WIN32
    const int error = WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINTR;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}
bool send_all(socket_t s,const std::string& data,Clock::time_point deadline,const std::function<bool()>& cancelled) {
    size_t sent = 0;
    while(sent < data.size() && g_running && !(cancelled && cancelled()) && Clock::now() < deadline) {
        const int ready = wait_socket(s,true,50);
        if(ready == 0) continue;
        if(ready < 0) { if(socket_retryable()) continue; return false; }
#ifdef _WIN32
        int n = send(s,data.data() + sent,static_cast<int>(std::min<size_t>(data.size() - sent,65536)),0);
#else
        #ifdef MSG_NOSIGNAL
        ssize_t n = send(s,data.data() + sent,std::min<size_t>(data.size() - sent,65536),MSG_NOSIGNAL);
#else
        ssize_t n = send(s,data.data() + sent,std::min<size_t>(data.size() - sent,65536),0);
#endif
#endif
        if(n < 0 && socket_retryable()) continue;
        if(n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return sent == data.size();
}
enum class ChunkStatus { Incomplete,Complete,Malformed };
struct ChunkDecoder {
    size_t position = 0;
    bool trailers = false;
    std::string body;
    ChunkStatus update(const std::string& in) {
        if(trailers) { if(in.compare(position,2,"\r\n") == 0 || in.find("\r\n\r\n",position) != std::string::npos) return ChunkStatus::Complete; return ChunkStatus::Incomplete; }
        while(position < in.size()) {
            const size_t eol = in.find("\r\n",position);
            if(eol == std::string::npos) return ChunkStatus::Incomplete;
            const size_t semi = in.find(';',position);
            const size_t end = semi < eol ? semi : eol;
            if(end == position) return ChunkStatus::Malformed;
            size_t length = 0;
            for(size_t i = position;i < end;++i) {
                const unsigned char c = static_cast<unsigned char>(in[i]);
                const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
                if(digit < 0 || length > (16 * 1024 * 1024 - static_cast<size_t>(digit)) / 16) return ChunkStatus::Malformed;
                length = length * 16 + static_cast<size_t>(digit);
            }
            const size_t begin = eol + 2;
            if(length == 0) { position = begin; trailers = true; return update(in); }
            if(length > in.size() - begin || in.size() - begin - length < 2) return ChunkStatus::Incomplete;
            if(in.compare(begin + length,2,"\r\n") != 0 || body.size() + length > 16 * 1024 * 1024) return ChunkStatus::Malformed;
            body.append(in,begin,length);
            position = begin + length + 2;
        }
        return ChunkStatus::Incomplete;
    }
};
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
    return std::string("http://") + (needs_brackets ? "[" + terminal_text(api.host) + "]" : terminal_text(api.host)) + ":" + std::to_string(api.port);
}
bool connect_with_timeout(socket_t sock,const sockaddr* address,socket_length_t length,int timeout_ms,const std::function<bool()>& cancelled) {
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
        const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
        while(g_running && !(cancelled && cancelled()) && Clock::now() < deadline) {
            const int ready = wait_socket(sock,true,50);
            if(ready > 0) { int error = 0; socket_length_t size = sizeof(error); connected = getsockopt(sock,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&error),&size) == 0 && error == 0;
#ifdef _WIN32
                if(error) WSASetLastError(error);
#else
                if(error) errno = error;
#endif
                break; }
            if(ready < 0) { if(socket_retryable()) continue; break; }
        }
    }
    return connected;
}
std::optional<HttpResponse> http_request(const std::string& method,const std::string& path,const std::string& token,const std::string& body,int timeout_ms,const std::function<bool()>& cancelled) {
    g_http_error.clear();
    const ApiEndpoint api = g_request_endpoint.value_or(api_endpoint_snapshot());
    if(timeout_ms < 0) timeout_ms = api.timeout_ms;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    if(token.find_first_of("\r\n") != std::string::npos || api.host.find_first_of("\r\n") != std::string::npos) { g_http_error = "Invalid HTTP header value"; return std::nullopt; }
    struct SocketAddress { sockaddr_storage value{}; socket_length_t length = 0; int family = AF_UNSPEC; };
    struct AddressCache { std::string host; int port = 0; std::vector<SocketAddress> addresses; };
    static thread_local AddressCache cache;
    if(cache.host != api.host || cache.port != api.port) cache.addresses.clear();
    if(cache.addresses.empty()) {
        std::string host = lower_ascii(trim(api.host));
        if(host.size() > 2 && host.front() == '[' && host.back() == ']') host = host.substr(1,host.size() - 2);
        const std::vector<std::string> hosts = host == "localhost" ? std::vector<std::string>{"127.0.0.1","::1"} : std::vector<std::string>{host};
        for(const auto& name : hosts) {
            SocketAddress address;
            sockaddr_in ipv4{}; sockaddr_in6 ipv6{};
            if(inet_pton(AF_INET,name.c_str(),&ipv4.sin_addr) == 1 && (ntohl(ipv4.sin_addr.s_addr) >> 24) == 127) { ipv4.sin_family = AF_INET; ipv4.sin_port = htons(static_cast<unsigned short>(api.port)); std::memcpy(&address.value,&ipv4,sizeof(ipv4)); address.length = sizeof(ipv4); address.family = AF_INET; }
            else if(inet_pton(AF_INET6,name.c_str(),&ipv6.sin6_addr) == 1 && IN6_IS_ADDR_LOOPBACK(&ipv6.sin6_addr)) { ipv6.sin6_family = AF_INET6; ipv6.sin6_port = htons(static_cast<unsigned short>(api.port)); std::memcpy(&address.value,&ipv6,sizeof(ipv6)); address.length = sizeof(ipv6); address.family = AF_INET6; }
            else { cache.addresses.clear(); g_http_error = "Plain HTTP is restricted to loopback. Use localhost, 127.x.x.x, ::1, or a local secure tunnel."; return std::nullopt; }
            cache.addresses.push_back(address);
        }
        cache.host = api.host; cache.port = api.port;
    }
    socket_t sock = kInvalidSocket;
    std::vector<std::string> attempts;
    for(const auto& address : cache.addresses) {
        if(!g_running || (cancelled && cancelled()) || Clock::now() >= deadline) break;
        socket_t candidate = socket(address.family,SOCK_STREAM,IPPROTO_TCP);
        if(candidate == kInvalidSocket) continue;
#ifdef SO_NOSIGPIPE
        const int no_sigpipe = 1; setsockopt(candidate,SOL_SOCKET,SO_NOSIGPIPE,&no_sigpipe,sizeof(no_sigpipe));
#endif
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
        if(getnameinfo(reinterpret_cast<const sockaddr*>(&address.value),address.length,numeric,sizeof(numeric),nullptr,0,NI_NUMERICHOST) != 0) {
            numeric[0] = '?'; numeric[1] = '\0';
        }
        if(connect_with_timeout(candidate,reinterpret_cast<const sockaddr*>(&address.value),address.length,static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count()),cancelled)) {
            sock = candidate;
            break;
        }
        attempts.push_back(std::string(numeric) + " -> " + last_socket_error_text());
        close_socket(candidate);
    }
    if(sock == kInvalidSocket) {
        cache.addresses.clear();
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
    if(!send_all(sock,req.str(),deadline,cancelled)) {
        g_http_error = "Connected, but failed while sending the HTTP request: " + last_socket_error_text();
        close_socket(sock);
        return std::nullopt;
    }
    std::string raw;
    size_t body_start = std::string::npos;
    std::optional<size_t> content_length;
    bool chunked = false;
    HttpResponse response;
    ChunkDecoder decoder;
    ChunkStatus chunk_status = ChunkStatus::Incomplete;
    char buf[8192];
    for(;;) {
        if(!g_running || (cancelled && cancelled())) { close_socket(sock); return std::nullopt; }
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if(remaining <= 0) { g_http_error = "HTTP response timed out"; close_socket(sock); return std::nullopt; }
        const int ready = wait_socket(sock,false,static_cast<int>(std::min<std::int64_t>(50,remaining)));
        if(ready == 0) continue;
        if(ready < 0) {
            if(socket_retryable()) continue;
            g_http_error = last_socket_error_text(); close_socket(sock); return std::nullopt;
        }
#ifdef _WIN32
        int n = recv(sock,buf,static_cast<int>(sizeof(buf)),0);
#else
        ssize_t n = recv(sock,buf,sizeof(buf),0);
#endif
        if(n == 0) break;
        if(n < 0) {
            if(socket_retryable()) continue;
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
                decoder.position = body_start;
                std::istringstream headers(raw.substr(0,end));
                std::string header,http_version;
                std::getline(headers,header);
                std::istringstream status(header); status >> http_version >> response.status;
                if(response.status < 100 || response.status > 599 || http_version.compare(0,5,"HTTP/") != 0) { g_http_error = "Cider returned an invalid HTTP status"; close_socket(sock); return std::nullopt; }
                while(std::getline(headers,header)) {
                    const size_t colon = header.find(':');
                    if(colon == std::string::npos) continue;
                    const std::string name = lower_ascii(trim(header.substr(0,colon))),value = trim(header.substr(colon + 1));
                    const auto existing = response.headers.find(name);
                    if(existing != response.headers.end() && name == "content-length" && existing->second != value) { g_http_error = "Conflicting HTTP content lengths"; close_socket(sock); return std::nullopt; }
                    response.headers[name] = existing != response.headers.end() && name == "transfer-encoding" ? existing->second + "," + value : value;
                }
                const auto length = response.headers.find("content-length");
                if(length != response.headers.end()) {
                    try { const auto& value = length->second; if(value.empty() || std::any_of(value.begin(),value.end(),[](unsigned char c){return !std::isdigit(c);})) throw std::invalid_argument("Invalid length"); const auto count = std::stoull(value); if(count > 16 * 1024 * 1024) throw std::out_of_range("Large length"); content_length = static_cast<size_t>(count); }
                    catch(...) { g_http_error = "Invalid HTTP content length"; close_socket(sock); return std::nullopt; }
                }
                const auto transfer = response.headers.find("transfer-encoding");
                chunked = transfer != response.headers.end() && lower_ascii(transfer->second).find("chunked") != std::string::npos;
            }
        }
        if(body_start != std::string::npos) {
            if(chunked) { chunk_status = decoder.update(raw); if(chunk_status == ChunkStatus::Malformed) { g_http_error = "Malformed chunked HTTP response"; close_socket(sock); return std::nullopt; } if(chunk_status == ChunkStatus::Complete) break; }
            else if((content_length && raw.size() - body_start >= *content_length) || response.status == 204 || response.status == 304 || method == "HEAD") break;
        }
    }
    close_socket(sock);
    if(body_start == std::string::npos) { g_http_error = "Cider accepted the connection but returned an invalid HTTP response"; return std::nullopt; }
    if(chunked) { if(chunk_status != ChunkStatus::Complete) { g_http_error = "Incomplete chunked HTTP response"; return std::nullopt; } response.body = std::move(decoder.body); }
    else { if(content_length && raw.size() - body_start < *content_length) { g_http_error = "Incomplete HTTP response"; return std::nullopt; } response.body = raw.substr(body_start,content_length.value_or(std::string::npos)); }
    return response;
}

std::string api_error_message(const HttpResponse& r) {
    auto j = parse_json(r.body);
    if(!j) return "HTTP " + std::to_string(r.status);
    const Json* e = j->get("error");
    if(!e || !e->is_object()) return "HTTP " + std::to_string(r.status);
    std::string code = terminal_text(get_string(e,"code"));
    std::string message = terminal_text(get_string(e,"message"));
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
    if(body.size() > 2 * 1024 * 1024) { g_http_error = "Lyrics payload exceeds 2 MiB"; return std::nullopt; }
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
    if(lines->items().size() > 2000) { g_http_error = "Lyrics exceed 2000 lines"; return std::nullopt; }
    size_t total_text = 0,total_words = 0;
    for(const auto& item : lines->items()) {
        const std::string text = get_string(&item,"text"); total_text += text.size();
        const Json* words = item.get("words");
        if(words && words->is_array()) { total_words += words->items().size(); if(words->items().size() > 512) { g_http_error = "Lyric line exceeds 512 words"; return std::nullopt; } for(const auto& word : words->items()) if(string_from_any(&word,{"text","word","value"}).size() > 1024) { g_http_error = "Lyric word exceeds 1024 bytes"; return std::nullopt; } }
        if(text.size() > 4096 || total_text > 262144 || total_words > 20000) { g_http_error = "Lyrics exceed text/word rendering limits"; return std::nullopt; }
    }
    for(const Json& item : lines->items()) {
        if(!item.is_object()) continue;
        LyricLine line;
        line.start = get_number(&item,"start",0.0);
        line.end = get_number(&item,"end",0.0);
        line.text = terminal_text(get_string(&item,"text"));
        line.empty = get_bool(&item,"empty",line.text.empty());
        line.is_duet = get_bool(&item,"isDuet",false);
        line.is_background = get_bool(&item,"isBackground",false);
        const Json* words = item.get("words");
        if(words && words->is_array()) {
            for(const Json& wi : words->items()) {
                if(!wi.is_object()) continue;
                WordTiming w;
                w.text = terminal_text(string_from_any(&wi,{"text","word","value"}));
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
    for(auto& line : lyrics.lines) { line.start = std::max(0.0,line.start); line.end = std::max(0.0,line.end); if(line.start == 0.0 && line.end == 0.0 && !line.words.empty()) { line.start = line.words.front().start; for(const auto& word : line.words) { line.start = std::min(line.start,word.start); line.end = std::max(line.end,word.end); } } }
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
enum class PlaybackFailure { None,Network,Unauthorized,Server,InvalidResponse };
struct PlaybackFetch {
    std::optional<Playback> value;
    PlaybackFailure failure = PlaybackFailure::None;
    std::string message;
    explicit operator bool() const { return value.has_value(); }
    Playback& operator*(){return *value;}
    const Playback* operator->() const { return &*value; }
};
PlaybackFetch fetch_playback(const std::string& token) {
    const auto request_start = Clock::now();
    auto r = http_request("GET","/api/v2/playback",token);
    const auto request_end = Clock::now();
    if(!r) return {std::nullopt,PlaybackFailure::Network,"Cider connection failed: " + g_http_error};
    if(r->status == 401 || r->status == 403) return {std::nullopt,PlaybackFailure::Unauthorized,"Cider token needs playback access; update apptoken or restart to authorize"};
    if(r->status != 200) return {std::nullopt,PlaybackFailure::Server,"Cider HTTP " + std::to_string(r->status) + ": " + api_error_message(*r)};
    auto root = parse_json(r->body);
    if(!root) return {std::nullopt,PlaybackFailure::InvalidResponse,"Invalid Cider playback response"};
    const Json* data = root->get("data");
    if(!data) return {std::nullopt,PlaybackFailure::InvalidResponse,"Invalid Cider playback response"};
    Playback p;
    p.observed_at = request_end;
    p.observation_rtt = std::chrono::duration<double>(request_end - request_start).count();
    p.state = get_string(data,"state");
    if(p.state.empty()) return {std::nullopt,PlaybackFailure::InvalidResponse,"Cider playback response is missing state"};
    p.rate = get_number(data,"rate",1.0);
    const Json* now_playing = data->get("nowPlaying");
    p.track_id = string_from_any(now_playing,{"id","songId"});
    if(p.track_id.empty() && now_playing) p.track_id = get_string(now_playing->get("playParams"),"id");
    p.name = get_string(now_playing,"name");
    p.artist = get_string(now_playing,"artistName");
    p.album = get_string(now_playing,"albumName");
    p.artwork_url = get_string(now_playing ? now_playing->get("artwork") : nullptr,"url");
    for(const char* placeholder : {"{w}","{h}"}) for(size_t at;(at = p.artwork_url.find(placeholder)) != std::string::npos;) p.artwork_url.replace(at,3,"300");
    const Json* time = data->get("time");
    auto current = number_from_any(time,{"currentTime"});
    if(!current && !(playback_track_key(p).empty() && (lower_ascii(p.state) == "stopped" || lower_ascii(p.state) == "stop"))) return {std::nullopt,PlaybackFailure::InvalidResponse,"Invalid Cider playback response"};
    p.current = current.value_or(0.0);
    p.duration = get_number(time,"duration",get_number(now_playing,"durationInMillis",0.0) / 1000.0);
    if(!std::isfinite(p.current) || !std::isfinite(p.duration) || !std::isfinite(p.rate) || p.current < 0.0 || p.duration < 0.0 || p.rate < 0.0) return {std::nullopt,PlaybackFailure::InvalidResponse,"Invalid Cider playback response"};
    p.current = std::max(0.0,p.current);
    p.duration = std::max(0.0,p.duration);
    p.rate = std::clamp(p.rate,0.0,4.0);
    p.state = lower_ascii(p.state);
    if(p.state == "pause") p.state = "paused";
    else if(p.state == "stop") p.state = "stopped";
    else if(p.state == "play") p.state = "playing";
    if(p.state == "playing" && p.rate <= 0.0) p.rate = 1.0;
    return {std::move(p),PlaybackFailure::None,{}};
}
enum class LyricsStatus { Ok,NoTrackOrLyrics,Unauthorized,Error };
struct LyricsFetch { LyricsStatus status = LyricsStatus::Error; std::optional<Lyrics> lyrics; std::string message; };
LyricsFetch fetch_lyrics(const std::string& token,const std::function<bool()>& cancelled = {}) {
    auto r = http_request("GET","/api/v2/lyrics/current?words=true",token,{},60000,cancelled);
    if(!r) return {LyricsStatus::Error,std::nullopt,"Cider connection failed"};
    if(r->status == 200) {
        auto lyrics = parse_lyrics_payload(r->body);
        if(!lyrics) return {LyricsStatus::Error,std::nullopt,g_http_error.empty() ? "Could not parse Cider lyrics response" : g_http_error};
        return {LyricsStatus::Ok,std::move(lyrics),{}};
    }
    if(r->status == 404 || r->status == 504) return {LyricsStatus::NoTrackOrLyrics,std::nullopt,api_error_message(*r)};
    if(r->status == 401 || r->status == 403) return {LyricsStatus::Unauthorized,std::nullopt,api_error_message(*r)};
    return {LyricsStatus::Error,std::nullopt,api_error_message(*r)};
}
enum class TokenAccess { Granted,Denied,Unavailable };
TokenAccess token_has_required_access(const std::string& token) {
    auto playback = http_request("GET","/api/v2/playback/state",token);
    if(!playback) return TokenAccess::Unavailable;
    if(playback->status == 401 || playback->status == 403) return TokenAccess::Denied;
    if(playback->status != 200) return TokenAccess::Unavailable;
    auto lyrics = http_request("GET","/api/v2/lyrics/current?words=false",token,{},60000);
    if(!lyrics) return TokenAccess::Unavailable;
    if(lyrics->status == 401 || lyrics->status == 403) return TokenAccess::Denied;
    return lyrics->status == 200 || lyrics->status == 404 || lyrics->status == 504 ? TokenAccess::Granted : TokenAccess::Unavailable;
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
    if(!scopes || !scopes->is_array()) { std::cerr << "Authorization response is missing a valid scopes array.\n"; return std::nullopt; }
    if(std::any_of(scopes->items().begin(),scopes->items().end(),[](const Json& scope){return !scope.is_string();})) { std::cerr << "Authorization scopes must contain only strings.\n"; return std::nullopt; }
    if(scopes->is_array()) {
        for(const Json& scope : scopes->items()) if(scope.is_string()) {
            playback = playback || scope.string() == "playback";
            lyrics = lyrics || scope.string() == "lyrics";
        }
        if(!playback || !lyrics) {
            std::cerr << "The approved token is missing playback or lyrics scope.\n";
            return std::nullopt;
        }
    }
    if(token_has_required_access(token) != TokenAccess::Granted) { std::cerr << "Approved token failed playback/lyrics access verification.\n"; return std::nullopt; }
    return token;
}
std::optional<std::string> ensure_token(Config& config,const std::filesystem::path& config_path) {
    if(!config.apptoken.empty()) {
        const auto access = token_has_required_access(config.apptoken);
        if(access == TokenAccess::Granted) return config.apptoken;
        if(access == TokenAccess::Unavailable) { std::cerr << "Cider did not respond while verifying access. The saved token has been kept.\n"; return std::nullopt; }
        std::cerr << "The apptoken in the config file was rejected by Cider.\n" << "Config: " << config_path.string() << "\n";
        if(!config.auto_authorize) return std::nullopt;
    } else if(!config.auto_authorize) {
        std::cerr << "No apptoken is configured. Add one to:\n" << config_path.string() << "\n";
        return std::nullopt;
    }
    auto requested = request_token();
    if(!requested) return std::nullopt;
    const std::string previous_token = config.apptoken;
    config.apptoken = *requested;
    if(!save_config(config,config_path,{"apptoken"},previous_token)) { std::cerr << "Could not safely save token: the config changed or the write failed.\n"; return std::nullopt; }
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
// How long a clock correction takes to fade in. Cider's reported time jitters by tens of ms per poll, so a short
// time constant made the lyric clock run 0.6x-1.4x speed between polls and the sung letter stuttered.
double sync_decay_seconds(double correction,double rate,const Config& config) {
    return std::max(0.6 / config.sync_correction,std::abs(correction) / std::max(0.000001,rate * 0.25));
}
double playback_position(const Playback& playback,Clock::time_point sample,Clock::time_point now,double correction,const Config& config) {
    double elapsed = std::max(0.0,std::chrono::duration<double>(now - sample).count());
    if(playback.connection_lost) elapsed = 0.0;
    const bool coasting = playback.state != "paused" && playback.state != "playing" && playback.current > 0.0 && playback.duration > playback.current && playback.motion_until > sample;
    if(coasting) elapsed = std::min(elapsed,std::max(0.0,std::chrono::duration<double>(playback.motion_until - sample).count()));
    double position = playback.current;
    if(playback.state == "playing" || coasting) {
        const double decay = sync_decay_seconds(correction,playback.rate,config);
        position += elapsed * playback.rate + correction * std::exp(-elapsed / decay);
    }
    return playback.duration > 0.0 ? std::clamp(position,0.0,playback.duration) : std::max(0.0,position);
}
bool apply_playback(SharedRuntime& shared,Playback fetched,Clock::time_point sample,double round_trip,const Config& config) {
    if(fetched.state == "playing" && fetched.rate <= 0.0) fetched.rate = 1.0;
    const double previous_position = playback_position(shared.playback,shared.playback_sample_time,sample,shared.clock_correction,config);
    if(fetched.state != "stopped" && playback_track_key(fetched).empty() && !shared.track_key.empty()) {
        fetched.track_id = shared.playback.track_id; fetched.name = shared.playback.name; fetched.artist = shared.playback.artist; fetched.album = shared.playback.album; fetched.artwork_url = shared.playback.artwork_url;
    }
    std::string key = playback_track_key(fetched);
    const bool same_metadata = !fetched.name.empty() && !fetched.artist.empty() && fetched.name == shared.playback.name && fetched.artist == shared.playback.artist && fetched.album == shared.playback.album && std::abs(fetched.duration - shared.playback.duration) < 1.0;
    if(key != shared.track_key && same_metadata && std::abs(fetched.current - previous_position) < 1.0) { key = shared.track_key; fetched.track_id = shared.playback.track_id; }
    auto remember_id = [&](const std::string& id) { if(id.empty()) return; auto& ids = shared.recent_track_ids; ids.erase(std::remove(ids.begin(),ids.end(),id),ids.end()); ids.push_back(id); if(ids.size() > 16) ids.erase(ids.begin()); };
    remember_id(shared.playback.track_id); remember_id(fetched.track_id);
    const bool was_pending = shared.playback.transition_pending;
    auto hold = [&] {
        if(!was_pending) ++shared.request_epoch;
        shared.playback.transition_pending = true;
        shared.playback.end_pending = false;
        if(fetched.state != shared.playback.state) { shared.playback.current = previous_position; shared.playback_sample_time = sample; shared.clock_correction = 0.0; shared.playback.state = fetched.state; }
        return !was_pending;
    };
    if(!shared.track_key.empty() && key != shared.track_key) {
        if(shared.pending_track_samples > 0 && shared.pending_track_key == key) ++shared.pending_track_samples;
        else { shared.pending_track_key = key; shared.pending_track_samples = 1; ++shared.request_epoch; }
        if(shared.pending_track_samples < 2) return hold();
    } else { shared.pending_track_key.clear(); shared.pending_track_samples = 0; }
    const bool reset = !key.empty() && key == shared.track_key && shared.playback.time_coherent && fetched.state != "stopped" && previous_position > 2.0 && fetched.current < 1.5 && previous_position - fetched.current > 2.0;
    if(reset) {
        if(!shared.pending_restart) shared.pending_restart = sample;
        const double pending_seconds = std::chrono::duration<double>(sample - *shared.pending_restart).count();
        if(pending_seconds < 0.10) return hold();
    }
    shared.pending_restart.reset();
    shared.pending_track_key.clear(); shared.pending_track_samples = 0;
    const bool track_changed = key != shared.track_key;
    const bool state_changed = shared.have_playback && fetched.state != shared.playback.state;
    fetched.motion_until = fetched.state == "playing" ? sample + std::chrono::milliseconds(350) : !track_changed && fetched.state != "paused" ? shared.playback.motion_until : Clock::time_point{};
    if(!track_changed && fetched.state != "playing" && fetched.state != "paused" && fetched.motion_until != Clock::time_point{} && shared.playback.duration > previous_position) { fetched.current = previous_position; fetched.duration = shared.playback.duration; fetched.rate = shared.playback.rate; }
    if(!track_changed && fetched.state == "stopped" && fetched.current < 1.5 && previous_position > 2.0) fetched.current = previous_position;
    const bool continuous = shared.have_playback && !shared.playback.connection_lost && !track_changed && !state_changed && !reset && fetched.state == "playing" && fetched.rate == shared.playback.rate;
    const double raw_position = fetched.current;
    const bool repeated = continuous && std::abs(raw_position - shared.last_raw_position) < 0.000001;
    if(track_changed) { fetched.time_coherent = fetched.state != "playing"; shared.previous_track_position = previous_position; shared.initial_track_position = raw_position; }
    else if(!shared.playback.time_coherent) {
        const bool left_old_clock = shared.initial_track_position < 1.5 || std::abs(shared.initial_track_position - shared.previous_track_position) > 1.0 || std::abs(raw_position - shared.previous_track_position) > 1.0;
        const bool near_start = raw_position <= 0.08 || (raw_position < 1.5 && (raw_position > shared.last_raw_position + 0.03 || shared.last_raw_position - raw_position > 0.15));
        const bool advancing = raw_position > shared.last_raw_position + 0.03 && std::abs(raw_position - previous_position) < 0.75;
        const bool stable_sample = repeated && std::chrono::duration<double>(sample - shared.last_track_change).count() >= 0.15;
        fetched.time_coherent = fetched.state != "playing" || (left_old_clock && (near_start || advancing || stable_sample));
    }
    fetched.observed_at = sample;
    const double lead = config.song_transition_seconds * 0.5 * fetched.rate;
    fetched.end_pending = continuous && !repeated && fetched.time_coherent && fetched.duration > 0.0 && std::abs(fetched.duration - shared.playback.duration) < 1.0 && raw_position >= fetched.duration - lead && raw_position <= fetched.duration + 0.1 && std::abs(raw_position - previous_position) < 1.0;
    shared.playback.transition_pending = false;
    if(repeated) { shared.playback.duration = fetched.duration; shared.playback.observed_at = sample; shared.playback.motion_until = fetched.motion_until; shared.playback.time_coherent = fetched.time_coherent; shared.playback.end_pending = false; shared.playback.connection_lost = false; shared.playback.error_message.clear(); return was_pending; }
    shared.last_raw_position = raw_position;
    if(fetched.state == "playing" && config.sync_sample_point == "midpoint") fetched.current += std::clamp(fetched.observation_rtt >= 0.0 ? fetched.observation_rtt : round_trip,0.0,static_cast<double>(config.sync_max_rtt_ms) / 1000.0) * 0.5 * fetched.rate;
    // Cider's currentTime advances only about once a second and is not refreshed on pause, resume or while paused, so
    // then it can be up to ~1 s stale. Keep our running clock (frozen where the lyrics are shown, so a pause never steps
    // back); a larger difference is a real seek and is taken as reported.
    const bool transport = (shared.playback.state == "playing" || shared.playback.state == "paused") && (fetched.state == "playing" || fetched.state == "paused");
    if(!track_changed && !reset && shared.playback.time_coherent && transport && (state_changed || fetched.state == "paused") && fetched.current <= previous_position + 0.25 && fetched.current >= previous_position - 1.5) fetched.current = previous_position;
    const double error = previous_position - fetched.current;
    shared.clock_correction = 0.0;
    if(!track_changed && state_changed && !reset && !config.sync_resync_on_state_change && std::abs(error) * 1000.0 < config.sync_seek_threshold_ms) fetched.current = previous_position;
    if(continuous && std::abs(error) * 1000.0 < config.sync_seek_threshold_ms) {
        if(std::abs(error) * 1000.0 <= config.sync_deadzone_ms) fetched.current = previous_position;
        else shared.clock_correction = error;
    }
    if(track_changed) {
        if(shared.lyrics) {
            shared.previous_lyrics_signature = shared.lyrics->signature;
            auto& cache = shared.lyrics_cache;
            cache.erase(std::remove_if(cache.begin(),cache.end(),[&](const auto& item){return item.first == shared.track_key;}),cache.end());
            cache.emplace_back(shared.track_key,shared.lyrics);
            if(cache.size() > 8) cache.erase(cache.begin());
        }
        shared.lyrics.reset();
        for(const auto& item : shared.lyrics_cache) if(item.first == key) { shared.lyrics = item.second; break; }
        shared.candidate_lyrics_signature.clear(); shared.candidate_lyrics_samples = 0;
        shared.status = shared.lyrics ? "" : key.empty() ? "Waiting for a song…" : "Loading lyrics…";
        shared.last_track_change = sample; ++shared.track_generation; ++shared.request_epoch;
    }
    shared.track_key = key; shared.playback = std::move(fetched); shared.have_playback = true; shared.playback_sample_time = sample;
    return track_changed || state_changed || was_pending;
}
void playback_worker(SharedRuntime& shared,ConfigStore& configs) {
    unsigned failures = 0;
    while(g_running) {
        const Config config = configs.snapshot();
        g_request_endpoint = ApiEndpoint{config.api_host,config.api_port,config.connect_timeout_ms};
        const auto start = Clock::now();
        auto fetched = fetch_playback(config.apptoken);
        const auto end = Clock::now();
        bool notify = false;
        Clock::time_point last_change;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            const Config current_config = configs.snapshot();
            const bool current_endpoint = config.apptoken == current_config.apptoken && config.api_host == current_config.api_host && config.api_port == current_config.api_port;
            if(current_endpoint && fetched) notify = apply_playback(shared,*fetched,fetched->observed_at,std::chrono::duration<double>(end - start).count(),config);
            if(current_endpoint && !fetched) { if(!shared.playback.connection_lost) { shared.playback.current = playback_position(shared.playback,shared.playback_sample_time,end,shared.clock_correction,config); shared.playback_sample_time = end; shared.clock_correction = 0.0; } if(fetched.failure == PlaybackFailure::Unauthorized && shared.lyrics) { shared.lyrics.reset(); ++shared.track_generation; ++shared.request_epoch; }
                shared.playback.connection_lost = true; shared.playback.access_denied = fetched.failure == PlaybackFailure::Unauthorized; shared.playback.error_message = terminal_text(fetched.message); shared.playback.end_pending = false; if(!shared.have_playback || fetched.failure == PlaybackFailure::Unauthorized) shared.status = terminal_text(fetched.message); }
            last_change = shared.last_track_change;
        }
        if(notify) shared.cv.notify_all();
        const bool fast = std::chrono::duration<double>(end - last_change).count() < config.track_change_sync_seconds;
        failures = fetched ? 0 : std::min(5u,failures + 1);
        const int interval = failures ? std::min(5000,200 * (1 << (failures - 1))) + static_cast<int>(Clock::now().time_since_epoch().count() % 37) : fast ? std::min(config.track_change_poll_ms,config.sync_poll_ms) : std::min(config.playback_poll_ms,std::max(config.sync_poll_ms,fetched->state == "paused" ? 300 : 150));
        std::unique_lock<std::mutex> wait_lock(shared.mutex);
        shared.cv.wait_until(wait_lock,start + std::chrono::milliseconds(interval),[&] { const auto current = configs.snapshot(); return !g_running || shared.poll_now || current.api_host != config.api_host || current.api_port != config.api_port || current.apptoken != config.apptoken; });
        shared.poll_now = false;
    }
}
bool accept_lyrics(SharedRuntime& shared,Lyrics lyrics,const Config& config) {
    normalize_line_timings(lyrics,shared.playback.duration,config.estimate_unsynced);
    const std::string signature = lyrics_signature(lyrics);
    if(lyrics.lines.empty() || std::none_of(lyrics.lines.begin(),lyrics.lines.end(),[](const LyricLine& line){return !line.empty && !trim(line.text).empty();})) return false;
    const bool exact_identity = !lyrics.id.empty() && lyrics.id == shared.playback.track_id;
    const bool changed_content = shared.lyrics && signature != shared.lyrics->signature;
    if((!shared.lyrics && !exact_identity) || changed_content) {
        if(shared.candidate_lyrics_signature == signature) ++shared.candidate_lyrics_samples;
        else { shared.candidate_lyrics_signature = signature; shared.candidate_lyrics_samples = 1; }
        const bool previous_content = signature == shared.previous_lyrics_signature || std::any_of(shared.lyrics_cache.begin(),shared.lyrics_cache.end(),[&](const auto& entry){return entry.first != shared.track_key && entry.second->signature == signature;});
        const bool known_other_id = !exact_identity && std::find(shared.recent_track_ids.begin(),shared.recent_track_ids.end(),lyrics.id) != shared.recent_track_ids.end();
        if(!shared.lyrics && (previous_content || known_other_id) && std::chrono::duration<double>(Clock::now() - shared.last_track_change).count() < std::max(3.2,config.track_change_sync_seconds * 2.0)) return false;
        if(shared.candidate_lyrics_samples < 2) return false;
    } else { shared.candidate_lyrics_signature.clear(); shared.candidate_lyrics_samples = 0; }
    auto timing = [](const Lyrics& value) { std::ostringstream out; out << std::setprecision(17); for(const auto& line : value.lines) { out << line.start << ',' << line.end << ';'; for(const auto& word : line.words) out << word.text << ':' << word.start << ',' << word.end << ';'; } return out.str(); };
    const std::string timing_hash = timing(lyrics);
    if(!shared.lyrics || signature != shared.lyrics->signature || timing_hash != shared.lyrics->timing_hash || lyrics.id != shared.lyrics->id || lyrics.provider != shared.lyrics->provider || lyrics.timing_type != shared.lyrics->timing_type) {
        for(auto& line : lyrics.lines) { line.glyphs = build_glyph_schedule(line); std::ostringstream start,end; start << std::fixed << std::setprecision(3) << line.start; end << std::fixed << std::setprecision(3) << line.end; line.layer_times = {start.str(),end.str()}; }
        lyrics.signature = signature; lyrics.timing_hash = timing_hash; lyrics.visual_key = lyrics.id + '\x1f' + lyrics.provider + '\x1f' + lyrics.timing_type + '\x1f' + std::to_string(lyrics.lines.size()); shared.lyrics = std::make_shared<Lyrics>(std::move(lyrics)); }
    shared.status.clear();
    return true;
}
void lyrics_worker(SharedRuntime& shared,ConfigStore& configs) {
    while(g_running) {
        const Config config = configs.snapshot();
        g_request_endpoint = ApiEndpoint{config.api_host,config.api_port,config.connect_timeout_ms};
        std::uint64_t generation = 0,epoch = 0;
        {
            std::unique_lock<std::mutex> lock(shared.mutex);
            generation = shared.track_generation; epoch = shared.request_epoch;
            if(shared.track_key.empty() || shared.playback.transition_pending || shared.playback.access_denied) { shared.cv.wait_for(lock,std::chrono::milliseconds(config.sync_poll_ms)); continue; }
        }
        auto cancelled = [&] { std::lock_guard<std::mutex> lock(shared.mutex); return shared.track_generation != generation || shared.request_epoch != epoch || shared.playback.transition_pending; };
        auto result = fetch_lyrics(config.apptoken,cancelled);
        if(!g_running) break;
        bool loaded = false;
        bool settling = false;
        bool missing_lyrics = false;
        bool no_lyrics = false;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            const Config current = configs.snapshot();
            if(generation != shared.track_generation || epoch != shared.request_epoch || shared.playback.transition_pending || current.api_host != config.api_host || current.api_port != config.api_port || current.apptoken != config.apptoken) continue;
            settling = std::chrono::duration<double>(Clock::now() - shared.last_track_change).count() < config.track_change_sync_seconds;
            if(result.status == LyricsStatus::Ok && result.lyrics) {
                const bool empty = std::none_of(result.lyrics->lines.begin(),result.lyrics->lines.end(),[](const LyricLine& line){return !line.empty && !trim(line.text).empty();});
                no_lyrics = empty && !settling;
                loaded = accept_lyrics(shared,std::move(*result.lyrics),config);
                if(!loaded && !shared.lyrics && !settling) shared.status = empty ? "No lyrics available" : "Waiting for updated lyrics…";
            } else if(result.status == LyricsStatus::NoTrackOrLyrics) {
                no_lyrics = result.message.find("LYRICS_NOT_FOUND") != std::string::npos;
                if(!shared.lyrics && !settling) shared.status = result.message.find("LYRICS_NOT_FOUND") != std::string::npos ? "No lyrics available" : "Waiting for updated lyrics…";
            } else if(result.status == LyricsStatus::Unauthorized) {
                if(!shared.lyrics) shared.status = "Cider token no longer has lyrics access";
            } else if(!result.message.empty() && !shared.lyrics && !settling) shared.status = result.message;
            missing_lyrics = !shared.lyrics;
        }
        const int wait_ms = (loaded || !missing_lyrics || no_lyrics) ? config.lyrics_poll_ms : config.lyrics_change_retry_ms;
        std::unique_lock<std::mutex> lock(shared.mutex);
        shared.cv.wait_for(lock,std::chrono::milliseconds(wait_ms),[&] { return !g_running || shared.track_generation != generation || shared.request_epoch != epoch || shared.playback.transition_pending; });
    }
}
std::vector<std::string> utf8_units(const std::string& s) {
    std::vector<std::string> out;
    out.reserve(s.size());
    bool join_next = false,regional = false;
    for(size_t i = 0;i < s.size();) {
        const unsigned char first = static_cast<unsigned char>(s[i]);
        size_t n = first < 0x80 ? 1 : first >= 0xC2 && first <= 0xDF ? 2 : first >= 0xE0 && first <= 0xEF ? 3 : first >= 0xF0 && first <= 0xF4 ? 4 : 0;
        std::uint32_t cp = n == 1 ? first : n ? first & ((1u << (7 - n)) - 1) : 0;
        bool valid = n && i + n <= s.size();
        for(size_t k = 1;valid && k < n;++k) { const auto c = static_cast<unsigned char>(s[i + k]); valid = (c & 0xC0) == 0x80; cp = (cp << 6) | (c & 0x3F); }
        valid = valid && !(n == 2 && cp < 0x80) && !(n == 3 && cp < 0x800) && !(n == 4 && cp < 0x10000) && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF);
        if(!valid) { out.push_back("�"); ++i; join_next = false; regional = false; continue; }
        const bool mark = (cp >= 0x300 && cp <= 0x36F) || (cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) || (cp >= 0xFE20 && cp <= 0xFE2F) || (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0xE0100 && cp <= 0xE01EF) || (cp >= 0x1F3FB && cp <= 0x1F3FF) || cp == 0x200D;
        const bool flag = cp >= 0x1F1E6 && cp <= 0x1F1FF;
        if(!out.empty() && (mark || join_next || (flag && regional))) out.back() += s.substr(i,n);
        else out.push_back(s.substr(i,n));
        join_next = cp == 0x200D; regional = flag && !regional; i += n;
    }
    return out;
}
std::vector<TimedGlyph> build_glyph_schedule(const LyricLine& line) {
    const auto units = utf8_units(line.text);
    std::vector<size_t> offsets;
    std::vector<TimedGlyph> glyphs;
    offsets.reserve(units.size()); glyphs.reserve(units.size());
    size_t byte = 0;
    for(const auto& unit : units) { offsets.push_back(byte); byte += unit.size(); glyphs.push_back({unit,line.start}); }
    line.glyphs_are_uniform = true;
    auto distribute = [&](size_t begin,size_t end,double start,double finish) {
        if(end <= begin) return;
        const double duration = std::max(0.0,finish - start);
        for(size_t i = begin;i < end;++i) { glyphs[i].onset = start + duration * static_cast<double>(i - begin) / static_cast<double>(end - begin); glyphs[i].duration = duration / static_cast<double>(end - begin); }
        if(duration > 0.0 && end - begin > 1) line.glyphs_are_uniform = false;
    };
    if(line.words.empty() || units.empty()) { distribute(0,glyphs.size(),line.start,line.end); return glyphs; }
    auto normalized_unit = [](const std::string& unit) {
        if(unit.size() == 1) { const unsigned char c = static_cast<unsigned char>(unit[0]); if(c <= 32 || c == 127 || std::ispunct(c)) return std::string{}; return std::string(1,static_cast<char>(std::tolower(c))); }
        if(unit == "’" || unit == "‘" || unit == "“" || unit == "”" || unit == "–" || unit == "—" || unit == "…" || unit == " " || unit == "�") return std::string{};
        return unit;
    };
    std::string normalized;
    std::vector<size_t> mapping;
    bool mapped = false;
    size_t next_glyph = 0,search_pos = 0;
    double previous_end = line.start;
    for(const auto& word : line.words) {
        const std::string text = trim(word.text);
        if(text.empty()) continue;
        size_t pos = line.text.find(text,search_pos),end_pos = pos == std::string::npos ? pos : pos + text.size();
        if(pos != search_pos) {
            if(!mapped) { for(size_t i = 0;i < units.size();++i) { const std::string value = normalized_unit(units[i]); normalized += value; mapping.insert(mapping.end(),value.size(),i); } mapped = true; }
            std::string needle; for(const auto& unit : utf8_units(text)) needle += normalized_unit(unit);
            const auto first = std::lower_bound(mapping.begin(),mapping.end(),next_glyph);
            const size_t found = needle.empty() ? std::string::npos : normalized.find(needle,static_cast<size_t>(first - mapping.begin()));
            if(found != std::string::npos) {
                const size_t begin = mapping[found],end = mapping[found + needle.size() - 1] + 1;
                if(pos == std::string::npos || offsets[begin] < pos) { pos = offsets[begin]; end_pos = end < offsets.size() ? offsets[end] : line.text.size(); }
            }
        }
        if(pos == std::string::npos) continue;
        const size_t begin = static_cast<size_t>(std::lower_bound(offsets.begin(),offsets.end(),pos) - offsets.begin());
        const size_t end = static_cast<size_t>(std::lower_bound(offsets.begin(),offsets.end(),end_pos) - offsets.begin());
        if(begin < next_glyph || end <= begin) continue;
        const double start = std::max(line.start,word.start);
        const double finish = line.end > start ? std::min(line.end,std::max(start,word.end)) : std::max(start,word.end);
        distribute(next_glyph,begin,previous_end,start);
        distribute(begin,end,start,finish);
        line.glyphs_are_uniform = false;
        previous_end = finish; next_glyph = end; search_pos = end_pos;
    }
    distribute(next_glyph,glyphs.size(),previous_end,std::max(previous_end,line.end));
    return glyphs;
}
}

#endif
