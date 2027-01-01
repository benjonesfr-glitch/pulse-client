#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace pulse::json {

// Small, dependency-free JSON value used by configuration, profiles, themes,
// blueprints and plugin manifests. Numbers are doubles; integer-valued numbers
// are serialized without a decimal point.
class Value {
public:
    using Array = std::vector<Value>;
    using Object = std::map<std::string, Value>;

    enum class Type : std::uint8_t { Null, Bool, Number, String, Array, Object };

private:
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> m_data;

public:
    Value() : m_data(nullptr) {}
    Value(std::nullptr_t) : m_data(nullptr) {}
    Value(bool value) : m_data(value) {}
    Value(int value) : m_data(static_cast<double>(value)) {}
    Value(std::int64_t value) : m_data(static_cast<double>(value)) {}
    Value(double value) : m_data(value) {}
    Value(const char* value) : m_data(std::string(value ? value : "")) {}
    Value(std::string value) : m_data(std::move(value)) {}
    Value(std::string_view value) : m_data(std::string(value)) {}
    Value(Array value) : m_data(std::move(value)) {}
    Value(Object value) : m_data(std::move(value)) {}

    static Value object() { return Value(Object{}); }
    static Value array() { return Value(Array{}); }
    static Value object(std::initializer_list<std::pair<const std::string, Value>> entries) {
        Object result;
        for (const auto& [key, value] : entries) result[key] = value;
        return Value(std::move(result));
    }
    static Value array(std::initializer_list<Value> entries) {
        return Value(Array(entries));
    }

    Type type() const { return static_cast<Type>(m_data.index()); }
    bool isNull() const { return type() == Type::Null; }
    bool isBool() const { return type() == Type::Bool; }
    bool isNumber() const { return type() == Type::Number; }
    bool isString() const { return type() == Type::String; }
    bool isArray() const { return type() == Type::Array; }
    bool isObject() const { return type() == Type::Object; }

    bool asBool(bool fallback = false) const {
        return isBool() ? std::get<bool>(m_data) : fallback;
    }
    double asNumber(double fallback = 0.0) const {
        return isNumber() ? std::get<double>(m_data) : fallback;
    }
    int asInt(int fallback = 0) const {
        return isNumber() ? static_cast<int>(std::get<double>(m_data)) : fallback;
    }
    std::int64_t asInt64(std::int64_t fallback = 0) const {
        return isNumber() ? static_cast<std::int64_t>(std::get<double>(m_data)) : fallback;
    }
    const std::string& asString() const {
        static const std::string empty;
        return isString() ? std::get<std::string>(m_data) : empty;
    }
    std::string asStringOr(std::string fallback) const {
        return isString() ? std::get<std::string>(m_data) : std::move(fallback);
    }
    Array& asArray() {
        static Array empty;
        if (!isArray()) {
            m_data = Array{};
        }
        return std::get<Array>(m_data);
    }
    const Array& asArray() const {
        static const Array empty;
        return isArray() ? std::get<Array>(m_data) : empty;
    }
    Object& asObject() {
        if (!isObject()) {
            m_data = Object{};
        }
        return std::get<Object>(m_data);
    }
    const Object& asObject() const {
        static const Object empty;
        return isObject() ? std::get<Object>(m_data) : empty;
    }

    bool contains(std::string_view key) const {
        if (!isObject()) return false;
        const auto& obj = std::get<Object>(m_data);
        return obj.find(std::string(key)) != obj.end();
    }
    const Value& at(std::string_view key) const {
        static const Value nullValue;
        if (!isObject()) return nullValue;
        const auto& obj = std::get<Object>(m_data);
        auto it = obj.find(std::string(key));
        return it == obj.end() ? nullValue : it->second;
    }
    Value& operator[](std::string_view key) {
        return asObject()[std::string(key)];
    }
    const Value& operator[](std::string_view key) const {
        return at(key);
    }
    Value& operator[](std::size_t index) {
        auto& arr = asArray();
        if (index >= arr.size()) arr.resize(index + 1);
        return arr[index];
    }
    const Value& operator[](std::size_t index) const {
        static const Value nullValue;
        const auto& arr = asArray();
        return index < arr.size() ? arr[index] : nullValue;
    }

    void push(Value value) {
        asArray().push_back(std::move(value));
    }
    std::size_t size() const {
        if (isArray()) return std::get<Array>(m_data).size();
        if (isObject()) return std::get<Object>(m_data).size();
        if (isString()) return std::get<std::string>(m_data).size();
        return 0;
    }
    bool empty() const { return size() == 0; }

    bool operator==(const Value& other) const { return m_data == other.m_data; }
    bool operator!=(const Value& other) const { return !(*this == other); }

    std::string dump(int indent = -1) const;
};

struct ParseResult {
    std::optional<Value> value;
    std::string error;
    explicit operator bool() const { return value.has_value(); }
};

ParseResult parse(std::string_view text);
std::string escapeString(std::string_view text);

} // namespace pulse::json
