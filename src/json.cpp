// Reads JSON from Cider. It has size and depth limits because the data comes over the network.
#include "json.hpp"

namespace cider {

class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}
    Json parse() {
        skip_ws();
        Json v = parse_value();
        skip_ws();
        if (i_ != s_.size()) throw std::runtime_error("trailing JSON data");
        return v;
    }

private:
    const std::string& s_;
    size_t i_ = 0;
    unsigned depth_ = 0;
    void skip_ws() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\r' || s_[i_] == '\n'))
            ++i_;
    }
    bool consume(char c) {
        skip_ws();
        if (i_ < s_.size() && s_[i_] == c) {
            ++i_;
            return true;
        }
        return false;
    }
    char peek() {
        skip_ws();
        return i_ < s_.size() ? s_[i_] : '\0';
    }
    Json parse_value() {
        skip_ws();
        if (i_ >= s_.size()) throw std::runtime_error("unexpected end of JSON");
        char c = s_[i_];
        if (c == '{' || c == '[') {
            if (++depth_ > 128) throw std::runtime_error("JSON nesting limit");
            Json value = c == '{' ? parse_object() : parse_array();
            --depth_;
            return value;
        }
        if (c == '"') return Json(parse_string());
        if (c == 't') {
            expect("true");
            return Json(true);
        }
        if (c == 'f') {
            expect("false");
            return Json(false);
        }
        if (c == 'n') {
            expect("null");
            return Json(nullptr);
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return Json(parse_number());
        throw std::runtime_error("bad JSON value");
    }
    void expect(const char* word) {
        size_t n = std::strlen(word);
        if (s_.compare(i_, n, word) != 0) throw std::runtime_error("bad JSON literal");
        i_ += n;
    }
    Json parse_object() {
        if (!consume('{')) throw std::runtime_error("expected {");
        Json::object o;
        skip_ws();
        if (consume('}')) return Json(std::move(o));
        for (;;) {
            if (peek() != '"') throw std::runtime_error("expected object key");
            std::string key = parse_string();
            if (!consume(':')) throw std::runtime_error("expected :");
            o.emplace(std::move(key), parse_value());
            if (consume('}')) break;
            if (!consume(',')) throw std::runtime_error("expected ,");
        }
        return Json(std::move(o));
    }
    Json parse_array() {
        if (!consume('[')) throw std::runtime_error("expected [");
        Json::array a;
        skip_ws();
        if (consume(']')) return Json(std::move(a));
        for (;;) {
            a.push_back(parse_value());
            if (consume(']')) break;
            if (!consume(',')) throw std::runtime_error("expected ,");
        }
        return Json(std::move(a));
    }
    static unsigned hex4(const std::string& s, size_t pos) {
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = s[pos + static_cast<size_t>(k)];
            v <<= 4;
            if (c >= '0' && c <= '9')
                v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f')
                v |= static_cast<unsigned>(10 + c - 'a');
            else if (c >= 'A' && c <= 'F')
                v |= static_cast<unsigned>(10 + c - 'A');
            else
                throw std::runtime_error("bad unicode escape");
        }
        return v;
    }
    std::string parse_string() {
        if (!consume('"')) throw std::runtime_error("expected string");
        std::string out;
        while (i_ < s_.size()) {
            char c = s_[i_++];
            if (c == '"') return out;
            if (c == '\\') {
                if (i_ >= s_.size()) throw std::runtime_error("bad escape");
                char e = s_[i_++];
                switch (e) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (i_ + 4 > s_.size()) throw std::runtime_error("short unicode escape");
                        unsigned cp = hex4(s_, i_);
                        i_ += 4;
                        if (cp >= 0xD800 && cp <= 0xDBFF && i_ + 6 <= s_.size() && s_[i_] == '\\' &&
                            s_[i_ + 1] == 'u') {
                            unsigned low = hex4(s_, i_ + 2);
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                i_ += 6;
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                            }
                        }
                        if (cp >= 0xD800 && cp <= 0xDFFF) throw std::runtime_error("Unpaired Unicode surrogate");
                        append_utf8(out, cp);
                        break;
                    }
                    default: throw std::runtime_error("unknown escape");
                }
            } else {
                if (static_cast<unsigned char>(c) < 32) throw std::runtime_error("Unescaped JSON control");
                out.push_back(c);
            }
        }
        throw std::runtime_error("unterminated string");
    }
    double parse_number() {
        const size_t start = i_;
        if (s_[i_] == '-') ++i_;
        if (i_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[i_])))
            throw std::runtime_error("Missing JSON integer");
        if (s_[i_] == '0')
            ++i_;
        else
            while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_])))
                ++i_;
        if (i_ < s_.size() && s_[i_] == '.') {
            const size_t digits = ++i_;
            while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_])))
                ++i_;
            if (i_ == digits) throw std::runtime_error("Missing JSON fraction");
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            const size_t digits = i_;
            while (i_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[i_])))
                ++i_;
            if (i_ == digits) throw std::runtime_error("Missing JSON exponent");
        }
        return finite_number(s_.substr(start, i_ - start));
    }
};
std::optional<Json> parse_json(const std::string& s) {
    try {
        return JsonParser(s).parse();
    } catch (...) {
        return std::nullopt;
    }
}
std::string get_string(const Json* j, const std::string& key, const std::string& fallback) {
    if (!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_string()) ? v->string() : fallback;
}
double get_number(const Json* j, const std::string& key, double fallback) {
    if (!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_number()) ? v->number() : fallback;
}
bool get_bool(const Json* j, const std::string& key, bool fallback) {
    if (!j) return fallback;
    const Json* v = j->get(key);
    return (v && v->is_bool()) ? v->boolean() : fallback;
}

} // namespace cider
