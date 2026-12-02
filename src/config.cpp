// The config file. Finding it, reading it, and saving changes back into it without losing your comments.
#include "core.hpp"

namespace cider {

bool parse_bool_text(const std::string& value, bool fallback) {
    std::string v = lower_ascii(trim(value));
    if (v == "true" || v == "yes" || v == "on" || v == "1") return true;
    if (v == "false" || v == "no" || v == "off" || v == "0") return false;
    (void)fallback;
    throw std::invalid_argument("Expected true or false");
}
std::filesystem::path config_file_path() {
#ifdef _WIN32
    auto environment_path = [](const wchar_t* name) {
        const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
        if (needed == 0) return std::filesystem::path{};
        std::vector<wchar_t> buffer(needed);
        const DWORD copied = GetEnvironmentVariableW(name, buffer.data(), needed);
        if (copied == 0 || copied >= needed) return std::filesystem::path{};
        return std::filesystem::path(buffer.data());
    };
    if (const auto appdata = environment_path(L"APPDATA"); !appdata.empty())
        return appdata / "CiderTerminalLyrics" / "config.ini";
    if (const auto profile = environment_path(L"USERPROFILE"); !profile.empty())
        return profile / "AppData" / "Roaming" / "CiderTerminalLyrics" / "config.ini";
    throw std::runtime_error(
        "Cannot determine a per-user config directory; set an absolute HOME/XDG_CONFIG_HOME or APPDATA/USERPROFILE");
#elif defined(__APPLE__)
    if (const char* home = std::getenv("HOME"); home && *home)
        return std::filesystem::path(home) / "Library" / "Application Support" / "CiderTerminalLyrics" / "config.ini";
    throw std::runtime_error(
        "Cannot determine a per-user config directory; set an absolute HOME/XDG_CONFIG_HOME or APPDATA/USERPROFILE");
#else
    if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg)
        return std::filesystem::path(xdg) / "cider-terminal-lyrics" / "config.ini";
    if (const char* home = std::getenv("HOME"); home && *home)
        return std::filesystem::path(home) / ".config" / "cider-terminal-lyrics" / "config.ini";
    throw std::runtime_error(
        "Cannot determine a per-user config directory; set an absolute HOME/XDG_CONFIG_HOME or APPDATA/USERPROFILE");
#endif
}
const std::vector<ConfigField>& config_schema() {
    static const std::vector<ConfigField> fields{
#define CIDER_CONFIG_SCHEMA(type, name, value, low, high, description, choices, zero)                                  \
    {#name, &Config::name, low, high, description, choices, zero},
        CIDER_CONFIG_FIELDS(CIDER_CONFIG_SCHEMA)
#undef CIDER_CONFIG_SCHEMA
    };
    return fields;
}
void clamp_config(Config& c) {
    for (const auto& field : config_schema())
        std::visit(
            [&](auto member) {
                using T = std::decay_t<decltype(c.*member)>;
                if constexpr (std::is_same_v<T, int> || std::is_same_v<T, double>) {
                    if (!(field.allow_zero && c.*member == 0))
                        c.*member =
                            static_cast<T>(std::clamp(static_cast<double>(c.*member), field.minimum, field.maximum));
                }
            },
            field.member);
}
std::string config_value_text(const Config& c, const ConfigField& field) {
    std::ostringstream out;
    std::visit(
        [&](auto member) {
            using T = std::decay_t<decltype(c.*member)>;
            if constexpr (std::is_same_v<T, bool>)
                out << (c.*member ? "true" : "false");
            else
                out << c.*member;
        },
        field.member);
    return out.str();
}
std::string serialize_config(const Config& c) {
    std::ostringstream out;
    out << "# Cider Terminal Lyrics configuration\n# Edit atomically to avoid applying partial saves.\n# All RGB "
           "channels accept 0-255.\n";
    for (const auto& field : config_schema()) {
        if (*field.description) out << "# " << field.description << '\n';
        if (*field.choices) out << "# " << field.choices << '\n';
        if ((std::holds_alternative<int Config::*>(field.member) ||
             std::holds_alternative<double Config::*>(field.member)) &&
            field.maximum != 255)
            out << "# Range: " << field.minimum << ".." << field.maximum
                << (field.allow_zero ? "; 0 inherits the main scale" : "") << '\n';
        out << field.key << '=' << config_value_text(c, field) << '\n';
    }
    return out.str();
}
bool save_config(const Config& c, const std::filesystem::path& path, const std::vector<std::string>& keys,
                 const std::string& expected_token) {
    if (!path.is_absolute()) return false;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
    auto lock_path = path;
    lock_path += ".lock";
#ifdef _WIN32
    struct Lock {
        HANDLE handle = INVALID_HANDLE_VALUE;
        ~Lock() {
            if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
        }
    } lock;
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    while (g_running && Clock::now() < deadline) {
        lock.handle = CreateFileW(lock_path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (lock.handle != INVALID_HANDLE_VALUE) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    if (lock.handle == INVALID_HANDLE_VALUE) return false;
    const auto process_id = GetCurrentProcessId();
#else
    struct Lock {
        int fd = -1;
        ~Lock() {
            if (fd >= 0) {
                flock(fd, LOCK_UN);
                close(fd);
            }
        }
    } lock;
    lock.fd = open(lock_path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lock.fd < 0) return false;
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    while (flock(lock.fd, LOCK_EX | LOCK_NB) != 0) {
        if (!g_running || Clock::now() >= deadline || (errno != EWOULDBLOCK && errno != EINTR)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    const auto process_id = getpid();
#endif
    const bool exists = std::filesystem::exists(path, ec);
    if (ec) return false;
    if (exists && keys.empty()) return true;
    auto line_for = [&](const std::string& key) {
        const auto field = std::find_if(config_schema().begin(), config_schema().end(),
                                        [&](const ConfigField& item) { return key == item.key; });
        return field == config_schema().end() ? std::string{} : key + "=" + config_value_text(c, *field);
    };
    std::string content;
    if (exists) {
        const auto size = std::filesystem::file_size(path, ec);
        if (ec || size > 1024 * 1024) return false;
        std::ifstream input(path, std::ios::binary);
        if (!input) return false;
        std::string original((std::istreambuf_iterator<char>(input)), {});
        if (input.bad() || original.size() > 1024 * 1024) return false;
        size_t position = 0;
        std::set<std::string> found;
        while (position < original.size()) {
            const size_t end = original.find('\n', position),
                         count = end == std::string::npos ? original.size() - position : end - position + 1;
            const std::string line = original.substr(position, count);
            const size_t eq = line.find('=');
            const size_t prefix = position == 0 && line.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
            const std::string key = eq != std::string::npos && eq >= prefix
                                        ? lower_ascii(trim(line.substr(prefix, eq - prefix)))
                                        : std::string{};
            if (std::find(keys.begin(), keys.end(), key) != keys.end()) {
                if (!found.insert(key).second || (key == "apptoken" && trim(line.substr(eq + 1)) != expected_token))
                    return false;
                content +=
                    line.substr(0, prefix) + line_for(key) + (line.find("\r\n") != std::string::npos ? "\r\n" : "\n");
            } else
                content += line;
            position += count;
        }
        for (const auto& key : keys)
            if (!found.count(key)) {
                if (key == "apptoken" && !expected_token.empty()) return false;
                if (!content.empty() && content.back() != '\n') content += '\n';
                content += line_for(key) + '\n';
            }
    } else
        content = serialize_config(c);
    static std::atomic<unsigned long> sequence{0};
    auto temporary = path;
    temporary += ".tmp." + std::to_string(process_id) + "." + std::to_string(sequence.fetch_add(1));
#ifdef _WIN32
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(file, content.data(), static_cast<DWORD>(content.size()), &written, nullptr) &&
                    written == content.size() && FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok || !MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
#else
    const int file = open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (file < 0) return false;
    size_t written = 0;
    while (written < content.size()) {
        const ssize_t count = write(file, content.data() + written, content.size() - written);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) break;
        written += static_cast<size_t>(count);
    }
    const bool ok = written == content.size() && fsync(file) == 0;
    const int closed = close(file);
    if (!ok || closed != 0) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
    std::filesystem::rename(temporary, path, ec);
    if (ec) {
        std::filesystem::remove(temporary, ec);
        return false;
    }
    const int directory = open(path.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory < 0) return false;
    const bool durable = fsync(directory) == 0;
    close(directory);
    if (!durable) return false;
#endif
    return true;
}
double finite_number(const std::string& text) {
    size_t consumed = 0;
    const double value = std::stod(text, &consumed);
    if (!std::isfinite(value) || consumed != text.size()) throw std::invalid_argument("Invalid finite number");
    return value;
}
int integer_number(const std::string& text) {
    size_t consumed = 0;
    const int value = std::stoi(text, &consumed);
    if (consumed != text.size()) throw std::invalid_argument("Invalid integer");
    return value;
}
thread_local std::vector<ConfigDiagnostic> g_config_diagnostics;
// Reads the config file. Bad lines get reported and the old (or default) settings are kept.
Config load_config(const std::filesystem::path& path, bool create_if_missing, const Config* fallback) {
    g_config_diagnostics.clear();
    Config c = fallback ? *fallback : Config{};
    std::error_code size_error;
    const bool exists = std::filesystem::exists(path, size_error);
    if (size_error ||
        (exists && (!std::filesystem::is_regular_file(path, size_error) ||
                    std::filesystem::file_size(path, size_error) > 1024 * 1024)) ||
        size_error) {
        g_config_diagnostics.push_back({0, {}, {}, "Configuration must be a readable regular file of at most 1 MiB"});
        std::cerr << terminal_text(path.string()) << ": " << g_config_diagnostics.back().reason << '\n';
        return c;
    }
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (create_if_missing && !std::filesystem::exists(path) && save_config(c, path)) return c;
        g_config_diagnostics.push_back({0, {}, {}, "Cannot read or create configuration"});
        std::cerr << terminal_text(path.string()) << ": Cannot read or create configuration\n";
        return c;
    }
    std::string line;
    size_t line_number = 0;
    std::set<std::string> seen;
    while (std::getline(f, line)) {
        ++line_number;
        if (line.size() > 16384 || line_number > 4096) {
            g_config_diagnostics.push_back({line_number, {}, {}, "Configuration exceeds size limits"});
            break;
        }
        if (line_number == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            g_config_diagnostics.push_back({line_number, {}, {}, "Expected key=value"});
            continue;
        }
        const std::string key = lower_ascii(trim(line.substr(0, eq))), value = trim(line.substr(eq + 1));
        const auto field = std::find_if(config_schema().begin(), config_schema().end(),
                                        [&](const ConfigField& item) { return key == item.key; });
        if (field == config_schema().end()) continue;
        try {
            if (!seen.insert(key).second) throw std::invalid_argument("Duplicate setting");
            std::visit(
                [&](auto member) {
                    using T = std::decay_t<decltype(c.*member)>;
                    if constexpr (std::is_same_v<T, std::string>) {
                        std::string text = *field->choices ? lower_ascii(value) : value;
                        if (*field->choices &&
                            ("|" + std::string(field->choices) + "|").find("|" + text + "|") == std::string::npos)
                            throw std::invalid_argument("Unsupported option");
                        if (key == "api_host" && text.empty()) throw std::invalid_argument("Host cannot be empty");
                        c.*member = text;
                    } else if constexpr (std::is_same_v<T, bool>)
                        c.*member = parse_bool_text(value, false);
                    else {
                        const T parsed = [&] {
                            if constexpr (std::is_same_v<T, int>)
                                return integer_number(value);
                            else
                                return finite_number(value);
                        }();
                        if (!(field->allow_zero && parsed == 0) && (static_cast<double>(parsed) < field->minimum ||
                                                                    static_cast<double>(parsed) > field->maximum))
                            throw std::out_of_range("Value outside allowed range");
                        c.*member = parsed;
                    }
                },
                field->member);
        } catch (const std::exception& error) {
            g_config_diagnostics.push_back(
                {line_number, key, key == "apptoken" ? "<redacted>" : terminal_text(value), error.what()});
        }
    }
    if (f.bad()) g_config_diagnostics.push_back({line_number, {}, {}, "Configuration read failed"});
    if (seen.count("context_spread") && !seen.count("context_layout"))
        c.context_layout = c.context_spread ? "spread" : "packed";
    if (seen.count("text_scale") && !seen.count("big_font_scale")) c.big_font_scale = c.text_scale;
    if (seen.count("primary_r") && !seen.count("focus_r")) c.focus_r = c.primary_r;
    if (seen.count("primary_g") && !seen.count("focus_g")) c.focus_g = c.primary_g;
    if (seen.count("primary_b") && !seen.count("focus_b")) c.focus_b = c.primary_b;
    if (seen.count("secondary_r") && !seen.count("context_r")) c.context_r = c.secondary_r;
    if (seen.count("secondary_g") && !seen.count("context_g")) c.context_g = c.secondary_g;
    if (seen.count("secondary_b") && !seen.count("context_b")) c.context_b = c.secondary_b;
    for (const auto& error : g_config_diagnostics)
        std::cerr << path.string() << ':' << error.line << ": " << error.key << " " << error.value << ": "
                  << error.reason << '\n';
    return g_config_diagnostics.empty() ? c : fallback ? *fallback : Config{};
}

} // namespace cider
