// A very small HTTP client for Cider's API. It only talks to this computer, so it doesn't need HTTPS.
#include "json.hpp"

namespace cider {

ApiEndpoint g_api;
std::mutex g_api_mutex;
thread_local std::string g_http_error;
ApiEndpoint api_endpoint_snapshot() {
    std::lock_guard<std::mutex> lock(g_api_mutex);
    return g_api;
}
thread_local std::optional<ApiEndpoint> g_request_endpoint;
void set_api_endpoint(const Config& c) {
    std::lock_guard<std::mutex> lock(g_api_mutex);
    g_api.host = c.api_host;
    g_api.port = c.api_port;
    g_api.timeout_ms = c.connect_timeout_ms;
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
int wait_socket(socket_t sock, bool writing, int milliseconds) {
#ifdef _WIN32
    fd_set ready, errors;
    FD_ZERO(&ready);
    FD_ZERO(&errors);
    FD_SET(sock, &ready);
    FD_SET(sock, &errors);
    timeval timeout{};
    timeout.tv_sec = milliseconds / 1000;
    timeout.tv_usec = (milliseconds % 1000) * 1000;
    return select(0, writing ? nullptr : &ready, writing ? &ready : nullptr, &errors, &timeout);
#else
    pollfd descriptor{sock, static_cast<short>(writing ? POLLOUT : POLLIN), 0};
    return poll(&descriptor, 1, milliseconds);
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
bool send_all(socket_t s, const std::string& data, Clock::time_point deadline, const std::function<bool()>& cancelled) {
    size_t sent = 0;
    while (sent < data.size() && g_running && !(cancelled && cancelled()) && Clock::now() < deadline) {
        const int ready = wait_socket(s, true, 50);
        if (ready == 0) continue;
        if (ready < 0) {
            if (socket_retryable()) continue;
            return false;
        }
#ifdef _WIN32
        int n = send(s, data.data() + sent, static_cast<int>(std::min<size_t>(data.size() - sent, 65536)), 0);
#else
#ifdef MSG_NOSIGNAL
        ssize_t n = send(s, data.data() + sent, std::min<size_t>(data.size() - sent, 65536), MSG_NOSIGNAL);
#else
        ssize_t n = send(s, data.data() + sent, std::min<size_t>(data.size() - sent, 65536), 0);
#endif
#endif
        if (n < 0 && socket_retryable()) continue;
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return sent == data.size();
}
enum class ChunkStatus { Incomplete, Complete, Malformed };
struct ChunkDecoder {
    size_t position = 0;
    bool trailers = false;
    std::string body;
    ChunkStatus update(const std::string& in) {
        if (trailers) {
            if (in.compare(position, 2, "\r\n") == 0 || in.find("\r\n\r\n", position) != std::string::npos)
                return ChunkStatus::Complete;
            return ChunkStatus::Incomplete;
        }
        while (position < in.size()) {
            const size_t eol = in.find("\r\n", position);
            if (eol == std::string::npos) return ChunkStatus::Incomplete;
            const size_t semi = in.find(';', position);
            const size_t end = semi < eol ? semi : eol;
            if (end == position) return ChunkStatus::Malformed;
            size_t length = 0;
            for (size_t i = position; i < end; ++i) {
                const unsigned char c = static_cast<unsigned char>(in[i]);
                const int digit = c >= '0' && c <= '9'   ? c - '0'
                                  : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                  : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                         : -1;
                if (digit < 0 || length > (16 * 1024 * 1024 - static_cast<size_t>(digit)) / 16)
                    return ChunkStatus::Malformed;
                length = length * 16 + static_cast<size_t>(digit);
            }
            const size_t begin = eol + 2;
            if (length == 0) {
                position = begin;
                trailers = true;
                return update(in);
            }
            if (length > in.size() - begin || in.size() - begin - length < 2) return ChunkStatus::Incomplete;
            if (in.compare(begin + length, 2, "\r\n") != 0 || body.size() + length > 16 * 1024 * 1024)
                return ChunkStatus::Malformed;
            body.append(in, begin, length);
            position = begin + length + 2;
        }
        return ChunkStatus::Incomplete;
    }
};
std::string last_socket_error_text() {
#ifdef _WIN32
    const int code = WSAGetLastError();
    char* msg = nullptr;
    DWORD n =
        FormatMessageA(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, static_cast<DWORD>(code), 0, reinterpret_cast<LPSTR>(&msg), 0, nullptr);
    std::string out = "WSA " + std::to_string(code);
    if (n && msg) {
        std::string detail(msg, n);
        while (!detail.empty() && (detail.back() == '\r' || detail.back() == '\n' || detail.back() == ' '))
            detail.pop_back();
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
    return std::string("http://") + (needs_brackets ? "[" + terminal_text(api.host) + "]" : terminal_text(api.host)) +
           ":" + std::to_string(api.port);
}
bool connect_with_timeout(socket_t sock, const sockaddr* address, socket_length_t length, int timeout_ms,
                          const std::function<bool()>& cancelled) {
#ifdef _WIN32
    u_long mode = 1;
    if (ioctlsocket(sock, FIONBIO, &mode) != 0) return false;
#else
    const int flags = fcntl(sock, F_GETFL, 0);
    if (flags < 0 || fcntl(sock, F_SETFL, flags | O_NONBLOCK) < 0) return false;
#endif
    bool connected = connect(sock, address, length) == 0;
#ifdef _WIN32
    const bool pending = !connected && WSAGetLastError() == WSAEWOULDBLOCK;
#else
    const bool pending = !connected && errno == EINPROGRESS;
#endif
    if (pending) {
        const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
        while (g_running && !(cancelled && cancelled()) && Clock::now() < deadline) {
            const int ready = wait_socket(sock, true, 50);
            if (ready > 0) {
                int error = 0;
                socket_length_t size = sizeof(error);
                connected =
                    getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) == 0 && error == 0;
#ifdef _WIN32
                if (error) WSASetLastError(error);
#else
                if (error) errno = error;
#endif
                break;
            }
            if (ready < 0) {
                if (socket_retryable()) continue;
                break;
            }
        }
    }
    return connected;
}
// Sends one request to Cider and waits for the answer. Returns nothing if the connection fails.
std::optional<HttpResponse> http_request(const std::string& method, const std::string& path, const std::string& token,
                                         const std::string& body, int timeout_ms,
                                         const std::function<bool()>& cancelled) {
    g_http_error.clear();
    const ApiEndpoint api = g_request_endpoint.value_or(api_endpoint_snapshot());
    if (timeout_ms < 0) timeout_ms = api.timeout_ms;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    if (token.find_first_of("\r\n") != std::string::npos || api.host.find_first_of("\r\n") != std::string::npos) {
        g_http_error = "Invalid HTTP header value";
        return std::nullopt;
    }
    struct SocketAddress {
        sockaddr_storage value{};
        socket_length_t length = 0;
        int family = AF_UNSPEC;
    };
    struct AddressCache {
        std::string host;
        int port = 0;
        std::vector<SocketAddress> addresses;
    };
    static thread_local AddressCache cache;
    if (cache.host != api.host || cache.port != api.port) cache.addresses.clear();
    if (cache.addresses.empty()) {
        std::string host = lower_ascii(trim(api.host));
        if (host.size() > 2 && host.front() == '[' && host.back() == ']') host = host.substr(1, host.size() - 2);
        const std::vector<std::string> hosts =
            host == "localhost" ? std::vector<std::string>{"127.0.0.1", "::1"} : std::vector<std::string>{host};
        for (const auto& name : hosts) {
            SocketAddress address;
            sockaddr_in ipv4{};
            sockaddr_in6 ipv6{};
            if (inet_pton(AF_INET, name.c_str(), &ipv4.sin_addr) == 1 && (ntohl(ipv4.sin_addr.s_addr) >> 24) == 127) {
                ipv4.sin_family = AF_INET;
                ipv4.sin_port = htons(static_cast<unsigned short>(api.port));
                std::memcpy(&address.value, &ipv4, sizeof(ipv4));
                address.length = sizeof(ipv4);
                address.family = AF_INET;
            } else if (inet_pton(AF_INET6, name.c_str(), &ipv6.sin6_addr) == 1 &&
                       IN6_IS_ADDR_LOOPBACK(&ipv6.sin6_addr)) {
                ipv6.sin6_family = AF_INET6;
                ipv6.sin6_port = htons(static_cast<unsigned short>(api.port));
                std::memcpy(&address.value, &ipv6, sizeof(ipv6));
                address.length = sizeof(ipv6);
                address.family = AF_INET6;
            } else {
                cache.addresses.clear();
                g_http_error =
                    "Plain HTTP is restricted to loopback. Use localhost, 127.x.x.x, ::1, or a local secure tunnel.";
                return std::nullopt;
            }
            cache.addresses.push_back(address);
        }
        cache.host = api.host;
        cache.port = api.port;
    }
    socket_t sock = kInvalidSocket;
    std::vector<std::string> attempts;
    for (const auto& address : cache.addresses) {
        if (!g_running || (cancelled && cancelled()) || Clock::now() >= deadline) break;
        socket_t candidate = socket(address.family, SOCK_STREAM, IPPROTO_TCP);
        if (candidate == kInvalidSocket) continue;
#ifdef SO_NOSIGPIPE
        const int no_sigpipe = 1;
        setsockopt(candidate, SOL_SOCKET, SO_NOSIGPIPE, &no_sigpipe, sizeof(no_sigpipe));
#endif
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
        if (getnameinfo(reinterpret_cast<const sockaddr*>(&address.value), address.length, numeric, sizeof(numeric),
                        nullptr, 0, NI_NUMERICHOST) != 0) {
            numeric[0] = '?';
            numeric[1] = '\0';
        }
        if (connect_with_timeout(
                candidate, reinterpret_cast<const sockaddr*>(&address.value), address.length,
                static_cast<int>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count()),
                cancelled)) {
            sock = candidate;
            break;
        }
        attempts.push_back(std::string(numeric) + " -> " + last_socket_error_text());
        close_socket(candidate);
    }
    if (sock == kInvalidSocket) {
        cache.addresses.clear();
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
    const std::string host_header = host_needs_brackets ? "[" + api.host + "]" : api.host;
    std::ostringstream req;
    req << method << ' ' << path << " HTTP/1.1\r\n"
        << "Host: " << host_header << ':' << api.port << "\r\n"
        << "Accept: application/json\r\n"
        << "Accept-Encoding: identity\r\n"
        << "Connection: close\r\n";
    if (!token.empty()) req << "apptoken: " << token << "\r\n";
    if (!body.empty() || method == "POST" || method == "PUT" || method == "PATCH") {
        req << "Content-Type: application/json\r\n" << "Content-Length: " << body.size() << "\r\n";
    }
    req << "\r\n" << body;
    if (!send_all(sock, req.str(), deadline, cancelled)) {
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
    for (;;) {
        if (!g_running || (cancelled && cancelled())) {
            close_socket(sock);
            return std::nullopt;
        }
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
        if (remaining <= 0) {
            g_http_error = "HTTP response timed out";
            close_socket(sock);
            return std::nullopt;
        }
        const int ready = wait_socket(sock, false, static_cast<int>(std::min<std::int64_t>(50, remaining)));
        if (ready == 0) continue;
        if (ready < 0) {
            if (socket_retryable()) continue;
            g_http_error = last_socket_error_text();
            close_socket(sock);
            return std::nullopt;
        }
#ifdef _WIN32
        int n = recv(sock, buf, static_cast<int>(sizeof(buf)), 0);
#else
        ssize_t n = recv(sock, buf, sizeof(buf), 0);
#endif
        if (n == 0) break;
        if (n < 0) {
            if (socket_retryable()) continue;
            g_http_error = "Connected, but failed while receiving the HTTP response: " + last_socket_error_text();
            close_socket(sock);
            return std::nullopt;
        }
        raw.append(buf, static_cast<size_t>(n));
        if (raw.size() > 16 * 1024 * 1024) {
            g_http_error = "HTTP response exceeds 16 MiB";
            close_socket(sock);
            return std::nullopt;
        }
        if (body_start == std::string::npos) {
            const size_t end = raw.find("\r\n\r\n");
            if (end != std::string::npos) {
                body_start = end + 4;
                decoder.position = body_start;
                std::istringstream headers(raw.substr(0, end));
                std::string header, http_version;
                std::getline(headers, header);
                std::istringstream status(header);
                status >> http_version >> response.status;
                if (response.status < 100 || response.status > 599 || http_version.compare(0, 5, "HTTP/") != 0) {
                    g_http_error = "Cider returned an invalid HTTP status";
                    close_socket(sock);
                    return std::nullopt;
                }
                while (std::getline(headers, header)) {
                    const size_t colon = header.find(':');
                    if (colon == std::string::npos) continue;
                    const std::string name = lower_ascii(trim(header.substr(0, colon))),
                                      value = trim(header.substr(colon + 1));
                    const auto existing = response.headers.find(name);
                    if (existing != response.headers.end() && name == "content-length" && existing->second != value) {
                        g_http_error = "Conflicting HTTP content lengths";
                        close_socket(sock);
                        return std::nullopt;
                    }
                    response.headers[name] = existing != response.headers.end() && name == "transfer-encoding"
                                                 ? existing->second + "," + value
                                                 : value;
                }
                const auto length = response.headers.find("content-length");
                if (length != response.headers.end()) {
                    try {
                        const auto& value = length->second;
                        if (value.empty() ||
                            std::any_of(value.begin(), value.end(), [](unsigned char c) { return !std::isdigit(c); }))
                            throw std::invalid_argument("Invalid length");
                        const auto count = std::stoull(value);
                        if (count > 16 * 1024 * 1024) throw std::out_of_range("Large length");
                        content_length = static_cast<size_t>(count);
                    } catch (...) {
                        g_http_error = "Invalid HTTP content length";
                        close_socket(sock);
                        return std::nullopt;
                    }
                }
                const auto transfer = response.headers.find("transfer-encoding");
                chunked = transfer != response.headers.end() &&
                          lower_ascii(transfer->second).find("chunked") != std::string::npos;
            }
        }
        if (body_start != std::string::npos) {
            if (chunked) {
                chunk_status = decoder.update(raw);
                if (chunk_status == ChunkStatus::Malformed) {
                    g_http_error = "Malformed chunked HTTP response";
                    close_socket(sock);
                    return std::nullopt;
                }
                if (chunk_status == ChunkStatus::Complete) break;
            } else if ((content_length && raw.size() - body_start >= *content_length) || response.status == 204 ||
                       response.status == 304 || method == "HEAD")
                break;
        }
    }
    close_socket(sock);
    if (body_start == std::string::npos) {
        g_http_error = "Cider accepted the connection but returned an invalid HTTP response";
        return std::nullopt;
    }
    if (chunked) {
        if (chunk_status != ChunkStatus::Complete) {
            g_http_error = "Incomplete chunked HTTP response";
            return std::nullopt;
        }
        response.body = std::move(decoder.body);
    } else {
        if (content_length && raw.size() - body_start < *content_length) {
            g_http_error = "Incomplete HTTP response";
            return std::nullopt;
        }
        response.body = raw.substr(body_start, content_length.value_or(std::string::npos));
    }
    return response;
}

std::string api_error_message(const HttpResponse& r) {
    auto j = parse_json(r.body);
    if (!j) return "HTTP " + std::to_string(r.status);
    const Json* e = j->get("error");
    if (!e || !e->is_object()) return "HTTP " + std::to_string(r.status);
    std::string code = terminal_text(get_string(e, "code"));
    std::string message = terminal_text(get_string(e, "message"));
    if (!code.empty() && !message.empty()) return code + ": " + message;
    return !message.empty() ? message : (!code.empty() ? code : "HTTP " + std::to_string(r.status));
}

} // namespace cider
