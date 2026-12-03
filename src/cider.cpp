// Everything that talks to Cider: the app token, playback, lyrics and keeping the lyrics clock in time.
#include "json.hpp"

namespace cider {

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
// Some community lyrics have one word per line with indentation, so the text is full of newlines and spaces.
// This squeezes every run of spaces into one and cuts them off both ends.
std::string single_spaced(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += c;
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
std::optional<Lyrics> parse_lyrics_payload(const std::string& body) {
    if (body.size() > 2 * 1024 * 1024) {
        g_http_error = "Lyrics payload exceeds 2 MiB";
        return std::nullopt;
    }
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
    if (lines->items().size() > 2000) {
        g_http_error = "Lyrics exceed 2000 lines";
        return std::nullopt;
    }
    size_t total_text = 0, total_words = 0;
    for (const auto& item : lines->items()) {
        const std::string text = get_string(&item, "text");
        total_text += text.size();
        const Json* words = item.get("words");
        if (words && words->is_array()) {
            total_words += words->items().size();
            if (words->items().size() > 512) {
                g_http_error = "Lyric line exceeds 512 words";
                return std::nullopt;
            }
            for (const auto& word : words->items())
                if (string_from_any(&word, {"text", "word", "value"}).size() > 1024) {
                    g_http_error = "Lyric word exceeds 1024 bytes";
                    return std::nullopt;
                }
        }
        if (text.size() > 4096 || total_text > 262144 || total_words > 20000) {
            g_http_error = "Lyrics exceed text/word rendering limits";
            return std::nullopt;
        }
    }
    for (const Json& item : lines->items()) {
        if (!item.is_object()) continue;
        LyricLine line;
        line.start = get_number(&item, "start", 0.0);
        line.end = get_number(&item, "end", 0.0);
        line.text = single_spaced(terminal_text(get_string(&item, "text")));
        line.empty = get_bool(&item, "empty", line.text.empty());
        line.is_duet = get_bool(&item, "isDuet", false);
        line.is_background = get_bool(&item, "isBackground", false);
        const Json* words = item.get("words");
        if (words && words->is_array()) {
            for (const Json& wi : words->items()) {
                if (!wi.is_object()) continue;
                WordTiming w;
                w.text = single_spaced(terminal_text(string_from_any(&wi, {"text", "word", "value"})));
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
    for (auto& line : lyrics.lines) {
        line.start = std::max(0.0, line.start);
        line.end = std::max(0.0, line.end);
        if (line.start == 0.0 && line.end == 0.0 && !line.words.empty()) {
            line.start = line.words.front().start;
            for (const auto& word : line.words) {
                line.start = std::min(line.start, word.start);
                line.end = std::max(line.end, word.end);
            }
        }
    }
    bool has_real_timing = false;
    for (const auto& line : lyrics.lines)
        if (line.start > 0.001 || line.end > 0.001) has_real_timing = true;
    std::stable_sort(lyrics.lines.begin(), lyrics.lines.end(),
                     [](const LyricLine& a, const LyricLine& b) { return a.start < b.start; });
    for (size_t i = 0; i < lyrics.lines.size(); ++i) {
        auto& line = lyrics.lines[i];
        std::stable_sort(line.words.begin(), line.words.end(),
                         [](const WordTiming& a, const WordTiming& b) { return a.start < b.start; });
        if (line.end <= line.start) {
            for (size_t j = i + 1; j < lyrics.lines.size(); ++j) {
                if (lyrics.lines[j].start > line.start) {
                    line.end = lyrics.lines[j].start;
                    break;
                }
            }
            if (line.end <= line.start && duration > line.start) line.end = duration;
        }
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
enum class PlaybackFailure { None, Network, Unauthorized, Server, InvalidResponse };
struct PlaybackFetch {
    std::optional<Playback> value;
    PlaybackFailure failure = PlaybackFailure::None;
    std::string message;
    explicit operator bool() const { return value.has_value(); }
    Playback& operator*() { return *value; }
    const Playback* operator->() const { return &*value; }
};
PlaybackFetch fetch_playback(const std::string& token) {
    const auto request_start = Clock::now();
    auto r = http_request("GET", "/api/v2/playback", token);
    const auto request_end = Clock::now();
    if (!r) return {std::nullopt, PlaybackFailure::Network, "Cider connection failed: " + g_http_error};
    if (r->status == 401 || r->status == 403)
        return {std::nullopt, PlaybackFailure::Unauthorized,
                "Cider token needs playback access; update apptoken or restart to authorize"};
    if (r->status != 200)
        return {std::nullopt, PlaybackFailure::Server,
                "Cider HTTP " + std::to_string(r->status) + ": " + api_error_message(*r)};
    auto root = parse_json(r->body);
    if (!root) return {std::nullopt, PlaybackFailure::InvalidResponse, "Invalid Cider playback response"};
    const Json* data = root->get("data");
    if (!data) return {std::nullopt, PlaybackFailure::InvalidResponse, "Invalid Cider playback response"};
    Playback p;
    p.observed_at = request_end;
    p.observation_rtt = std::chrono::duration<double>(request_end - request_start).count();
    p.state = get_string(data, "state");
    if (p.state.empty())
        return {std::nullopt, PlaybackFailure::InvalidResponse, "Cider playback response is missing state"};
    p.rate = get_number(data, "rate", 1.0);
    const Json* now_playing = data->get("nowPlaying");
    p.track_id = string_from_any(now_playing, {"id", "songId"});
    if (p.track_id.empty() && now_playing) p.track_id = get_string(now_playing->get("playParams"), "id");
    p.name = get_string(now_playing, "name");
    p.artist = get_string(now_playing, "artistName");
    p.album = get_string(now_playing, "albumName");
    p.artwork_url = get_string(now_playing ? now_playing->get("artwork") : nullptr, "url");
    for (const char* placeholder : {"{w}", "{h}"})
        for (size_t at; (at = p.artwork_url.find(placeholder)) != std::string::npos;)
            p.artwork_url.replace(at, 3, "300");
    const Json* time = data->get("time");
    auto current = number_from_any(time, {"currentTime"});
    if (!current &&
        !(playback_track_key(p).empty() && (lower_ascii(p.state) == "stopped" || lower_ascii(p.state) == "stop")))
        return {std::nullopt, PlaybackFailure::InvalidResponse, "Invalid Cider playback response"};
    p.current = current.value_or(0.0);
    p.duration = get_number(time, "duration", get_number(now_playing, "durationInMillis", 0.0) / 1000.0);
    if (!std::isfinite(p.current) || !std::isfinite(p.duration) || !std::isfinite(p.rate) || p.current < 0.0 ||
        p.duration < 0.0 || p.rate < 0.0)
        return {std::nullopt, PlaybackFailure::InvalidResponse, "Invalid Cider playback response"};
    p.current = std::max(0.0, p.current);
    p.duration = std::max(0.0, p.duration);
    p.rate = std::clamp(p.rate, 0.0, 4.0);
    p.state = lower_ascii(p.state);
    if (p.state == "pause")
        p.state = "paused";
    else if (p.state == "stop")
        p.state = "stopped";
    else if (p.state == "play")
        p.state = "playing";
    if (p.state == "playing" && p.rate <= 0.0) p.rate = 1.0;
    return {std::move(p), PlaybackFailure::None, {}};
}
enum class LyricsStatus { Ok, NoTrackOrLyrics, Unauthorized, Error };
struct LyricsFetch {
    LyricsStatus status = LyricsStatus::Error;
    std::optional<Lyrics> lyrics;
    std::string message;
};
LyricsFetch fetch_lyrics(const std::string& token, const std::function<bool()>& cancelled = {}) {
    auto r = http_request("GET", "/api/v2/lyrics/current?words=true", token, {}, 60000, cancelled);
    if (!r) return {LyricsStatus::Error, std::nullopt, "Cider connection failed"};
    if (r->status == 200) {
        auto lyrics = parse_lyrics_payload(r->body);
        if (!lyrics)
            return {LyricsStatus::Error, std::nullopt,
                    g_http_error.empty() ? "Could not parse Cider lyrics response" : g_http_error};
        return {LyricsStatus::Ok, std::move(lyrics), {}};
    }
    if (r->status == 404 || r->status == 504)
        return {LyricsStatus::NoTrackOrLyrics, std::nullopt, api_error_message(*r)};
    if (r->status == 401 || r->status == 403) return {LyricsStatus::Unauthorized, std::nullopt, api_error_message(*r)};
    return {LyricsStatus::Error, std::nullopt, api_error_message(*r)};
}
enum class TokenAccess { Granted, Denied, Unavailable };
TokenAccess token_has_required_access(const std::string& token) {
    auto playback = http_request("GET", "/api/v2/playback/state", token);
    if (!playback) return TokenAccess::Unavailable;
    if (playback->status == 401 || playback->status == 403) return TokenAccess::Denied;
    if (playback->status != 200) return TokenAccess::Unavailable;
    auto lyrics = http_request("GET", "/api/v2/lyrics/current?words=false", token, {}, 60000);
    if (!lyrics) return TokenAccess::Unavailable;
    if (lyrics->status == 401 || lyrics->status == 403) return TokenAccess::Denied;
    return lyrics->status == 200 || lyrics->status == 404 || lyrics->status == 504 ? TokenAccess::Granted
                                                                                   : TokenAccess::Unavailable;
}
std::optional<std::string> request_token() {
    std::cerr << "Cider needs permission for playback position + lyrics.\n"
                 "Approve the request in Cider...\n";
    const std::string body = R"({"app_name":"Cider Terminal Lyrics","scopes":["playback","lyrics"]})";
    auto r = http_request("POST", "/api/v2/auth/request", {}, body, 130000);
    if (!r) {
        std::cerr << "Could not reach Cider during authorization.\n";
        return std::nullopt;
    }
    if (r->status != 200) {
        std::cerr << "Authorization failed: " << api_error_message(*r) << "\n";
        return std::nullopt;
    }
    auto root = parse_json(r->body);
    if (!root) {
        std::cerr << "Authorization returned invalid JSON.\n";
        return std::nullopt;
    }
    const Json* data = root->get("data");
    std::string token = get_string(data, "token");
    if (token.empty()) {
        std::cerr << "Authorization returned no token.\n";
        return std::nullopt;
    }
    bool playback = false, lyrics = false;
    const Json* scopes = data ? data->get("scopes") : nullptr;
    if (!scopes || !scopes->is_array()) {
        std::cerr << "Authorization response is missing a valid scopes array.\n";
        return std::nullopt;
    }
    if (std::any_of(scopes->items().begin(), scopes->items().end(),
                    [](const Json& scope) { return !scope.is_string(); })) {
        std::cerr << "Authorization scopes must contain only strings.\n";
        return std::nullopt;
    }
    if (scopes->is_array()) {
        for (const Json& scope : scopes->items())
            if (scope.is_string()) {
                playback = playback || scope.string() == "playback";
                lyrics = lyrics || scope.string() == "lyrics";
            }
        if (!playback || !lyrics) {
            std::cerr << "The approved token is missing playback or lyrics scope.\n";
            return std::nullopt;
        }
    }
    if (token_has_required_access(token) != TokenAccess::Granted) {
        std::cerr << "Approved token failed playback/lyrics access verification.\n";
        return std::nullopt;
    }
    return token;
}
std::optional<std::string> ensure_token(Config& config, const std::filesystem::path& config_path) {
    if (!config.apptoken.empty()) {
        const auto access = token_has_required_access(config.apptoken);
        if (access == TokenAccess::Granted) return config.apptoken;
        if (access == TokenAccess::Unavailable) {
            std::cerr << "Cider did not respond while verifying access. The saved token has been kept.\n";
            return std::nullopt;
        }
        std::cerr << "The apptoken in the config file was rejected by Cider.\n"
                  << "Config: " << config_path.string() << "\n";
        if (!config.auto_authorize) return std::nullopt;
    } else if (!config.auto_authorize) {
        std::cerr << "No apptoken is configured. Add one to:\n" << config_path.string() << "\n";
        return std::nullopt;
    }
    auto requested = request_token();
    if (!requested) return std::nullopt;
    const std::string previous_token = config.apptoken;
    config.apptoken = *requested;
    if (!save_config(config, config_path, {"apptoken"}, previous_token)) {
        std::cerr << "Could not safely save token: the config changed or the write failed.\n";
        return std::nullopt;
    }
    std::cerr << "Saved the Cider apptoken to:\n" << config_path.string() << "\n";
    return requested;
}
std::string lyrics_signature(const Lyrics& lyrics) {
    if (lyrics.lines.empty()) return {};
    std::ostringstream signature;
    for (const auto& line : lyrics.lines)
        signature << line.text.size() << ':' << line.text << ':' << line.is_background << ':' << line.is_duet << ';';
    return signature.str();
}
std::string playback_track_key(const Playback& p) {
    if (!p.track_id.empty()) return "id:" + p.track_id;
    if (!p.name.empty() || !p.artist.empty()) {
        std::ostringstream s;
        s << "meta:" << p.name << '\x1f' << p.artist << '\x1f' << p.album;
        return s.str();
    }
    return {};
}
void sleep_interruptibly_until(Clock::time_point target) {
    while (g_running) {
        auto now = Clock::now();
        if (now >= target) return;
        auto remain = target - now;
        if (remain > std::chrono::milliseconds(50))
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        else
            std::this_thread::sleep_until(target);
    }
}
// How long it takes to fade in a clock fix. Cider's time wobbles a little on every poll, and when we fixed it
// too fast the lyrics clock kept speeding up and slowing down, so the current letter looked jumpy.
double sync_decay_seconds(double correction, double rate, const Config& config) {
    return std::max(0.6 / config.sync_correction, std::abs(correction) / std::max(0.000001, rate * 0.25));
}
double playback_position(const Playback& playback, Clock::time_point sample, Clock::time_point now, double correction,
                         const Config& config) {
    double elapsed = std::max(0.0, std::chrono::duration<double>(now - sample).count());
    if (playback.connection_lost) elapsed = 0.0;
    const bool coasting = playback.state != "paused" && playback.state != "playing" && playback.current > 0.0 &&
                          playback.duration > playback.current && playback.motion_until > sample;
    if (coasting)
        elapsed =
            std::min(elapsed, std::max(0.0, std::chrono::duration<double>(playback.motion_until - sample).count()));
    double position = playback.current;
    if (playback.state == "playing" || coasting) {
        const double decay = sync_decay_seconds(correction, playback.rate, config);
        position += elapsed * playback.rate + correction * std::exp(-elapsed / decay);
    }
    return playback.duration > 0.0 ? std::clamp(position, 0.0, playback.duration) : std::max(0.0, position);
}
// Takes a new playback sample from Cider and updates our clock. Returns true if something important changed.
bool apply_playback(SharedRuntime& shared, Playback fetched, Clock::time_point sample, double round_trip,
                    const Config& config) {
    if (fetched.state == "playing" && fetched.rate <= 0.0) fetched.rate = 1.0;
    const double previous_position =
        playback_position(shared.playback, shared.playback_sample_time, sample, shared.clock_correction, config);
    if (fetched.state != "stopped" && playback_track_key(fetched).empty() && !shared.track_key.empty()) {
        fetched.track_id = shared.playback.track_id;
        fetched.name = shared.playback.name;
        fetched.artist = shared.playback.artist;
        fetched.album = shared.playback.album;
        fetched.artwork_url = shared.playback.artwork_url;
    }
    std::string key = playback_track_key(fetched);
    const bool same_metadata = !fetched.name.empty() && !fetched.artist.empty() &&
                               fetched.name == shared.playback.name && fetched.artist == shared.playback.artist &&
                               fetched.album == shared.playback.album &&
                               std::abs(fetched.duration - shared.playback.duration) < 1.0;
    if (key != shared.track_key && same_metadata && std::abs(fetched.current - previous_position) < 1.0) {
        key = shared.track_key;
        fetched.track_id = shared.playback.track_id;
    }
    auto remember_id = [&](const std::string& id) {
        if (id.empty()) return;
        auto& ids = shared.recent_track_ids;
        ids.erase(std::remove(ids.begin(), ids.end(), id), ids.end());
        ids.push_back(id);
        if (ids.size() > 16) ids.erase(ids.begin());
    };
    remember_id(shared.playback.track_id);
    remember_id(fetched.track_id);
    const bool was_pending = shared.playback.transition_pending;
    auto hold = [&] {
        if (!was_pending) ++shared.request_epoch;
        shared.playback.transition_pending = true;
        shared.playback.end_pending = false;
        if (fetched.state != shared.playback.state) {
            shared.playback.current = previous_position;
            shared.playback_sample_time = sample;
            shared.clock_correction = 0.0;
            shared.playback.state = fetched.state;
        }
        return !was_pending;
    };
    if (!shared.track_key.empty() && key != shared.track_key) {
        if (shared.pending_track_samples > 0 && shared.pending_track_key == key)
            ++shared.pending_track_samples;
        else {
            shared.pending_track_key = key;
            shared.pending_track_samples = 1;
            ++shared.request_epoch;
        }
        if (shared.pending_track_samples < 2) return hold();
    } else {
        shared.pending_track_key.clear();
        shared.pending_track_samples = 0;
    }
    const bool reset = !key.empty() && key == shared.track_key && shared.playback.time_coherent &&
                       fetched.state != "stopped" && previous_position > 2.0 && fetched.current < 1.5 &&
                       previous_position - fetched.current > 2.0;
    if (reset) {
        if (!shared.pending_restart) shared.pending_restart = sample;
        const double pending_seconds = std::chrono::duration<double>(sample - *shared.pending_restart).count();
        if (pending_seconds < 0.10) return hold();
    }
    shared.pending_restart.reset();
    shared.pending_track_key.clear();
    shared.pending_track_samples = 0;
    const bool track_changed = key != shared.track_key;
    const bool state_changed = shared.have_playback && fetched.state != shared.playback.state;
    fetched.motion_until = fetched.state == "playing"                    ? sample + std::chrono::milliseconds(350)
                           : !track_changed && fetched.state != "paused" ? shared.playback.motion_until
                                                                         : Clock::time_point{};
    if (!track_changed && fetched.state != "playing" && fetched.state != "paused" &&
        fetched.motion_until != Clock::time_point{} && shared.playback.duration > previous_position) {
        fetched.current = previous_position;
        fetched.duration = shared.playback.duration;
        fetched.rate = shared.playback.rate;
    }
    if (!track_changed && fetched.state == "stopped" && fetched.current < 1.5 && previous_position > 2.0)
        fetched.current = previous_position;
    const bool continuous = shared.have_playback && !shared.playback.connection_lost && !track_changed &&
                            !state_changed && !reset && fetched.state == "playing" &&
                            fetched.rate == shared.playback.rate;
    const double raw_position = fetched.current;
    const bool repeated = continuous && std::abs(raw_position - shared.last_raw_position) < 0.000001;
    if (track_changed) {
        fetched.time_coherent = fetched.state != "playing";
        shared.previous_track_position = previous_position;
        shared.initial_track_position = raw_position;
    } else if (!shared.playback.time_coherent) {
        const bool left_old_clock = shared.initial_track_position < 1.5 ||
                                    std::abs(shared.initial_track_position - shared.previous_track_position) > 1.0 ||
                                    std::abs(raw_position - shared.previous_track_position) > 1.0;
        const bool near_start =
            raw_position <= 0.08 || (raw_position < 1.5 && (raw_position > shared.last_raw_position + 0.03 ||
                                                            shared.last_raw_position - raw_position > 0.15));
        const bool advancing =
            raw_position > shared.last_raw_position + 0.03 && std::abs(raw_position - previous_position) < 0.75;
        const bool stable_sample =
            repeated && std::chrono::duration<double>(sample - shared.last_track_change).count() >= 0.15;
        fetched.time_coherent =
            fetched.state != "playing" || (left_old_clock && (near_start || advancing || stable_sample));
    }
    fetched.observed_at = sample;
    const double lead = config.song_transition_seconds * 0.5 * fetched.rate;
    fetched.end_pending = continuous && !repeated && fetched.time_coherent && fetched.duration > 0.0 &&
                          std::abs(fetched.duration - shared.playback.duration) < 1.0 &&
                          raw_position >= fetched.duration - lead && raw_position <= fetched.duration + 0.1 &&
                          std::abs(raw_position - previous_position) < 1.0;
    shared.playback.transition_pending = false;
    if (repeated) {
        shared.playback.duration = fetched.duration;
        shared.playback.observed_at = sample;
        shared.playback.motion_until = fetched.motion_until;
        shared.playback.time_coherent = fetched.time_coherent;
        shared.playback.end_pending = false;
        shared.playback.connection_lost = false;
        shared.playback.error_message.clear();
        return was_pending;
    }
    shared.last_raw_position = raw_position;
    if (fetched.state == "playing" && config.sync_sample_point == "midpoint")
        fetched.current += std::clamp(fetched.observation_rtt >= 0.0 ? fetched.observation_rtt : round_trip, 0.0,
                                      static_cast<double>(config.sync_max_rtt_ms) / 1000.0) *
                           0.5 * fetched.rate;
    // Cider only updates its time about once a second, and not at all when you pause or play, so it can be almost
    // a second old. Then we keep our own clock and freeze it right where the lyrics are on screen, so pausing never
    // jumps back. A bigger difference means you really seeked, so then we use Cider's time.
    const bool transport = (shared.playback.state == "playing" || shared.playback.state == "paused") &&
                           (fetched.state == "playing" || fetched.state == "paused");
    if (!track_changed && !reset && shared.playback.time_coherent && transport &&
        (state_changed || fetched.state == "paused") && fetched.current <= previous_position + 0.25 &&
        fetched.current >= previous_position - 1.5)
        fetched.current = previous_position;
    const double error = previous_position - fetched.current;
    shared.clock_correction = 0.0;
    if (!track_changed && state_changed && !reset && !config.sync_resync_on_state_change &&
        std::abs(error) * 1000.0 < config.sync_seek_threshold_ms)
        fetched.current = previous_position;
    if (continuous && std::abs(error) * 1000.0 < config.sync_seek_threshold_ms) {
        if (std::abs(error) * 1000.0 <= config.sync_deadzone_ms)
            fetched.current = previous_position;
        else
            shared.clock_correction = error;
    }
    if (track_changed) {
        if (shared.lyrics) {
            shared.previous_lyrics_signature = shared.lyrics->signature;
            auto& cache = shared.lyrics_cache;
            cache.erase(std::remove_if(cache.begin(), cache.end(),
                                       [&](const auto& item) { return item.first == shared.track_key; }),
                        cache.end());
            cache.emplace_back(shared.track_key, shared.lyrics);
            if (cache.size() > 8) cache.erase(cache.begin());
        }
        shared.lyrics.reset();
        for (const auto& item : shared.lyrics_cache)
            if (item.first == key) {
                shared.lyrics = item.second;
                break;
            }
        shared.candidate_lyrics_signature.clear();
        shared.candidate_lyrics_samples = 0;
        shared.status = shared.lyrics ? "" : key.empty() ? "Waiting for a song…" : "Loading lyrics…";
        shared.last_track_change = sample;
        ++shared.track_generation;
        ++shared.request_epoch;
    }
    shared.track_key = key;
    shared.playback = std::move(fetched);
    shared.have_playback = true;
    shared.playback_sample_time = sample;
    return track_changed || state_changed || was_pending;
}
// Runs on its own thread and asks Cider for the playback state over and over.
void playback_worker(SharedRuntime& shared, ConfigStore& configs) {
    unsigned failures = 0;
    while (g_running) {
        const Config config = configs.snapshot();
        g_request_endpoint = ApiEndpoint{config.api_host, config.api_port, config.connect_timeout_ms};
        const auto start = Clock::now();
        auto fetched = fetch_playback(config.apptoken);
        const auto end = Clock::now();
        bool notify = false;
        Clock::time_point last_change;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            const Config current_config = configs.snapshot();
            const bool current_endpoint = config.apptoken == current_config.apptoken &&
                                          config.api_host == current_config.api_host &&
                                          config.api_port == current_config.api_port;
            if (current_endpoint && fetched)
                notify = apply_playback(shared, *fetched, fetched->observed_at,
                                        std::chrono::duration<double>(end - start).count(), config);
            if (current_endpoint && !fetched) {
                if (!shared.playback.connection_lost) {
                    shared.playback.current = playback_position(shared.playback, shared.playback_sample_time, end,
                                                                shared.clock_correction, config);
                    shared.playback_sample_time = end;
                    shared.clock_correction = 0.0;
                }
                if (fetched.failure == PlaybackFailure::Unauthorized && shared.lyrics) {
                    shared.lyrics.reset();
                    ++shared.track_generation;
                    ++shared.request_epoch;
                }
                shared.playback.connection_lost = true;
                shared.playback.access_denied = fetched.failure == PlaybackFailure::Unauthorized;
                shared.playback.error_message = terminal_text(fetched.message);
                shared.playback.end_pending = false;
                if (!shared.have_playback || fetched.failure == PlaybackFailure::Unauthorized)
                    shared.status = terminal_text(fetched.message);
            }
            last_change = shared.last_track_change;
        }
        if (notify) shared.cv.notify_all();
        const bool fast = std::chrono::duration<double>(end - last_change).count() < config.track_change_sync_seconds;
        failures = fetched ? 0 : std::min(5u, failures + 1);
        const int interval = failures ? std::min(5000, 200 * (1 << (failures - 1))) +
                                            static_cast<int>(Clock::now().time_since_epoch().count() % 37)
                             : fast ? std::min(config.track_change_poll_ms, config.sync_poll_ms)
                                    : std::min(config.playback_poll_ms,
                                               std::max(config.sync_poll_ms, fetched->state == "paused" ? 300 : 150));
        std::unique_lock<std::mutex> wait_lock(shared.mutex);
        shared.cv.wait_until(wait_lock, start + std::chrono::milliseconds(interval), [&] {
            const auto current = configs.snapshot();
            return !g_running || shared.poll_now || current.api_host != config.api_host ||
                   current.api_port != config.api_port || current.apptoken != config.apptoken;
        });
        shared.poll_now = false;
    }
}
bool accept_lyrics(SharedRuntime& shared, Lyrics lyrics, const Config& config) {
    normalize_line_timings(lyrics, shared.playback.duration, config.estimate_unsynced);
    const std::string signature = lyrics_signature(lyrics);
    if (lyrics.lines.empty() || std::none_of(lyrics.lines.begin(), lyrics.lines.end(), [](const LyricLine& line) {
            return !line.empty && !trim(line.text).empty();
        }))
        return false;
    const bool exact_identity = !lyrics.id.empty() && lyrics.id == shared.playback.track_id;
    const bool changed_content = shared.lyrics && signature != shared.lyrics->signature;
    if ((!shared.lyrics && !exact_identity) || changed_content) {
        if (shared.candidate_lyrics_signature == signature)
            ++shared.candidate_lyrics_samples;
        else {
            shared.candidate_lyrics_signature = signature;
            shared.candidate_lyrics_samples = 1;
        }
        const bool previous_content =
            signature == shared.previous_lyrics_signature ||
            std::any_of(shared.lyrics_cache.begin(), shared.lyrics_cache.end(), [&](const auto& entry) {
                return entry.first != shared.track_key && entry.second->signature == signature;
            });
        const bool known_other_id =
            !exact_identity && std::find(shared.recent_track_ids.begin(), shared.recent_track_ids.end(), lyrics.id) !=
                                   shared.recent_track_ids.end();
        if (!shared.lyrics && (previous_content || known_other_id) &&
            std::chrono::duration<double>(Clock::now() - shared.last_track_change).count() <
                std::max(3.2, config.track_change_sync_seconds * 2.0))
            return false;
        if (shared.candidate_lyrics_samples < 2) return false;
    } else {
        shared.candidate_lyrics_signature.clear();
        shared.candidate_lyrics_samples = 0;
    }
    auto timing = [](const Lyrics& value) {
        std::ostringstream out;
        out << std::setprecision(17);
        for (const auto& line : value.lines) {
            out << line.start << ',' << line.end << ';';
            for (const auto& word : line.words)
                out << word.text << ':' << word.start << ',' << word.end << ';';
        }
        return out.str();
    };
    const std::string timing_hash = timing(lyrics);
    if (!shared.lyrics || signature != shared.lyrics->signature || timing_hash != shared.lyrics->timing_hash ||
        lyrics.id != shared.lyrics->id || lyrics.provider != shared.lyrics->provider ||
        lyrics.timing_type != shared.lyrics->timing_type) {
        for (auto& line : lyrics.lines) {
            line.glyphs = build_glyph_schedule(line);
            std::ostringstream start, end;
            start << std::fixed << std::setprecision(3) << line.start;
            end << std::fixed << std::setprecision(3) << line.end;
            line.layer_times = {start.str(), end.str()};
        }
        lyrics.signature = signature;
        lyrics.timing_hash = timing_hash;
        lyrics.visual_key = lyrics.id + '\x1f' + lyrics.provider + '\x1f' + lyrics.timing_type + '\x1f' +
                            std::to_string(lyrics.lines.size());
        shared.lyrics = std::make_shared<Lyrics>(std::move(lyrics));
    }
    shared.status.clear();
    return true;
}
// Runs on its own thread and fetches the lyrics whenever the song changes.
void lyrics_worker(SharedRuntime& shared, ConfigStore& configs) {
    while (g_running) {
        const Config config = configs.snapshot();
        g_request_endpoint = ApiEndpoint{config.api_host, config.api_port, config.connect_timeout_ms};
        std::uint64_t generation = 0, epoch = 0;
        {
            std::unique_lock<std::mutex> lock(shared.mutex);
            generation = shared.track_generation;
            epoch = shared.request_epoch;
            if (shared.track_key.empty() || shared.playback.transition_pending || shared.playback.access_denied) {
                shared.cv.wait_for(lock, std::chrono::milliseconds(config.sync_poll_ms));
                continue;
            }
        }
        auto cancelled = [&] {
            std::lock_guard<std::mutex> lock(shared.mutex);
            return shared.track_generation != generation || shared.request_epoch != epoch ||
                   shared.playback.transition_pending;
        };
        auto result = fetch_lyrics(config.apptoken, cancelled);
        if (!g_running) break;
        bool loaded = false;
        bool settling = false;
        bool missing_lyrics = false;
        bool no_lyrics = false;
        {
            std::lock_guard<std::mutex> lock(shared.mutex);
            const Config current = configs.snapshot();
            if (generation != shared.track_generation || epoch != shared.request_epoch ||
                shared.playback.transition_pending || current.api_host != config.api_host ||
                current.api_port != config.api_port || current.apptoken != config.apptoken)
                continue;
            settling = std::chrono::duration<double>(Clock::now() - shared.last_track_change).count() <
                       config.track_change_sync_seconds;
            if (result.status == LyricsStatus::Ok && result.lyrics) {
                const bool empty =
                    std::none_of(result.lyrics->lines.begin(), result.lyrics->lines.end(),
                                 [](const LyricLine& line) { return !line.empty && !trim(line.text).empty(); });
                no_lyrics = empty && !settling;
                loaded = accept_lyrics(shared, std::move(*result.lyrics), config);
                if (!loaded && !shared.lyrics && !settling)
                    shared.status = empty ? "No lyrics available" : "Waiting for updated lyrics…";
            } else if (result.status == LyricsStatus::NoTrackOrLyrics) {
                no_lyrics = result.message.find("LYRICS_NOT_FOUND") != std::string::npos;
                if (!shared.lyrics && !settling)
                    shared.status = result.message.find("LYRICS_NOT_FOUND") != std::string::npos
                                        ? "No lyrics available"
                                        : "Waiting for updated lyrics…";
            } else if (result.status == LyricsStatus::Unauthorized) {
                if (!shared.lyrics) shared.status = "Cider token no longer has lyrics access";
            } else if (!result.message.empty() && !shared.lyrics && !settling)
                shared.status = result.message;
            missing_lyrics = !shared.lyrics;
        }
        const int wait_ms =
            (loaded || !missing_lyrics || no_lyrics) ? config.lyrics_poll_ms : config.lyrics_change_retry_ms;
        std::unique_lock<std::mutex> lock(shared.mutex);
        shared.cv.wait_for(lock, std::chrono::milliseconds(wait_ms), [&] {
            return !g_running || shared.track_generation != generation || shared.request_epoch != epoch ||
                   shared.playback.transition_pending;
        });
    }
}
// Works out when each letter of a line should light up, using the word timings when there are any.
std::vector<TimedGlyph> build_glyph_schedule(const LyricLine& line) {
    const auto units = utf8_units(line.text);
    std::vector<size_t> offsets;
    std::vector<TimedGlyph> glyphs;
    offsets.reserve(units.size());
    glyphs.reserve(units.size());
    size_t byte = 0;
    for (const auto& unit : units) {
        offsets.push_back(byte);
        byte += unit.size();
        glyphs.push_back({unit, line.start});
    }
    line.glyphs_are_uniform = true;
    auto distribute = [&](size_t begin, size_t end, double start, double finish) {
        if (end <= begin) return;
        const double duration = std::max(0.0, finish - start);
        for (size_t i = begin; i < end; ++i) {
            glyphs[i].onset = start + duration * static_cast<double>(i - begin) / static_cast<double>(end - begin);
            glyphs[i].duration = duration / static_cast<double>(end - begin);
        }
        if (duration > 0.0 && end - begin > 1) line.glyphs_are_uniform = false;
    };
    if (line.words.empty() || units.empty()) {
        distribute(0, glyphs.size(), line.start, line.end);
        return glyphs;
    }
    auto normalized_unit = [](const std::string& unit) {
        if (unit.size() == 1) {
            const unsigned char c = static_cast<unsigned char>(unit[0]);
            if (c <= 32 || c == 127 || std::ispunct(c)) return std::string{};
            return std::string(1, static_cast<char>(std::tolower(c)));
        }
        if (unit == "’" || unit == "‘" || unit == "“" || unit == "”" || unit == "–" || unit == "—" || unit == "…" ||
            unit == " " || unit == "�")
            return std::string{};
        return unit;
    };
    std::string normalized;
    std::vector<size_t> mapping;
    bool mapped = false;
    size_t next_glyph = 0, search_pos = 0;
    double previous_end = line.start;
    for (const auto& word : line.words) {
        const std::string text = trim(word.text);
        if (text.empty()) continue;
        size_t pos = line.text.find(text, search_pos), end_pos = pos == std::string::npos ? pos : pos + text.size();
        if (pos != search_pos) {
            if (!mapped) {
                for (size_t i = 0; i < units.size(); ++i) {
                    const std::string value = normalized_unit(units[i]);
                    normalized += value;
                    mapping.insert(mapping.end(), value.size(), i);
                }
                mapped = true;
            }
            std::string needle;
            for (const auto& unit : utf8_units(text))
                needle += normalized_unit(unit);
            const auto first = std::lower_bound(mapping.begin(), mapping.end(), next_glyph);
            const size_t found = needle.empty() ? std::string::npos
                                                : normalized.find(needle, static_cast<size_t>(first - mapping.begin()));
            if (found != std::string::npos) {
                const size_t begin = mapping[found], end = mapping[found + needle.size() - 1] + 1;
                if (pos == std::string::npos || offsets[begin] < pos) {
                    pos = offsets[begin];
                    end_pos = end < offsets.size() ? offsets[end] : line.text.size();
                }
            }
        }
        if (pos == std::string::npos) continue;
        const size_t begin =
            static_cast<size_t>(std::lower_bound(offsets.begin(), offsets.end(), pos) - offsets.begin());
        const size_t end =
            static_cast<size_t>(std::lower_bound(offsets.begin(), offsets.end(), end_pos) - offsets.begin());
        if (begin < next_glyph || end <= begin) continue;
        const double start = std::max(line.start, word.start);
        const double finish =
            line.end > start ? std::min(line.end, std::max(start, word.end)) : std::max(start, word.end);
        distribute(next_glyph, begin, previous_end, start);
        distribute(begin, end, start, finish);
        line.glyphs_are_uniform = false;
        previous_end = finish;
        next_glyph = end;
        search_pos = end_pos;
    }
    distribute(next_glyph, glyphs.size(), previous_end, std::max(previous_end, line.end));
    return glyphs;
}

} // namespace cider
