#pragma once
// The stuff in the sidebar: the audio visualizer and the album cover.
#include "terminal.hpp"

namespace cider {

std::vector<float> spectrum_db(const std::vector<float>& samples, double rate, int bands);

// Live sound levels of Cider for the visualizer. levels() is empty when there is no sound source (then the bars are fake).
// Windows: listens to Cider only (Windows 10 2004 or newer), or to everything if that isn't possible.
// Linux: listens to PulseAudio or PipeWire through parec.
// shortcut: on Linux it hears every app and not just Cider, upgrade with a PipeWire stream for Cider only.
class AudioSpectrum {
public:
    static constexpr int kBands = 48;
    explicit AudioSpectrum(std::string source) : source_(std::move(source)), thread_([this] { run(); }) {}
    ~AudioSpectrum() {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
    }
    std::vector<float> levels() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return levels_;
    }

private:
    static constexpr size_t kWindow = 2048;
    bool running() const { return !stop_ && g_running; }
    void push(float sample) {
        ring_[write_++ % kWindow] = sample;
        last_audio_ = Clock::now();
    }
    void publish_none() {
        std::lock_guard<std::mutex> lock(mutex_);
        levels_.clear();
    }
    void wait(int ms) {
        for (int i = 0; i < ms / 50 && running(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    // The capture loop calls this a lot, but it only does the math about 45 times a second.
    void tick();
    void run();
    std::string source_;
    std::vector<float> ring_ = std::vector<float>(kWindow, 0.0f);
    std::vector<float> smooth_ = std::vector<float>(kBands, 0.0f);
    size_t write_ = 0;
    double peak_db_ =
        0.0; // anything 32 dB quieter than this is silence (Cider keeps sending almost silent sound while paused)
    double rate_ = 48000.0;
    Clock::time_point last_audio_ = Clock::now(), last_frame_ = Clock::now();
    std::atomic<bool> stop_{false};
    mutable std::mutex mutex_;
    std::vector<float> levels_;
    std::thread thread_; // keep this last so everything above is ready before run() starts
};

// png: the raw file if it's a PNG (kitty uses it and the terminal decodes it itself).
// pixels: the decoded picture, only on Windows (WIC), used for sixel and the block version.
struct ArtImage {
    int width = 0, height = 0;
    std::vector<Rgb> pixels;
    std::string png;
};
// Downloads the cover and decodes it. Returns null if anything fails.
std::shared_ptr<const ArtImage> load_art(const std::string& url);
void draw_art(Screen& screen, int top, int left, int cols, int rows, const ArtImage& art);
std::string sixel_encode(const ArtImage& art, int width, int height);
std::string kitty_place(const ArtImage& art, int cols, int rows);
std::string kitty_delete();
std::string env_value(const char* name);
std::string effective_art_mode(const Config& config);
bool art_usable(const ArtImage* art, const std::string& mode);
std::shared_ptr<const ArtImage> blend_art(const ArtImage* from, const ArtImage& to, double progress,
                                          const Config& config);

} // namespace cider
