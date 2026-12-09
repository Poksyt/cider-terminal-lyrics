// Sound capture and FFT for the visualizer, plus downloading and drawing the album cover.
#include "media.hpp"
#include "render.hpp"
#include <complex>
#ifdef _WIN32
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <tlhelp32.h>
#include <wincodec.h>
#include <winhttp.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#else
#include <sys/wait.h>
#include <csignal>
#endif

namespace cider {

void fft(std::vector<std::complex<float>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const float angle = -6.2831853f / static_cast<float>(len);
        const std::complex<float> step(std::cos(angle), std::sin(angle));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f);
            for (size_t j = 0; j < len / 2; ++j) {
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= step;
            }
        }
    }
}
// Turns sound samples into a loudness (in dB) for each bar, from 40 Hz up to 16 kHz.
// The number of samples has to be a power of two.
std::vector<float> spectrum_db(const std::vector<float>& samples, double rate, int bands) {
    const size_t n = samples.size();
    std::vector<std::complex<float>> x(n);
    for (size_t i = 0; i < n; ++i)
        x[i] = samples[i] * static_cast<float>(0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i) /
                                                                    static_cast<double>(n - 1)));
    fft(x);
    std::vector<float> out(static_cast<size_t>(bands));
    for (int b = 0; b < bands; ++b) {
        const double lo = 40.0 * std::pow(400.0, static_cast<double>(b) / bands),
                     hi = 40.0 * std::pow(400.0, static_cast<double>(b + 1) / bands);
        const size_t first = std::min(n / 2 - 1, static_cast<size_t>(lo * static_cast<double>(n) / rate));
        const size_t last =
            std::clamp(static_cast<size_t>(std::ceil(hi * static_cast<double>(n) / rate)), first + 1, n / 2);
        double power = 0.0;
        for (size_t k = first; k < last; ++k)
            power += std::norm(x[k]);
        out[static_cast<size_t>(b)] =
            static_cast<float>(10.0 * std::log10(power / static_cast<double>(last - first) + 1e-12));
    }
    return out;
}
#ifdef _WIN32
// Windows calls this when the audio capture for one app is ready.
struct ActivationWaiter
    : Microsoft::WRL::RuntimeClass<Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
                                   Microsoft::WRL::FtmBase, IActivateAudioInterfaceCompletionHandler> {
    HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HRESULT result = E_FAIL;
    Microsoft::WRL::ComPtr<IAudioClient> client;
    ~ActivationWaiter() override {
        if (done) CloseHandle(done);
    }
    STDMETHOD(ActivateCompleted)(IActivateAudioInterfaceAsyncOperation* operation) override {
        HRESULT activated = E_FAIL;
        Microsoft::WRL::ComPtr<IUnknown> unknown;
        result = operation->GetActivateResult(&activated, &unknown);
        if (SUCCEEDED(result)) result = activated;
        if (SUCCEEDED(result)) result = unknown.As(&client);
        SetEvent(done);
        return S_OK;
    }
};
DWORD find_process(const wchar_t* name, DWORD parent = 0) {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    DWORD pid = 0;
    for (BOOL more = Process32FirstW(snapshot, &entry); more && !pid; more = Process32NextW(snapshot, &entry))
        if (_wcsicmp(entry.szExeFile, name) == 0 && (!parent || entry.th32ParentProcessID == parent))
            pid = entry.th32ProcessID;
    CloseHandle(snapshot);
    return pid;
}
#endif
void AudioSpectrum::tick() {
    const auto now = Clock::now();
    const double dt = std::chrono::duration<double>(now - last_frame_).count();
    if (dt < 1.0 / 45.0) return;
    last_frame_ = now;
    // Windows sends nothing at all when nothing is playing, so old samples count as silence.
    if (now - last_audio_ > std::chrono::milliseconds(120)) std::fill(ring_.begin(), ring_.end(), 0.0f);
    std::vector<float> window(kWindow);
    for (size_t i = 0; i < kWindow; ++i)
        window[i] = ring_[(write_ + i) % kWindow];
    auto db = spectrum_db(window, rate_, kBands);
    for (int b = 0; b < kBands; ++b)
        db[static_cast<size_t>(b)] +=
            14.0f * static_cast<float>(b) / kBands; // high sounds are quieter so give them a small boost
    peak_db_ = std::max<double>({0.0, *std::max_element(db.begin(), db.end()), peak_db_ - dt * 4.0});
    for (int b = 0; b < kBands; ++b) {
        const float target =
            static_cast<float>(std::clamp((db[static_cast<size_t>(b)] - (peak_db_ - 32.0)) / 32.0, 0.0, 1.0));
        float& s = smooth_[static_cast<size_t>(b)];
        s = target > s ? s + (target - s) * 0.6f : std::max(target, s - static_cast<float>(dt) * 2.2f);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    levels_ = smooth_;
}

void AudioSpectrum::run() {
#ifdef _WIN32
    using Microsoft::WRL::ComPtr;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
    const HANDLE ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    while (running() && ready) {
        ComPtr<IAudioClient> client;
        ComPtr<IAudioCaptureClient> capture;
        WAVEFORMATEX pcm{WAVE_FORMAT_PCM, 2, 48000, 48000 * 4, 4, 16, 0};
        WAVEFORMATEX* format = nullptr;
        bool ok = false;
        if (source_ == "cider") {
            const DWORD cider = find_process(L"Cider.exe");
            if (!cider) {
                wait(2000);
                continue;
            }
            // Cider plays its sound from its WebView2 child process, and Windows doesn't count that as part of Cider.exe.
            const DWORD webview = find_process(L"msedgewebview2.exe", cider);
            const DWORD pid = webview ? webview : cider;
            AUDIOCLIENT_ACTIVATION_PARAMS params{};
            params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
            params.ProcessLoopbackParams.TargetProcessId = pid;
            params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
            PROPVARIANT activation{};
            activation.vt = VT_BLOB;
            activation.blob.cbSize = sizeof(params);
            activation.blob.pBlobData = reinterpret_cast<BYTE*>(&params);
            auto waiter = Microsoft::WRL::Make<ActivationWaiter>();
            ComPtr<IActivateAudioInterfaceAsyncOperation> operation;
            ok = waiter &&
                 SUCCEEDED(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, __uuidof(IAudioClient),
                                                       &activation, waiter.Get(), &operation)) &&
                 WaitForSingleObject(waiter->done, 3000) == WAIT_OBJECT_0 && SUCCEEDED(waiter->result);
            if (ok) {
                client = waiter->client;
                format = &pcm;
            } else
                source_ = "system"; // older Windows without per-process loopback
        } else {
            ComPtr<IMMDeviceEnumerator> enumerator;
            ComPtr<IMMDevice> device;
            ok = SUCCEEDED(
                     CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&enumerator))) &&
                 SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) &&
                 SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                            reinterpret_cast<void**>(client.GetAddressOf()))) &&
                 SUCCEEDED(client->GetMixFormat(&format));
        }
        const bool is_float =
            ok && (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
                   (format->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
                    reinterpret_cast<WAVEFORMATEXTENSIBLE*>(format)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT));
        ok = ok && ((is_float && format->wBitsPerSample == 32) || (!is_float && format->wBitsPerSample == 16)) &&
             SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                                          AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 2000000, 0,
                                          format, nullptr)) &&
             SUCCEEDED(client->SetEventHandle(ready)) && SUCCEEDED(client->GetService(IID_PPV_ARGS(&capture))) &&
             SUCCEEDED(client->Start());
        const UINT32 channels = ok ? format->nChannels : 1;
        rate_ = ok ? format->nSamplesPerSec : 48000.0;
        while (ok && running()) {
            WaitForSingleObject(ready, 20);
            UINT32 packet = 0;
            while ((ok = SUCCEEDED(capture->GetNextPacketSize(&packet))) && packet > 0) {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (!(ok = SUCCEEDED(capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr)))) break;
                for (UINT32 f = 0; f < frames; ++f) {
                    float sum = 0.0f;
                    if (!(flags & AUDCLNT_BUFFERFLAGS_SILENT))
                        for (UINT32 c = 0; c < channels; ++c)
                            sum += is_float ? reinterpret_cast<const float*>(data)[f * channels + c]
                                            : reinterpret_cast<const std::int16_t*>(data)[f * channels + c] / 32768.0f;
                    push(sum / static_cast<float>(channels));
                }
                capture->ReleaseBuffer(frames);
            }
            tick();
        }
        if (client) client->Stop();
        if (format && format != &pcm) CoTaskMemFree(format);
        publish_none();
        wait(2000); // Cider closed or the speakers changed, so try again
    }
    if (ready) CloseHandle(ready);
    CoUninitialize();
