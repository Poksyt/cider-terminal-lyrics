#pragma once
// The animation when the song changes. It hides the old song, shows "Loading lyrics…" and then shows the new one in time.
#include "render.hpp"

namespace cider {

struct SongWindowTransition {
    enum class Phase { Visible, Covering, Loading, Revealing, Restoring };
    struct Snapshot {
        std::shared_ptr<const Lyrics> lyrics;
        double time = 0.0;
        double blend = 1.0;
        std::string status;
        std::string loading_status;
        VisualState visual;
        Config effect;
        bool animated(const Config& config) const {
            return config.waiting_animation &&
                   (visual.waiting || visual.bursting || (blend < 1.0 && loading_status.empty()));
        }
        Screen render(const Config& config, TermSize size, Clock::time_point now) const {
            VisualState saved_visual = visual;
            Screen content = compose_frame(lyrics.get(), time, status, config, size, saved_visual, now);
            Screen loading = loading_status.empty()
                                 ? compose_loading_frame(config, size, now)
                                 : compose_frame(nullptr, 0.0, loading_status, config, size, saved_visual, now);
            return blend < 1.0 ? combine_transition_frames(loading, content, blend, effect) : content;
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
    Screen previous{1, 1};
    Screen old_frame{1, 1};
    Snapshot displayed;
    Snapshot outgoing;
    const Lyrics* displayed_source = nullptr;
    std::uint64_t displayed_generation = 0;
    bool animated(const Lyrics* lyrics, double t, const Config& config) const {
        return phase != Phase::Visible || handoff_correction != 0.0 ||
               (config.waiting_animation && lyrics &&
                (displayed.visual.bursting || waiting_gap_at(*lyrics, t, config.waiting_min_gap).has_value()));
    }
    Screen render(std::uint64_t next_generation, const Lyrics* lyrics, double t, const Playback& playback,
                  const std::string& status, const Config& config, TermSize size, VisualState& visual,
                  Clock::time_point now, double transport_position = -1.0) {
        const double position = transport_position >= 0.0 ? transport_position : t;
        const double rate = playback.state == "playing" && !playback.connection_lost ? playback.rate : 0.0;
        const int offset = transport_position >= 0.0 ? config.sync_offset_ms : 0;
        auto bounded_time = [&](double value) {
            return playback.duration > 0.0 ? std::clamp(value, 0.0, playback.duration) : std::max(0.0, value);
        };
        auto live_time = [&] {
            if (handoff_correction == 0.0) return t;
            const double elapsed = std::max(0.0, std::chrono::duration<double>(now - handoff_sampled).count());
            if (rate <= 0.0 || rate != handoff_rate || offset != handoff_offset_ms ||
                std::abs(position - (handoff_position + elapsed * handoff_rate)) * 1000.0 >=
                    config.sync_seek_threshold_ms) {
                handoff_correction = 0.0;
                return t;
            }
            handoff_position = position;
            handoff_sampled = now;
            const double correction =
                handoff_correction *
                std::exp(-std::max(0.0, std::chrono::duration<double>(now - handoff_started).count()) / handoff_decay);
            if (std::abs(correction) < std::min(0.0001, rate * 0.0001)) handoff_correction = 0.0;
            return bounded_time(t + correction);
        };
        auto begin_handoff = [&](double preview) {
            handoff_correction = rate > 0.0 ? preview - t : 0.0;
            if (std::abs(handoff_correction) * 1000.0 >= config.sync_seek_threshold_ms) handoff_correction = 0.0;
            handoff_position = position;
            handoff_rate = rate;
            handoff_offset_ms = offset;
            handoff_started = now;
            handoff_sampled = now;
            handoff_decay = sync_decay_seconds(handoff_correction, rate, config);
            return live_time();
        };
        double frame_time = t;
        const bool changed = initialized && generation != next_generation;
        if (!initialized) {
            initialized = true;
            generation = next_generation;
            effect = config;
            phase = lyrics && playback.time_coherent ? Phase::Visible : Phase::Loading;
            started = now;
        }
        auto cover = [&] {
            if (phase == Phase::Restoring) {
                const double half = std::max(0.001, effect.song_transition_seconds * 0.5);
                const double progress =
                    std::max(0.0, restore_progress - std::chrono::duration<double>(now - started).count() / half);
                started =
                    now - std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(progress * half));
                phase = Phase::Covering;
            }
            if (phase == Phase::Visible || phase == Phase::Revealing) {
                outgoing = displayed;
                old_frame = previous;
                effect = config;
                started = now;
                phase = Phase::Covering;
            }
            handoff_correction = 0.0;
            visual.active_lane_for_line.clear();
            visual.lyrics_key.clear();
            visual.waiting = false;
            visual.burst_line = -1;
            visual.bursting = false;
        };
        auto begin_reveal = [&] {
            phase = Phase::Revealing;
            started = now;
            const double half = selected_song_style(effect) == "none" ? 0.0 : effect.song_transition_seconds * 0.5;
            reveal_position = position;
            reveal_rate = rate;
            reveal_offset_ms = offset;
            reveal_time = position + half * reveal_rate + static_cast<double>(reveal_offset_ms) / 1000.0;
            reveal_time =
                playback.duration > 0.0 ? std::clamp(reveal_time, 0.0, playback.duration) : std::max(0.0, reveal_time);
        };
        if (changed) {
            cover();
            generation = next_generation;
            awaiting_track_change = false;
            awaiting_pending_track = false;
            end_consumed = false;
            loading_status.clear();
            last_status.clear();
            status_since = now;
        }
        if (playback.transition_pending && (phase == Phase::Visible || phase == Phase::Revealing)) {
            cover();
            awaiting_pending_track = true;
        }
        const double lead = config.song_transition_seconds * 0.5 * playback.rate;
        const bool away_from_end = playback.duration <= 0.0 || position < playback.duration - std::max(2.0, lead * 2.0);
        if (phase == Phase::Visible && away_from_end && !playback.transition_pending) end_consumed = false;
        if (phase == Phase::Visible && lyrics && !changed && !end_consumed && !playback.transition_pending &&
            playback.end_pending && playback.state == "playing" && selected_song_style(config) != "none" &&
            position >= playback.duration - lead &&
            std::chrono::duration<double>(now - playback.observed_at).count() < 1.0) {
            cover();
            awaiting_track_change = true;
            end_consumed = true;
        }
        if (!changed && !playback.transition_pending &&
            (awaiting_pending_track || (awaiting_track_change && (away_from_end || playback.state == "paused")))) {
            awaiting_track_change = false;
            awaiting_pending_track = false;
            if (phase == Phase::Covering) {
                restore_progress = std::clamp(std::chrono::duration<double>(now - started).count() /
                                                  std::max(0.001, effect.song_transition_seconds * 0.5),
                                              0.0, 1.0);
                phase = Phase::Restoring;
                started = now;
            } else if (phase == Phase::Loading && lyrics && playback.time_coherent)
                begin_reveal();
        }
        auto remember = [&](double blend) {
            if (lyrics && (displayed_source != lyrics || displayed_generation != generation || !displayed.lyrics))
                displayed.lyrics = std::make_shared<Lyrics>(*lyrics);
            if (!lyrics) displayed.lyrics.reset();
            displayed_source = lyrics;
            displayed_generation = generation;
            displayed.time = frame_time;
            displayed.status = status;
            displayed.visual = visual;
            displayed.blend = blend;
            displayed.effect = effect;
            displayed.loading_status = loading_status;
        };
        if (phase == Phase::Visible && lyrics) {
            frame_time = live_time();
            previous = compose_frame(lyrics, frame_time, status, config, size, visual, now);
            remember(1.0);
            return previous;
        }
        if (!lyrics && (phase == Phase::Visible || phase == Phase::Revealing)) cover();
        if (status != last_status) {
            last_status = status;
            status_since = now;
        }
        const bool problem = !status.empty() && status != "Loading lyrics…" && status != "Waiting for a song…";
        if (lyrics || status.empty() || status == "Loading lyrics…") loading_status.clear();
        if (!lyrics && !playback.transition_pending && !awaiting_track_change &&
            ((problem && std::chrono::duration<double>(now - status_since).count() >= 0.35) ||
             status == "Waiting for a song…"))
            loading_status = status;
        if (awaiting_track_change && playback.state == "stopped" &&
            std::chrono::duration<double>(now - started).count() > 1.0)
            loading_status = "Playback stopped";
        Screen loading = loading_status.empty()
                             ? compose_loading_frame(config, size, now)
                             : compose_frame(nullptr, 0.0, loading_status, config, size, visual, now);
        const double half = selected_song_style(effect) == "none" ? 0.0 : effect.song_transition_seconds * 0.5;
        if (phase == Phase::Covering || phase == Phase::Restoring) {
            const bool restoring = phase == Phase::Restoring;
            const double elapsed = std::chrono::duration<double>(now - started).count();
            const double progress = restoring    ? std::max(0.0, restore_progress - elapsed / std::max(0.001, half))
                                    : half > 0.0 ? std::clamp(elapsed / half, 0.0, 1.0)
                                                 : 1.0;
            if (old_frame.cols() != size.cols || old_frame.rows() != size.rows || outgoing.animated(config))
                old_frame = outgoing.render(config, size, now);
            if ((!restoring && progress < 1.0) || (restoring && progress > 0.0)) {
                previous = combine_transition_frames(old_frame, loading, progress, effect);
                return previous;
            }
            if (restoring && lyrics) {
                phase = Phase::Visible;
                visual = outgoing.visual;
                frame_time = begin_handoff(outgoing.time);
                previous = compose_frame(lyrics, frame_time, status, config, size, visual, now);
                remember(1.0);
                return previous;
            }
            phase = Phase::Loading;
        }
        if (phase == Phase::Loading) {
            if (awaiting_track_change || playback.transition_pending || !lyrics || !playback.time_coherent) {
                previous = std::move(loading);
                return previous;
            }
            begin_reveal();
        }
        const double progress =
            half > 0.0 ? std::clamp(std::chrono::duration<double>(now - started).count() / half, 0.0, 1.0) : 1.0;
        if (phase == Phase::Revealing) {
            const double elapsed = std::max(0.0, std::chrono::duration<double>(now - started).count());
            const bool retarget = rate != reveal_rate || offset != reveal_offset_ms ||
                                  std::abs(position - (reveal_position + elapsed * reveal_rate)) * 1000.0 >=
                                      config.sync_seek_threshold_ms;
            if (retarget) {
                reveal_position = position - elapsed * rate;
                reveal_rate = rate;
                reveal_offset_ms = offset;
                reveal_time = position + std::max(0.0, half - elapsed) * rate + static_cast<double>(offset) / 1000.0;
                reveal_time = bounded_time(reveal_time);
            }
            frame_time =
                progress < 1.0
                    ? reveal_time
                    : begin_handoff(retarget ? t
                                             : bounded_time(reveal_time + std::max(0.0, elapsed - half) * reveal_rate));
        }
        Screen current = compose_frame(lyrics, frame_time, status, config, size, visual, now);
        if (progress < 1.0)
            current = combine_transition_frames(loading, current, progress, effect);
        else {
            phase = Phase::Visible;
            loading_status.clear();
        }
        remember(progress);
        previous = std::move(current);
        return previous;
    }
};

} // namespace cider
