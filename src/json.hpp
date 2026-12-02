#pragma once
// A small JSON reader, just enough for Cider's answers.
#include "core.hpp"

namespace cider {

class Json {
public:
    using array = std::vector<Json>;
    using object = std::map<std::string, Json>;
    using value = std::variant<std::nullptr_t, bool, double, std::string, array, object>;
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
    const std::string& string() const {
        static const std::string empty;
        return is_string() ? std::get<std::string>(v_) : empty;
    }
    const array& items() const {
        static const array empty;
        return is_array() ? std::get<array>(v_) : empty;
    }
    const object& fields() const {
        static const object empty;
        return is_object() ? std::get<object>(v_) : empty;
    }
    const Json* get(const std::string& key) const {
        if (!is_object()) return nullptr;
        const auto& o = std::get<object>(v_);
        auto it = o.find(key);
        return it == o.end() ? nullptr : &it->second;
    }

private:
    value v_;
};

std::optional<Json> parse_json(const std::string& s);
std::string get_string(const Json* j, const std::string& key, const std::string& fallback = {});
double get_number(const Json* j, const std::string& key, double fallback = 0.0);
bool get_bool(const Json* j, const std::string& key, bool fallback = false);

} // namespace cider