#else
    while (running()) {
        int fds[2];
        if (pipe(fds) != 0) return;
        const pid_t child = fork();
        if (child == 0) {
            const int null_fd = open("/dev/null", O_WRONLY);
            dup2(fds[1], STDOUT_FILENO);
            if (null_fd >= 0) dup2(null_fd, STDERR_FILENO);
            close(fds[0]);
            close(fds[1]);
            execlp("parec", "parec", "--raw", "--format=float32le", "--rate=48000", "--channels=1", "--latency-msec=20",
                   "-d", "@DEFAULT_MONITOR@", static_cast<char*>(nullptr));
            _exit(127);
        }
        close(fds[1]);
        if (child < 0) {
            close(fds[0]);
            return;
        }
        rate_ = 48000.0;
        bool heard = false;
        char raw[8192];
        size_t pending = 0;
        for (bool alive = true; alive && running();) {
            pollfd readable{fds[0], POLLIN, 0};
            if (poll(&readable, 1, 20) > 0) {
                const ssize_t count = read(fds[0], raw + pending, sizeof(raw) - pending);
                if (count <= 0)
                    alive = false;
                else {
                    heard = true;
                    pending += static_cast<size_t>(count);
                    size_t used = 0;
                    for (; used + 4 <= pending; used += 4) {
                        float sample;
                        std::memcpy(&sample, raw + used, 4);
                        push(sample);
                    }
                    std::memmove(raw, raw + used, pending - used);
                    pending -= used;
                }
            }
            tick();
        }
        kill(child, SIGTERM);
        waitpid(child, nullptr, 0);
        close(fds[0]);
        publish_none();
        if (!heard) return; // parec is missing (or there is no PulseAudio or PipeWire), so keep the fake bars
        wait(2000);
    }
