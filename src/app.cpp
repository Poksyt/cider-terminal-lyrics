// The main loop of the app. It reads keys, sends actions to Cider, reloads the config and draws every frame.
#include "json.hpp"
#include "render.hpp"
#include "song_window.hpp"
#include "ui.hpp"
#include <future>
#include <csignal>

namespace cider {

static_assert(std::atomic<bool>::is_always_lock_free, "Signal handling requires lock-free atomic<bool>");
std::atomic<bool> g_running{true};
void on_signal(int) {
    g_running = false;
}
// Starts the app. Handles the command line options, connects to Cider and then runs the main loop.
int run_frontend(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
#ifndef NDEBUG
    self_check_settings();
#endif
    const std::string option = argc > 1 ? argv[1] : "";
    if (argc > 2 || (argc > 1 && option != "--help" && option != "-h" && option != "--config" &&
                     option != "--init-config" && option != "--probe" && option != "--terminal-size")) {
        std::cerr << "Unknown arguments. Use --help.\n";
        return 2;
    }
    if (argc > 1 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        std::cout << "Cider Terminal Lyrics\n\n"
                     "Run Cider first, then launch this program. Settings and apptoken\n"
                     "are read from the per-user config file. If apptoken is blank and\n"
                     "auto_authorize=true, Cider will show an authorization request.\n\n"
                     "  --config       Print the config file path\n"
                     "  --init-config  Create a default config if it does not exist\n"
                     "  --probe        Test the configured Cider API connection\n"
                     "  --terminal-size Print the currently detected terminal viewport\n\n"
                     "While running: Space play/pause, arrows seek and scroll, n/p track,\n"
                     "v view, f look, t theme, o settings, ? all keys, q quit.\n";
        return 0;
    }
    if (option == "--terminal-size") {
        const TermSize size = terminal_size();
        std::cout << size.cols << 'x' << size.rows << '\n';
        return 0;
    }
    const auto config_path = config_file_path();
    if (!config_path.is_absolute()) throw std::runtime_error("Config directory must be absolute");
    if (argc > 1 && std::string(argv[1]) == "--config") {
        std::cout << config_path.string() << '\n';
        return 0;
    }
    if (argc > 1 && std::string(argv[1]) == "--init-config") {
        (void)load_config(config_path, true);
        if (!g_config_diagnostics.empty() || !std::filesystem::is_regular_file(config_path)) {
            std::cerr << "Config initialization failed.\n";
            return 1;
        }
        std::cout << "Config: " << config_path.string() << '\n';
        return 0;
    }
    Config config = load_config(config_path, true);
    if (!g_config_diagnostics.empty()) return 2;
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
        std::cout << "Cider responded at " << endpoint_label() << "\n" << "HTTP status: " << info->status << "\n";
        if (info->status != 200) {
            std::cout << "Reachability check failed: " << api_error_message(*info) << '\n';
            return 1;
        }
        auto playback_access = http_request("GET", "/api/v2/playback/state", config.apptoken);
        auto lyric_access = http_request("GET", "/api/v2/lyrics/current?words=false", config.apptoken, {}, 60000);
        const bool playback_ok = playback_access && playback_access->status == 200;
        const bool lyrics_ok =
            lyric_access && (lyric_access->status == 200 || lyric_access->status == 404 || lyric_access->status == 504);
        std::cout << "Playback access: " << (playback_ok ? "accepted" : "failed")
                  << "\nLyrics access: " << (lyrics_ok ? "accepted" : "failed") << '\n';
        return playback_ok && lyrics_ok ? 0 : 1;
    }
    auto token = ensure_token(config, config_path);
    if (!token) return 1;
    config.apptoken = *token;
    ConfigStore config_store(config);
    Terminal terminal(config);
    SharedRuntime shared;
    struct Workers {
        SharedRuntime& shared;
        std::thread playback, lyrics;
        ~Workers() {
            g_running = false;
            shared.cv.notify_all();
            if (playback.joinable()) playback.join();
            if (lyrics.joinable()) lyrics.join();
        }
    } workers{shared, {}, {}};
    workers.playback = std::thread(playback_worker, std::ref(shared), std::ref(config_store));
    workers.lyrics = std::thread(lyrics_worker, std::ref(shared), std::ref(config_store));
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
    std::string rendered_status, rendered_state, rendered_error;
    std::array<bool, 5> rendered_flags{};
    std::array<double, 2> rendered_transport{};
    std::error_code config_ec;
    auto last_config_write = std::filesystem::last_write_time(config_path, config_ec);
    auto last_config_size = std::filesystem::file_size(config_path, config_ec);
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
    std::string spectrum_source, image_key, image_payload_key, image_payload;
    bool kitty_placed = false;
    std::vector<float> spectrum_levels;
    std::string art_url;
    std::shared_ptr<const ArtImage> art, art_from, art_mix; // the cover, the one it replaces, and the mix of both
    Clock::time_point art_changed_at{};
    int art_step = -1;
    std::string image_place;
    Rect last_art_rect{0, 0, 0, 0};
    std::future<std::string> art_frame; // the next step of a sixel or kitty cover change, made on another thread
    std::vector<std::pair<std::string, std::future<std::shared_ptr<const ArtImage>>>>
        art_jobs; // jobs for older songs just get thrown away when they finish
    auto show_toast = [&](const std::string& text) {
        toast = text;
        toast_until = Clock::now() + std::chrono::milliseconds(1800);
    };
    auto apply_live = [&](const Config& next) {
        config = next;
        config_store.update(config);
        presenter.configure(config);
        terminal.apply_config(config);
        render_dirty = true;
    };
    auto changed_keys = [](const Config& a, const Config& b) {
        std::vector<std::string> out;
        for (const auto& field : config_schema())
            if (config_value_text(a, field) != config_value_text(b, field)) out.push_back(field.key);
        return out;
    };
    auto persist = [&](const Config& before, const std::string& done) {
        const auto changed = changed_keys(before, config);
        if (changed.empty()) return;
        if (!save_config(config, config_path, changed)) {
            show_toast("Could not save the config file");
            return;
        }
        std::error_code ec;
        last_config_write = pending_config_write = std::filesystem::last_write_time(config_path, ec);
        last_config_size = pending_config_size = ec ? 0 : std::filesystem::file_size(config_path, ec);
        if (!done.empty()) show_toast(done);
    };
    auto send = [&](const std::string& path, const std::string& body, const std::string& label) {
        const ApiEndpoint endpoint{config.api_host, config.api_port, config.connect_timeout_ms};
        actions.push_back(std::async(std::launch::async, [&shared, path, body, endpoint, token = config.apptoken,
                                                          name = std::string(config.cider_branding ? "Cider" : "")] {
            g_request_endpoint = endpoint;
            auto response =
                http_request("POST", path, token, body.empty() ? "{}" : body); // Cider rejects empty JSON bodies
            {
                std::lock_guard<std::mutex> lock(shared.mutex);
                shared.poll_now = true;
            }
            shared.cv.notify_all();
            if (!response) return name.empty() ? std::string("No response") : name + " did not respond";
            if (response->status >= 200 && response->status < 300) return std::string();
            return name.empty() ? api_error_message(*response) : name + ": " + api_error_message(*response);
        }));
        show_toast(label);
    };
    while (g_running) {
        auto now = Clock::now();
        if (now >= next_config_check) {
            next_config_check = now + std::chrono::milliseconds(config.config_reload_ms);
            std::error_code ec;
            const auto write_time = std::filesystem::last_write_time(config_path, ec);
            const auto file_size = ec ? 0 : std::filesystem::file_size(config_path, ec);
            if (!ec && (write_time != pending_config_write || file_size != pending_config_size)) {
                pending_config_write = write_time;
                pending_config_size = file_size;
                config_changed_at = now;
            }
            if (!ec && (write_time != last_config_write || file_size != last_config_size) &&
                now - config_changed_at >= std::chrono::milliseconds(500) && file_size > 0) {
                std::ifstream snapshot(config_path, std::ios::binary);
                snapshot.seekg(-1, std::ios::end);
                char last = 0;
                snapshot.get(last);
                if (last != '\n') {
                    last_config_write = write_time;
                    last_config_size = file_size;
                    std::cerr << "Config reload rejected: incomplete final line. Save with a trailing newline.\n";
                    continue;
                }
                Config reloaded = load_config(config_path, false, &config);
                if (!g_config_diagnostics.empty()) {
                    last_config_write = write_time;
                    last_config_size = file_size;
                    continue;
                }
                const auto verified_write = std::filesystem::last_write_time(config_path, ec);
                const auto verified_size = ec ? 0 : std::filesystem::file_size(config_path, ec);
                if (ec || verified_write != write_time || verified_size != file_size) continue;
                if (reloaded.terminal_mode != config.terminal_mode) {
                    std::cerr << "terminal_mode takes effect after restart.\n";
                    reloaded.terminal_mode = config.terminal_mode;
                }
                render_dirty = true;
                const bool endpoint_changed = reloaded.api_host != config.api_host ||
                                              reloaded.api_port != config.api_port ||
                                              reloaded.apptoken != config.apptoken;
                config = reloaded;
                config_store.update(config);
                set_api_endpoint(config);
                if (endpoint_changed) {
                    std::lock_guard<std::mutex> lock(shared.mutex);
                    shared.playback = Playback{};
                    shared.have_playback = false;
                    shared.lyrics.reset();
                    shared.lyrics_cache.clear();
                    shared.recent_track_ids.clear();
                    shared.track_key.clear();
                    shared.pending_track_key.clear();
                    shared.pending_track_samples = 0;
                    shared.pending_restart.reset();
                    shared.previous_lyrics_signature.clear();
                    shared.candidate_lyrics_signature.clear();
                    shared.candidate_lyrics_samples = 0;
                    shared.last_raw_position = -1.0;
                    shared.clock_correction = 0.0;
                    shared.status = "Loading lyrics…";
                    ++shared.track_generation;
                    ++shared.request_epoch;
                    shared.cv.notify_all();
                }
                presenter.configure(config);
                presenter.invalidate();
                terminal.apply_config(config);
                last_config_write = write_time;
                last_config_size = file_size;
            }
        }
        if (now >= next_resize_check) {
            const TermSize live_size = terminal_size();
            if (live_size != size) {
                size = live_size;
                render_dirty = true;
            }
            next_resize_check = now + std::chrono::milliseconds(config.resize_poll_ms);
        }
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
        const double position = playback_position(playback, sample_time, now, clock_correction, config);
        double t = position;
        t += static_cast<double>(config.sync_offset_ms) / 1000.0;
        if (playback.duration > 0.0)
            t = std::clamp(t, 0.0, playback.duration);
        else
            t = std::max(0.0, t);
        for (auto it = actions.begin(); it != actions.end();) {
            if (it->wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
                ++it;
                continue;
            }
            const std::string error = it->get();
            if (!error.empty()) show_toast(error);
            it = actions.erase(it);
            render_dirty = true;
        }
        for (const int key : keys.poll()) {
            render_dirty = true;
            if (menu.open) {
                const int n = static_cast<int>(menu.fields.size());
                if (key == KeyEscape || key == 'o' || key == 'q') {
                    menu.open = false;
                    persist(menu.before, "Settings saved");
                } else if (key == KeyUp)
                    menu.selected = (menu.selected + n - 1) % n;
                else if (key == KeyDown)
                    menu.selected = (menu.selected + 1) % n;
                else if (key == KeyPageUp)
                    menu.selected = std::max(0, menu.selected - 10);
                else if (key == KeyPageDown)
                    menu.selected = std::min(n - 1, menu.selected + 10);
                else if (key == KeyHome)
                    menu.selected = 0;
                else if (key == KeyEnd)
                    menu.selected = n - 1;
                else if (key == KeyLeft || key == KeyRight || key == KeyEnter || key == 'd') {
                    Config next = config;
                    const ConfigField& field = *menu.fields[static_cast<size_t>(menu.selected)];
                    if (key == 'd')
                        std::visit([&](auto member) { next.*member = Config{}.*member; }, field.member);
                    else
                        adjust_field(next, field, key == KeyLeft ? -1 : 1);
                    apply_live(next);
                }
                continue;
            }
            if (help_open) {
                help_open = false;
                continue;
            }
            const Config before = config;
            Config next = config;
            switch (key) {
                case 'q':
                case 'Q': g_running = false; break;
                case ' ': send("/api/v2/playback/toggle", "", playback.state == "playing" ? "Pause" : "Play"); break;
                case KeyLeft:
                case KeyRight: {
                    const double base = now < seek_hold_until ? seek_target : position;
                    seek_target = std::max(0.0, base + (key == KeyLeft ? -1 : 1) * config.seek_seconds);
                    if (playback.duration > 0.0) seek_target = std::min(seek_target, playback.duration);
                    seek_hold_until = now + std::chrono::milliseconds(800);
                    char body[64];
                    std::snprintf(body, sizeof(body), "{\"position\":%.3f}", seek_target);
                    send("/api/v2/playback/seek", body, "Seek " + clock_text(seek_target));
                    break;
                }
                case 'n': send("/api/v2/playback/next", "", "Next track"); break;
                case 'p': send("/api/v2/playback/previous", "", "Previous track"); break;
                case 's': send("/api/v2/playback/shuffle/toggle", "", "Shuffle toggled"); break;
                case 'r': send("/api/v2/playback/repeat/toggle", "", "Repeat toggled"); break;
                case KeyUp:
                case KeyDown:
                case KeyPageUp:
                case KeyPageDown:
                    visual_state.manual_scroll += key == KeyUp ? -1 : key == KeyDown ? 1 : key == KeyPageUp ? -5 : 5;
                    visual_state.manual_until = now + std::chrono::seconds(4);
                    break;
                case '[':
                case ']':
                    next.sync_offset_ms = std::clamp(next.sync_offset_ms + (key == ']' ? 50 : -50), -3000, 3000);
                    show_toast("Sync offset " + std::string(next.sync_offset_ms > 0 ? "+" : "") +
                               std::to_string(next.sync_offset_ms) + " ms");
                    break;
                case 'v':
                    next.view = next.view == "list" ? "focus" : next.view == "focus" ? "compact" : "list";
                    show_toast("View: " + next.view);
                    break;
                case 'f':
                    next.look = next.look == "modern" ? "classic" : "modern";
                    show_toast("Look: " + next.look);
                    break;
                case 't': show_toast(std::string("Theme: ") + apply_next_theme(next)); break;
                case 'o':
                case ',':
                    menu.open = true;
                    menu.before = config;
                    menu.fields = editable_fields();
                    menu.selected = std::clamp(menu.selected, 0, static_cast<int>(menu.fields.size()) - 1);
                    break;
                case '?':
                case 'h': help_open = true; break;
                default: break;
            }
            if (!changed_keys(before, next).empty()) {
                apply_live(next);
                persist(before, "");
            }
        }
        const std::array<bool, 5> flags{playback.transition_pending, playback.end_pending, playback.time_coherent,
                                        playback.connection_lost, playback.access_denied};
        const std::array<double, 2> transport{playback.duration, playback.rate};
        const bool sidebar = terminal.ansi() && modern_look(config, size) && sidebar_width(config, size) > 0;
        if (sidebar && playback.artwork_url != art_url) {
            art_url = playback.artwork_url; // the old cover stays up until the new one is ready to transition in
            if (!art_url.empty()) art_jobs.emplace_back(art_url, std::async(std::launch::async, load_art, art_url));
        }
        for (auto it = art_jobs.begin(); it != art_jobs.end();) {
            if (it->second.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
                ++it;
                continue;
            }
            auto image = it->second.get();
            if (it->first == art_url) {
                art_from = art;
                art = std::move(image);
                art_changed_at = now;
                art_step = -1;
                render_dirty = true;
            }
            it = art_jobs.erase(it);
        }
        // While the cover changes, show a mix of the old and new one, rebuilt about 30 times a second.
        const double art_seconds = config.art_transition_seconds;
        const double art_progress = std::chrono::duration<double>(now - art_changed_at).count() / art_seconds;
        const bool art_changing = art && art_progress < 1.0;
        const std::string art_mode = effective_art_mode(config);
        const bool picture_mode = art_mode == "sixel" || art_mode == "kitty";
        if (art_changing) {
            const int step = static_cast<int>(art_progress * art_seconds * 30.0);
            if (!picture_mode && step != art_step) {
                art_step = step;
                art_mix = blend_art(art_from.get(), *art, art_progress, config);
            } else if (picture_mode && step != art_step && !art_frame.valid() && last_art_rect.rows > 0) {
                // Making a sixel or kitty picture takes a few milliseconds, so do it on another thread and
                // let the lyrics keep moving.
                art_step = step;
                art_frame = std::async(std::launch::async, [from = art_from, to = art, progress = art_progress,
                                                            config, art_mode, rect = last_art_rect] {
                    const auto mix = blend_art(from.get(), *to, progress, config);
                    const ArtImage& image = mix ? *mix : *to;
                    return art_mode == "kitty" ? kitty_place(image, rect.cols, rect.rows)
                                               : sixel_encode(image, rect.cols * 10, rect.rows * 20);
                });
            }
        } else {
            art_mix.reset();
            art_from.reset();
            if (art_frame.valid() && art_frame.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
                art_frame.get(); // a step that finished after the change was over
        }
        const ArtImage* shown_art = art_changing && art_mix ? art_mix.get() : art.get();
        if (sidebar && config.show_visualizer && (!spectrum || spectrum_source != config.visualizer_source)) {
            spectrum.reset();
            spectrum_source = config.visualizer_source;
            spectrum = std::make_unique<AudioSpectrum>(spectrum_source);
        }
        spectrum_levels = spectrum ? spectrum->levels() : std::vector<float>{};
        const bool bars_moving =
            sidebar && config.show_visualizer &&
            std::any_of(spectrum_levels.begin(), spectrum_levels.end(), [](float v) { return v > 0.01f; });
        const bool ui_animating = bars_moving || art_changing || visual_state.list_animating ||
                                  now < toast_until + std::chrono::milliseconds(100) ||
                                  now < visual_state.manual_until + std::chrono::milliseconds(100);
        const bool animated = terminal.ansi() && (song_window.animated(lyrics.get(), t, config) || ui_animating);
        const bool unchanged = !render_dirty && t == rendered_time && generation == rendered_generation &&
                               lyrics.get() == rendered_lyrics && status == rendered_status &&
                               playback.state == rendered_state && playback.error_message == rendered_error &&
                               flags == rendered_flags && transport == rendered_transport &&
                               song_window.phase == SongWindowTransition::Phase::Visible && !animated;
        if (unchanged) {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            continue;
        }
        render_dirty = false;
        rendered_time = t;
        rendered_generation = generation;
        rendered_lyrics = lyrics.get();
        rendered_status = status;
        rendered_state = playback.state;
        rendered_error = playback.error_message;
        rendered_flags = flags;
        rendered_transport = transport;
        if (terminal.ansi()) {
            const Rect area = content_rect(config, size);
            Screen frame = song_window.render(generation, lyrics.get(), t, playback, status, config,
                                              {area.cols, area.rows}, visual_state, now, position);
            const std::string lost = !playback.error_message.empty() ? playback.error_message
                                     : config.cider_branding ? "Reconnecting to Cider…"
                                                             : "Reconnecting…";
            const std::string active_toast = now < toast_until          ? toast
                                             : playback.connection_lost ? lost
                                                                        : std::string();
            Rect art_rect{0, 0, 0, 0};
            if (modern_look(config, size)) {
                const Screen content = std::move(frame);
                frame = Screen(size.cols, size.rows);
                draw_modern_chrome(frame, content, area, playback, position, active_toast, shown_art, art_mode,
                                   art_rect, spectrum_levels, config);
            } else {
                if (playback.state == "paused") draw_pause_indicator(frame, config);
                if (playback.connection_lost) draw_centered_row(frame, size.rows, lost, 0.9, ColorRole::Status, config);
                if (now < toast_until) draw_centered_row(frame, 1, toast, 0.9, ColorRole::Status, config);
            }
            const Rect overlay_bounds = modern_look(config, size)
                                            ? Rect{1, area.left - 1, size.rows, size.cols - area.left + 2}
                                            : Rect{1, 1, size.rows, size.cols};
            if (menu.open)
                draw_settings(frame, overlay_bounds, menu, config);
            else if (help_open)
                draw_help(frame, overlay_bounds, config);
            const bool show_image = art_rect.rows > 0;
            std::ostringstream place, key;
            if (show_image) {
                place << art_mode << ':' << art_rect.top << ',' << art_rect.left << ',' << art_rect.rows << ','
                      << art_rect.cols;
                key << place.str() << ':' << shown_art;
            }
            // A sixel picture only goes away when the cells under it get redrawn, so redraw the whole screen once
            // when it hides or moves. A new picture in the same spot simply covers the old one.
            if (!image_place.empty() && place.str() != image_place && !kitty_placed) presenter.invalidate();
            image_place = place.str();
            last_art_rect = art_rect;
            // During a sixel or kitty cover change the frames come from the art_frame thread instead.
            const bool cover_changing = picture_mode && art_changing;
            const bool redraw_image =
                !cover_changing && show_image &&
                (key.str() != image_key ||
                 presenter.changed_in(frame, art_rect.top, art_rect.left, art_rect.rows, art_rect.cols));
            // kitty pictures stay on top of the text, so remove the old one before it moves or something covers it.
            if (!cover_changing && kitty_placed && (key.str() != image_key || redraw_image)) {
                std::cout << kitty_delete();
                kitty_placed = false;
            }
            presenter.present(std::move(frame));
            if (redraw_image) {
                if (key.str() != image_payload_key) {
                    // Windows Terminal always counts one cell as 10x20 sixel pixels, no matter what font size you use.
                    image_payload = art_mode == "kitty"
                                        ? kitty_place(*shown_art, art_rect.cols, art_rect.rows)
                                        : sixel_encode(*shown_art, art_rect.cols * 10, art_rect.rows * 20);
                    image_payload_key = key.str();
                }
                std::cout << "\x1b[" << art_rect.top << ';' << art_rect.left << 'H' << image_payload << std::flush;
                kitty_placed = art_mode == "kitty";
            }
            if (cover_changing) {
                if (show_image && art_frame.valid() &&
                    art_frame.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    const std::string step = art_frame.get();
                    if (kitty_placed) std::cout << kitty_delete();
                    std::cout << "\x1b[" << art_rect.top << ';' << art_rect.left << 'H' << step << std::flush;
                    kitty_placed = art_mode == "kitty";
                }
                image_key = "changing"; // so the full quality cover gets drawn as soon as the change is over
            } else {
                image_key = key.str();
            }
        } else {
            static std::string last_plain_track, last_plain_status, last_plain_error;
            static bool was_paused = false;
            if (playback.connection_lost && playback.error_message != last_plain_error)
                std::cout << terminal_text(playback.error_message) << '\n';
            last_plain_error = playback.connection_lost ? playback.error_message : "";
            if (!lyrics && status != last_plain_status) {
                plain_last_index = -1000;
                last_plain_status = status;
            }
            const std::string track = playback_track_key(playback);
            if (track != last_plain_track) {
                plain_last_index = -1000;
                last_plain_track = track;
            }
            if (playback.state == "paused" && !was_paused) std::cout << "⏸" "\xEF\xB8\x8E" " Paused\n" << std::flush;
            if (playback.state == "playing" && was_paused) std::cout << "▶" "\xEF\xB8\x8E" " Playing\n" << std::flush;
            was_paused = playback.state == "paused";
            if (!playback.transition_pending && playback.time_coherent)
                render_plain_change(lyrics.get(), t, plain_last_index, status);
            else if (!lyrics)
                render_plain_change(nullptr, t, plain_last_index, status);
        }
        const int active_fps = (animated || playback.state != "paused") ? config.fps : std::min(config.fps, 15);
        const auto frame_duration = std::chrono::microseconds(1000000 / std::max(1, active_fps));
        next_frame = std::max(next_frame + frame_duration, Clock::now());
        std::this_thread::sleep_until(next_frame);
    }
    if (kitty_placed) std::cout << kitty_delete() << std::flush;
    shared.cv.notify_all();

    return 0;
}

} // namespace cider
