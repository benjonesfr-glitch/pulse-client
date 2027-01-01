#include "core/Json.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace pulse::json {

namespace {

constexpr int kMaxDepth = 64;
constexpr std::size_t kMaxInputBytes = 64ull * 1024ull * 1024ull;

void appendIndent(std::string& out, int indent, int depth) {
    if (indent < 0) return;
    out.push_back('\n');
    out.append(static_cast<std::size_t>(indent * depth), ' ');
}

void dumpValue(const Value& value, std::string& out, int indent, int depth) {
    switch (value.type()) {
        case Value::Type::Null:
            out += "null";
            break;
        case Value::Type::Bool:
            out += value.asBool() ? "true" : "false";
            break;
        case Value::Type::Number: {
            double number = value.asNumber();
            if (!std::isfinite(number)) {
                out += "null";
                break;
            }
            if (number == 0.0) number = 0.0; // normalize -0
            char buffer[64];
            if (std::floor(number) == number && std::fabs(number) < 9007199254740992.0) {
                auto result = std::to_chars(buffer, buffer + sizeof(buffer), static_cast<std::int64_t>(number));
                if (result.ec == std::errc{}) {
                    out.append(buffer, result.ptr);
                    break;
                }
            }
            auto result = std::to_chars(buffer, buffer + sizeof(buffer), number);
            if (result.ec == std::errc{}) {
                out.append(buffer, result.ptr);
            } else {
                out += "null";
            }
            break;
        }
        case Value::Type::String:
            out += escapeString(value.asString());
            break;
        case Value::Type::Array: {
            const auto& arr = value.asArray();
            if (arr.empty()) {
                out += "[]";
                break;
            }
            out.push_back('[');
            for (std::size_t i = 0; i < arr.size(); ++i) {
                if (i > 0) out.push_back(',');
                appendIndent(out, indent, depth + 1);
                dumpValue(arr[i], out, indent, depth + 1);
            }
            appendIndent(out, indent, depth);
            out.push_back(']');
            break;
        }
        case Value::Type::Object: {
            const auto& obj = value.asObject();
            if (obj.empty()) {
                out += "{}";
                break;
            }
            out.push_back('{');
            bool first = true;
            for (const auto& [key, item] : obj) {
                if (!first) out.push_back(',');
                first = false;
                appendIndent(out, indent, depth + 1);
                out += escapeString(key);
                out.push_back(':');
                if (indent >= 0) out.push_back(' ');
                dumpValue(item, out, indent, depth + 1);
            }
            appendIndent(out, indent, depth);
            out.push_back('}');
            break;
        }
    }
}

void appendUtf8(std::string& out, std::uint32_t codepoint) {
    if (codepoint <= 0x7F) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
}

class Parser {
public:
    explicit Parser(std::string_view text) : m_text(text) {}

    ParseResult parseDocument() {
        skipWhitespace();
        if (m_pos >= m_text.size()) return fail("empty document");
        Value value;
        if (!parseValue(value, 0)) return {std::nullopt, m_error};
        skipWhitespace();
        if (m_pos != m_text.size()) return fail("unexpected trailing data");
        return {std::move(value), {}};
    }

private:
    std::string_view m_text;
    std::size_t m_pos = 0;
    std::string m_error;

    ParseResult fail(const std::string& message) {
        if (m_error.empty()) {
            m_error = message + " at byte " + std::to_string(m_pos);
        }
        return {std::nullopt, m_error};
    }

    void skipWhitespace() {
        while (m_pos < m_text.size()) {
            char c = m_text[m_pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++m_pos;
            } else {
                break;
            }
        }
    }

    bool parseValue(Value& out, int depth) {
        if (depth > kMaxDepth) {
            m_error = "maximum nesting depth exceeded";
            return false;
        }
        skipWhitespace();
        if (m_pos >= m_text.size()) {
            m_error = "unexpected end of input";
            return false;
        }
        char c = m_text[m_pos];
        switch (c) {
            case 'n': return parseLiteral("null", Value(nullptr), out);
            case 't': return parseLiteral("true", Value(true), out);
            case 'f': return parseLiteral("false", Value(false), out);
            case '"': {
                std::string text;
                if (!parseString(text)) return false;
                out = Value(std::move(text));
                return true;
            }
            case '[': return parseArray(out, depth);
            case '{': return parseObject(out, depth);
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
                m_error = std::string("unexpected character '") + c + "'";
                return false;
        }
    }

    bool parseLiteral(std::string_view literal, Value value, Value& out) {
        if (m_text.substr(m_pos, literal.size()) != literal) {
            m_error = "invalid literal";
            return false;
        }
        m_pos += literal.size();
        out = std::move(value);
        return true;
    }

    bool parseHex4(std::uint32_t& out) {
        if (m_pos + 4 > m_text.size()) {
            m_error = "truncated unicode escape";
            return false;
        }
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            char c = m_text[m_pos++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<std::uint32_t>(c - 'A' + 10);
            else {
                m_error = "invalid unicode escape";
                return false;
            }
        }
        out = value;
        return true;
    }