#endif
}
std::shared_ptr<const ArtImage> load_art(const std::string& url) {
    if (url.rfind("https://", 0) != 0 || url.size() > 2000 || std::any_of(url.begin(), url.end(), [](char c) {
            return static_cast<unsigned char>(c) < 33 || static_cast<unsigned char>(c) > 126 || c == '\'' || c == '"' ||
                   c == '\\';
        }))
        return nullptr;
    constexpr size_t kMaxBytes = 8u * 1024 * 1024; // covers are way smaller than this
    std::string bytes;
#ifdef _WIN32
    using Microsoft::WRL::ComPtr;
    const std::wstring wide(url.begin(), url.end());
    wchar_t host[256] = {}, path[2048] = {}, extra[1024] = {};
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 2048;
    parts.lpszExtraInfo = extra;
    parts.dwExtraInfoLength = 1024;
    if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return nullptr;
    struct Handle {
        HINTERNET h;
        ~Handle() {
            if (h) WinHttpCloseHandle(h);
        }
    };
    Handle session{WinHttpOpen(L"CiderTerminalLyrics", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                               WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.h) return nullptr;
    WinHttpSetTimeouts(session.h, 5000, 5000, 8000, 8000);
    Handle connection{WinHttpConnect(session.h, host, parts.nPort, 0)};
    Handle request{connection.h
                       ? WinHttpOpenRequest(connection.h, L"GET", (std::wstring(path) + extra).c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                       : nullptr};
    if (!request.h ||
        !WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.h, nullptr))
        return nullptr;
    DWORD status = 0, status_size = sizeof(status);
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX) ||
        status != 200)
        return nullptr;
    for (DWORD available = 0; WinHttpQueryDataAvailable(request.h, &available) && available > 0;) {
        if (bytes.size() + available > kMaxBytes) return nullptr;
        const size_t old = bytes.size();
        bytes.resize(old + available);
        DWORD read = 0;
        if (!WinHttpReadData(request.h, bytes.data() + old, available, &read)) return nullptr;
        bytes.resize(old + read);
    }
#else
    // Linux and macOS basically always have curl. We already checked that the URL has no quotes in it.
    FILE* pipe = popen(("curl -sfL --max-time 8 --max-filesize 8388608 -- '" + url + "' 2>/dev/null").c_str(), "r");
    if (!pipe) return nullptr;
    char buffer[65536];
    for (size_t count; (count = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0 && bytes.size() <= kMaxBytes;)
        bytes.append(buffer, count);
    if (pclose(pipe) != 0 || bytes.size() > kMaxBytes) return nullptr;
#endif
    if (bytes.empty()) return nullptr;
    auto image = std::make_shared<ArtImage>();
    if (bytes.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0) image->png = bytes;
#ifdef _WIN32
    if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
        struct ComScope {
            ~ComScope() { CoUninitialize(); }
        } com_scope;
        constexpr UINT kSize = 320;
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapScaler> scaler;
        ComPtr<IWICFormatConverter> converter;
        std::vector<BYTE> bgra(kSize * kSize * 4);
        const bool decoded =
            SUCCEEDED(
                CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
            SUCCEEDED(factory->CreateStream(&stream)) &&
            SUCCEEDED(stream->InitializeFromMemory(reinterpret_cast<BYTE*>(bytes.data()),
                                                   static_cast<DWORD>(bytes.size()))) &&
            SUCCEEDED(
                factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) &&
            SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
            SUCCEEDED(scaler->Initialize(frame.Get(), kSize, kSize, WICBitmapInterpolationModeFant)) &&
            SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
            SUCCEEDED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                                            nullptr, 0.0, WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(converter->CopyPixels(nullptr, kSize * 4, static_cast<UINT>(bgra.size()), bgra.data()));
        if (decoded) {
            image->width = image->height = static_cast<int>(kSize);
            for (size_t i = 0; i < bgra.size(); i += 4)
                image->pixels.push_back({bgra[i + 2], bgra[i + 1], bgra[i]});
        }
    }
#endif
    return image->png.empty() && image->pixels.empty() ? nullptr : image;
}
Rgb art_sample(const ArtImage& art, int x0, int x1, int y0, int y1) {
    long r = 0, g = 0, b = 0, n = 0;
    for (int y = y0; y < std::max(y1, y0 + 1); ++y)
        for (int x = x0; x < std::max(x1, x0 + 1); ++x) {
            const Rgb& p = art.pixels[static_cast<size_t>(y * art.width + x)];
            r += p[0];
            g += p[1];
            b += p[2];
            ++n;
        }
    return Rgb{static_cast<int>(r / n), static_cast<int>(g / n), static_cast<int>(b / n)};
}
// Used when the terminal can't show pictures. Each cell shows two pixels with the ▀ character (top and bottom).
void draw_art(Screen& screen, int top, int left, int cols, int rows, const ArtImage& art) {
    for (int y = 0; y < rows; ++y)
        for (int x = 0; x < cols; ++x) {
            const int x0 = x * art.width / cols, x1 = (x + 1) * art.width / cols;
            const int ya = (2 * y) * art.height / (rows * 2), yb = (2 * y + 1) * art.height / (rows * 2),
                      yc = (2 * y + 2) * art.height / (rows * 2);
            screen.put(top + y, left + x, "▀",
                       with_bg(rgb_style(art_sample(art, x0, x1, ya, yb)), art_sample(art, x0, x1, yb, yc)));
        }
}
// Makes a sixel picture of the cover using its 255 most common colours.
std::string sixel_encode(const ArtImage& art, int width, int height) {
    std::vector<Rgb> px(static_cast<size_t>(width) * static_cast<size_t>(height));
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            px[static_cast<size_t>(y * width + x)] = art_sample(art, x * art.width / width, (x + 1) * art.width / width,
                                                                y * art.height / height, (y + 1) * art.height / height);
    auto bin = [](const Rgb& c) {
        return static_cast<size_t>((c[0] >> 4) << 8 | (c[1] >> 4) << 4 | (c[2] >> 4));
    };
    std::vector<long> count(4096), sum_r(4096), sum_g(4096), sum_b(4096);
    for (const auto& p : px) {
        const size_t b = bin(p);
        ++count[b];
        sum_r[b] += p[0];
        sum_g[b] += p[1];
        sum_b[b] += p[2];
    }
    auto mean = [&](size_t b) {
        return Rgb{static_cast<int>(sum_r[b] / count[b]), static_cast<int>(sum_g[b] / count[b]),
                   static_cast<int>(sum_b[b] / count[b])};
    };
    std::vector<size_t> order(4096);
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::partial_sort(order.begin(), order.begin() + 255, order.end(),
                      [&](size_t a, size_t b) { return count[a] > count[b]; });
    std::vector<Rgb> palette;
    for (size_t i = 0; i < 255 && count[order[i]] > 0; ++i)
        palette.push_back(mean(order[i]));
    std::vector<int> nearest(4096, -1);
    std::vector<int> index(px.size());
    for (size_t i = 0; i < px.size(); ++i) {
        const size_t b = bin(px[i]);
        if (nearest[b] < 0) {
            const Rgb c = mean(b);
            long best = -1;
            for (size_t k = 0; k < palette.size(); ++k) {
                const long d = (c[0] - palette[k][0]) * (c[0] - palette[k][0]) +
                               (c[1] - palette[k][1]) * (c[1] - palette[k][1]) +
                               (c[2] - palette[k][2]) * (c[2] - palette[k][2]);
                if (best < 0 || d < best) {
                    best = d;
                    nearest[b] = static_cast<int>(k);
                }
            }
        }
        index[i] = nearest[b];
    }
    std::string out = "\x1bP0;1;0q\"1;1;" + std::to_string(width) + ';' + std::to_string(height);
    for (size_t k = 0; k < palette.size(); ++k)
        out += '#' + std::to_string(k) + ";2;" + std::to_string(palette[k][0] * 100 / 255) + ';' +
               std::to_string(palette[k][1] * 100 / 255) + ';' + std::to_string(palette[k][2] * 100 / 255);
    std::vector<char> used(palette.size());
    for (int y0 = 0; y0 < height; y0 += 6) {
        std::fill(used.begin(), used.end(), '\0');
        for (int y = y0; y < std::min(height, y0 + 6); ++y)
            for (int x = 0; x < width; ++x)
                used[static_cast<size_t>(index[static_cast<size_t>(y * width + x)])] = 1;
        bool first = true;
        for (size_t k = 0; k < palette.size(); ++k) {
            if (!used[k]) continue;
            if (!first) out += '$';
            first = false;
            out += '#' + std::to_string(k);
            char last = 0;
            int run = 0;
            auto flush = [&] {
                if (run > 3)
                    out += '!' + std::to_string(run) + last;
                else
                    out.append(static_cast<size_t>(run), last);
            };
            for (int x = 0; x < width; ++x) {
                int bits = 0;
                for (int k6 = 0; k6 < 6 && y0 + k6 < height; ++k6)
                    if (index[static_cast<size_t>((y0 + k6) * width + x)] == static_cast<int>(k)) bits |= 1 << k6;
                const char ch = static_cast<char>(63 + bits);
                if (ch == last)
                    ++run;
                else {
                    if (run) flush();
                    last = ch;
                    run = 1;
                }
            }
            flush();
        }
        out += '-';
    }
    return out + "\x1b\\";
}
std::string base64(const std::string& in) {
    static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    for (size_t i = 0; i < in.size(); i += 3) {
        const unsigned v = static_cast<unsigned char>(in[i]) << 16 |
                           (i + 1 < in.size() ? static_cast<unsigned char>(in[i + 1]) << 8 : 0u) |
                           (i + 2 < in.size() ? static_cast<unsigned char>(in[i + 2]) : 0u);
        out += table[v >> 18 & 63];
        out += table[v >> 12 & 63];
        out += i + 1 < in.size() ? table[v >> 6 & 63] : '=';
        out += i + 2 < in.size() ? table[v & 63] : '=';
    }
    return out;
}
constexpr const char* kKittyImageId = "7331";
// The kitty picture protocol (kitty, WezTerm, Ghostty). The terminal reads the PNG itself and fits it into the cells.
std::string kitty_place(const ArtImage& art, int cols, int rows) {
    // Sends the PNG when we have it, otherwise the raw pixels (a cover in the middle of a transition has no PNG).
    std::string raw, format = "f=100";
    if (art.png.empty()) {
        for (const Rgb& p : art.pixels)
            raw += {static_cast<char>(p[0]), static_cast<char>(p[1]), static_cast<char>(p[2])};
        format = "f=24,s=" + std::to_string(art.width) + ",v=" + std::to_string(art.height);
    }
    const std::string data = base64(art.png.empty() ? raw : art.png);
    std::string out;
    for (size_t i = 0; i < data.size(); i += 4096) {
        const char* more = i + 4096 < data.size() ? "1" : "0";
        out += i == 0 ? "\x1b_Ga=T," + format + ",q=2,C=1,i=" + kKittyImageId + ",c=" + std::to_string(cols) +
                            ",r=" + std::to_string(rows) + ",m=" + more
                      : std::string("\x1b_Gm=") + more;
        out += ';' + data.substr(i, 4096) + "\x1b\\";
    }
    return out;
}
std::string kitty_delete() {
    return std::string("\x1b_Ga=d,d=I,q=2,i=") + kKittyImageId + "\x1b\\";
}
std::string env_value(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    size_t length = 0;
    std::string out;
    if (_dupenv_s(&value, &length, name) == 0 && value) {
        out = value;
        std::free(value);
    }
    return out;
#else
    const char* value = std::getenv(name);
    return value ? value : "";
#endif
}
// When album_art is auto, pick the best one the terminal supports: kitty, then sixel, then blocks.
std::string effective_art_mode(const Config& config) {
    if (config.album_art != "auto") return config.album_art;
    if (g_basic_ansi) return "blocks";
    const std::string term = env_value("TERM"), program = env_value("TERM_PROGRAM");
    if (!env_value("KITTY_WINDOW_ID").empty() || term == "xterm-kitty" || term == "xterm-ghostty" ||
        program == "WezTerm" || program == "ghostty")
        return "kitty";
    if (!env_value("WT_SESSION").empty()) return "sixel";
    return "blocks";
}
bool art_usable(const ArtImage* art, const std::string& mode) {
    return art && (mode == "kitty" ? !art->png.empty() || !art->pixels.empty() : mode != "off" && !art->pixels.empty());
}
// One step of the cover changing: mixes the old cover (or the background) into the new one using the song
// transition style. Returns null when there is nothing to animate.
// shortcut: needs decoded pixels, so on Linux/macOS (kitty with PNG only) the cover just swaps, upgrade with a PNG decoder.
std::shared_ptr<const ArtImage> blend_art(const ArtImage* from, const ArtImage& to, double progress,
                                          const Config& config) {
    const std::string style =
        config.art_transition_style == "match" ? selected_song_style(config) : config.art_transition_style;
    if (style == "none" || to.pixels.empty() || (from && from->pixels.empty())) return nullptr;
    // Same size as the new cover, so the last step is exactly the final picture and nothing jumps at the end.
    const int w = to.width, h = to.height;
    const double p = transition_ease(std::clamp(progress, 0.0, 1.0), "ease_out_cubic");
    const Rgb background = base_rgb(config);
    auto out = std::make_shared<ArtImage>();
    out->width = w;
    out->height = h;
    out->pixels.reserve(to.pixels.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double coverage = song_transition_coverage(style, p, (x + 0.5) / w, (y + 0.5) / h, y + 1, x + 1);
            const Rgb old = from ? from->pixels[static_cast<size_t>(y * from->height / h * from->width +
                                                                    x * from->width / w)]
                                 : background;
            out->pixels.push_back(mix_rgb(old, to.pixels[static_cast<size_t>(y * w + x)], coverage));
        }
    return out;
}

} // namespace cider