    bool parseString(std::string& out) {
        if (m_text[m_pos] != '"') {
            m_error = "expected string";
            return false;
        }
        ++m_pos;
        out.clear();
        while (m_pos < m_text.size()) {
            unsigned char c = static_cast<unsigned char>(m_text[m_pos++]);
            if (c == '"') return true;
            if (c < 0x20) {
                m_error = "unescaped control character in string";
                return false;
            }
            if (c != '\\') {
                out.push_back(static_cast<char>(c));
                continue;
            }
            if (m_pos >= m_text.size()) {
                m_error = "truncated escape sequence";
                return false;
            }
            char esc = m_text[m_pos++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    std::uint32_t cp = 0;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (m_pos + 2 <= m_text.size() && m_text[m_pos] == '\\' && m_text[m_pos + 1] == 'u') {
                            m_pos += 2;
                            std::uint32_t low = 0;
                            if (!parseHex4(low)) return false;
                            if (low < 0xDC00 || low > 0xDFFF) {
                                m_error = "invalid low surrogate";
                                return false;
                            }
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        } else {
                            m_error = "missing low surrogate";
                            return false;
                        }
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        m_error = "unexpected low surrogate";
                        return false;
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default:
                    m_error = "invalid escape sequence";
                    return false;
            }
        }
        m_error = "unterminated string";
        return false;
    }

    bool parseNumber(Value& out) {
        std::size_t start = m_pos;
        if (m_text[m_pos] == '-') ++m_pos;
        if (m_pos >= m_text.size()) {
            m_error = "invalid number";
            return false;
        }
        if (m_text[m_pos] == '0') {
            ++m_pos;
        } else if (m_text[m_pos] >= '1' && m_text[m_pos] <= '9') {
            while (m_pos < m_text.size() && m_text[m_pos] >= '0' && m_text[m_pos] <= '9') ++m_pos;
        } else {
            m_error = "invalid number";
            return false;
        }
        if (m_pos < m_text.size() && m_text[m_pos] == '.') {
            ++m_pos;
            if (m_pos >= m_text.size() || m_text[m_pos] < '0' || m_text[m_pos] > '9') {
                m_error = "invalid fraction";
                return false;
            }
            while (m_pos < m_text.size() && m_text[m_pos] >= '0' && m_text[m_pos] <= '9') ++m_pos;
        }
        if (m_pos < m_text.size() && (m_text[m_pos] == 'e' || m_text[m_pos] == 'E')) {
            ++m_pos;
            if (m_pos < m_text.size() && (m_text[m_pos] == '+' || m_text[m_pos] == '-')) ++m_pos;
            if (m_pos >= m_text.size() || m_text[m_pos] < '0' || m_text[m_pos] > '9') {
                m_error = "invalid exponent";
                return false;
            }
            while (m_pos < m_text.size() && m_text[m_pos] >= '0' && m_text[m_pos] <= '9') ++m_pos;
        }
        double number = 0.0;
        auto begin = m_text.data() + start;
        auto end = m_text.data() + m_pos;
        auto result = std::from_chars(begin, end, number);
        if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(number)) {
            m_error = "number out of range";
            return false;
        }
        out = Value(number);
        return true;
    }

    bool parseArray(Value& out, int depth) {
        ++m_pos;
        Value::Array arr;
        skipWhitespace();
        if (m_pos < m_text.size() && m_text[m_pos] == ']') {
            ++m_pos;
            out = Value(std::move(arr));
            return true;
        }
        while (true) {
            Value item;
            if (!parseValue(item, depth + 1)) return false;
            arr.push_back(std::move(item));
            skipWhitespace();
            if (m_pos >= m_text.size()) {
                m_error = "unterminated array";
                return false;
            }
            char c = m_text[m_pos++];
            if (c == ']') break;
            if (c != ',') {
                m_error = "expected ',' or ']'";
                return false;
            }
        }
        out = Value(std::move(arr));
        return true;
    }

    bool parseObject(Value& out, int depth) {
        ++m_pos;
        Value::Object obj;
        skipWhitespace();
        if (m_pos < m_text.size() && m_text[m_pos] == '}') {
            ++m_pos;
            out = Value(std::move(obj));
            return true;
        }
        while (true) {
            skipWhitespace();
            if (m_pos >= m_text.size() || m_text[m_pos] != '"') {
                m_error = "expected object key";
                return false;
            }
            std::string key;
            if (!parseString(key)) return false;
            skipWhitespace();
            if (m_pos >= m_text.size() || m_text[m_pos] != ':') {
                m_error = "expected ':' after object key";
                return false;
            }
            ++m_pos;
            Value item;
            if (!parseValue(item, depth + 1)) return false;
            obj[std::move(key)] = std::move(item);
            skipWhitespace();
            if (m_pos >= m_text.size()) {
                m_error = "unterminated object";
                return false;
            }
            char c = m_text[m_pos++];
            if (c == '}') break;
            if (c != ',') {
                m_error = "expected ',' or '}'";
                return false;
            }
        }
        out = Value(std::move(obj));
        return true;
    }
};

} // namespace

std::string escapeString(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 2);
    out.push_back('"');
    for (unsigned char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned>(c));
                    out += buffer;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
    return out;
}

std::string Value::dump(int indent) const {
    std::string out;
    dumpValue(*this, out, indent, 0);
    return out;
}

ParseResult parse(std::string_view text) {
    if (text.size() > kMaxInputBytes) {
        return {std::nullopt, "input exceeds 64 MiB limit"};
    }
    Parser parser(text);
    return parser.parseDocument();
}

} // namespace pulse::json
