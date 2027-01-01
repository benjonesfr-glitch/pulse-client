#include "editor/SvgImport.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace pulse::editor {

namespace {

constexpr std::size_t kMaxSvgBytes = 8ull * 1024ull * 1024ull;
constexpr int kMaxSvgElements = 20000;
constexpr int kMaxSvgDepth = 64;
constexpr int kHardSvgObjects = 65536;
constexpr std::size_t kGeometryPointCap = 65536;

bool isSvgSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

bool isSvgDigit(char c) {
    return c >= '0' && c <= '9';
}

bool isNameStart(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

bool isNameChar(char c) {
    return isNameStart(c) || isSvgDigit(c) || c == '-' || c == '.' || c == ':';
}

std::string_view trimView(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && isSvgSpace(text[begin])) ++begin;
    while (end > begin && isSvgSpace(text[end - 1])) --end;
    return text.substr(begin, end - begin);
}

std::string atByte(std::size_t pos) {
    return " at byte " + std::to_string(pos);
}

// Parses a decimal number starting at `pos` (no leading whitespace). Accepts a
// leading '+' as well as '-', which std::from_chars alone would reject.
bool parseNumberAt(std::string_view text, std::size_t& pos, double& out) {
    const std::size_t n = text.size();
    std::size_t i = pos;
    if (i >= n) return false;
    const std::size_t rawStart = i;
    bool negative = false;
    if (text[i] == '+' || text[i] == '-') {
        negative = text[i] == '-';
        ++i;
    }
    bool hasDigits = false;
    while (i < n && isSvgDigit(text[i])) {
        ++i;
        hasDigits = true;
    }
    if (i < n && text[i] == '.') {
        ++i;
        while (i < n && isSvgDigit(text[i])) {
            ++i;
            hasDigits = true;
        }
    }
    if (!hasDigits) return false;
    if (i < n && (text[i] == 'e' || text[i] == 'E')) {
        std::size_t j = i + 1;
        if (j < n && (text[j] == '+' || text[j] == '-')) ++j;
        bool expDigits = false;
        while (j < n && isSvgDigit(text[j])) {
            ++j;
            expDigits = true;
        }
        if (!expDigits) return false;
        i = j;
    }
    std::size_t start = rawStart;
    if (text[start] == '+') ++start;
    double value = 0.0;
    const auto result = std::from_chars(text.data() + start, text.data() + i, value);
    if (result.ec != std::errc{} || result.ptr != text.data() + i) return false;
    if (!std::isfinite(value)) return false;
    if (negative && value == 0.0) value = -0.0;
    out = value;
    pos = i;
    return true;
}

// Parses a whitespace/comma separated list of plain numbers. Requires at
// least `minCount` values and fails on trailing separators or garbage.
bool parseNumberList(std::string_view text, std::vector<double>& out, std::size_t minCount, std::string& err) {
    out.clear();
    std::size_t pos = 0;
    const std::size_t n = text.size();
    while (true) {
        while (pos < n && (isSvgSpace(text[pos]) || text[pos] == ',')) ++pos;
        if (pos >= n) break;
        double value = 0.0;
        if (!parseNumberAt(text, pos, value)) {
            err = "malformed number in list";
            return false;
        }
        out.push_back(value);
        if (out.size() > kGeometryPointCap * 2u) {
            err = "number list exceeds limit";
            return false;
        }
        if (pos < n && !isSvgSpace(text[pos]) && text[pos] != ',') {
            err = "invalid separator in number list";
            return false;
        }
    }
    if (out.size() < minCount) {
        err = "not enough numbers in list";
        return false;
    }
    return true;
}

bool parseLength(std::string_view raw, double reference, double& out, std::string& err) {
    const std::string_view text = trimView(raw);
    std::size_t pos = 0;
    double value = 0.0;
    if (!parseNumberAt(text, pos, value)) {
        err = "invalid length value";
        return false;
    }
    const std::string_view unit = trimView(text.substr(pos));
    double factor = 1.0;
    if (unit.empty() || unit == "px") {
        factor = 1.0;
    } else if (unit == "%") {
        factor = reference / 100.0;
    } else if (unit == "pt") {
        factor = 96.0 / 72.0;
    } else if (unit == "pc") {
        factor = 16.0;
    } else if (unit == "in") {
        factor = 96.0;
    } else if (unit == "cm") {
        factor = 96.0 / 2.54;
    } else if (unit == "mm") {
        factor = 96.0 / 25.4;
    } else if (unit == "em") {
        factor = 16.0;
    } else if (unit == "ex") {
        factor = 8.0;
    } else {
        err = "unsupported length unit";
        return false;
    }
    out = value * factor;
    if (!std::isfinite(out)) {
        err = "length out of range";
        return false;
    }
    return true;
}

// 2D affine matrix: x' = a*x + c*y + e, y' = b*x + d*y + f.
struct Matrix {
    double a = 1.0;
    double b = 0.0;
    double c = 0.0;
    double d = 1.0;
    double e = 0.0;
    double f = 0.0;
};

Matrix multiply(const Matrix& x, const Matrix& y) {
    Matrix r;
    r.a = x.a * y.a + x.c * y.b;
    r.b = x.b * y.a + x.d * y.b;
    r.c = x.a * y.c + x.c * y.d;
    r.d = x.b * y.c + x.d * y.d;
    r.e = x.a * y.e + x.c * y.f + x.e;
    r.f = x.b * y.e + x.d * y.f + x.f;
    return r;
}

Vec2 applyMatrix(const Matrix& m, double x, double y) {
    return Vec2{m.a * x + m.c * y + m.e, m.b * x + m.d * y + m.f};
}

Matrix translateMatrix(double tx, double ty) {
    return Matrix{1.0, 0.0, 0.0, 1.0, tx, ty};
}

Matrix scaleMatrix(double sx, double sy) {
    return Matrix{sx, 0.0, 0.0, sy, 0.0, 0.0};
}

Matrix rotateMatrix(double degrees) {
    const double rad = degrees * (MathCurve::kPi / 180.0);
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    return Matrix{c, s, -s, c, 0.0, 0.0};
}

bool parseTransform(std::string_view raw, Matrix& out, std::string& err) {
    Matrix result;
    const std::size_t n = raw.size();
    std::size_t pos = 0;
    while (true) {
        // SVG transform lists separate functions with whitespace and/or commas.
        while (pos < n && (isSvgSpace(raw[pos]) || raw[pos] == ',')) ++pos;
        if (pos >= n) break;
        const std::size_t nameStart = pos;
        while (pos < n && ((raw[pos] >= 'a' && raw[pos] <= 'z') || (raw[pos] >= 'A' && raw[pos] <= 'Z'))) ++pos;
        const std::string_view name = raw.substr(nameStart, pos - nameStart);
        if (name.empty()) {
            err = "malformed transform";
            return false;
        }
        while (pos < n && isSvgSpace(raw[pos])) ++pos;
        if (pos >= n || raw[pos] != '(') {
            err = "expected '(' in transform";
            return false;
        }
        ++pos;
        std::vector<double> args;
        while (true) {
            while (pos < n && (isSvgSpace(raw[pos]) || raw[pos] == ',')) ++pos;
            if (pos >= n) {
                err = "unterminated transform";
                return false;
            }
            if (raw[pos] == ')') {
                ++pos;
                break;
            }
            double value = 0.0;
            if (!parseNumberAt(raw, pos, value)) {
                err = "malformed transform argument";
                return false;
            }
            args.push_back(value);
            if (args.size() > 6u) {
                err = "too many transform arguments";
                return false;
            }
        }
        Matrix local;
        if (name == "translate") {
            if (args.size() == 1u) local = translateMatrix(args[0], 0.0);
            else if (args.size() == 2u) local = translateMatrix(args[0], args[1]);
            else { err = "translate expects 1 or 2 arguments"; return false; }
        } else if (name == "scale") {
            if (args.size() == 1u) local = scaleMatrix(args[0], args[0]);
            else if (args.size() == 2u) local = scaleMatrix(args[0], args[1]);
            else { err = "scale expects 1 or 2 arguments"; return false; }
        } else if (name == "rotate") {
            if (args.size() == 1u) {
                local = rotateMatrix(args[0]);
            } else if (args.size() == 3u) {
                local = multiply(multiply(translateMatrix(args[1], args[2]), rotateMatrix(args[0])),
                                 translateMatrix(-args[1], -args[2]));
            } else {
                err = "rotate expects 1 or 3 arguments";
                return false;
            }
        } else if (name == "matrix") {
            if (args.size() != 6u) { err = "matrix expects 6 arguments"; return false; }
            local = Matrix{args[0], args[1], args[2], args[3], args[4], args[5]};
        } else if (name == "skewX" || name == "skewY") {
            if (args.size() != 1u) { err = std::string(name) + " expects 1 argument"; return false; }
            const double tangent = std::tan(args[0] * (MathCurve::kPi / 180.0));
            if (!std::isfinite(tangent)) { err = "skew angle out of range"; return false; }
            local = name == "skewX" ? Matrix{1.0, 0.0, tangent, 1.0, 0.0, 0.0}
                                    : Matrix{1.0, tangent, 0.0, 1.0, 0.0, 0.0};
        } else {
            err = "unsupported transform function";
            return false;
        }
        result = multiply(result, local);
    }
    out = result;
    return true;
}

// Parses SVG path data restricted to M/L/H/V/Z (absolute and relative).
// Emits every vertex in local coordinates; subpaths are not reordered.
bool parsePathData(std::string_view d, std::vector<Vec2>& points, std::string& err) {
    points.clear();
    const std::size_t n = d.size();
    std::size_t pos = 0;
    char cmd = 0;
    double curX = 0.0, curY = 0.0;
    double startX = 0.0, startY = 0.0;
    bool hasCurrent = false;
    bool hasSubpath = false;
    auto push = [&](double x, double y) {
        if (points.size() < kGeometryPointCap) points.push_back(Vec2{x, y});
    };
    auto skipSep = [&]() {
        while (pos < n && (isSvgSpace(d[pos]) || d[pos] == ',')) ++pos;
    };
    while (true) {
        skipSep();
        if (pos >= n) break;
        const char c = d[pos];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            cmd = c;
            ++pos;
        } else if (cmd == 0 || cmd == 'Z' || cmd == 'z') {
            err = "unexpected path data";
            return false;
        }
        auto readNumber = [&](double& value) -> bool {
            skipSep();
            if (!parseNumberAt(d, pos, value)) {
                err = "malformed number in path";
                return false;
            }
            return true;
        };
        if (cmd == 'M' || cmd == 'm') {
            double x = 0.0, y = 0.0;
            if (!readNumber(x) || !readNumber(y)) return false;
            if (cmd == 'm') {
                if (!hasCurrent) { curX = 0.0; curY = 0.0; }
                x += curX;
                y += curY;
            }
            curX = x;
            curY = y;
            startX = x;
            startY = y;
            hasCurrent = true;
            hasSubpath = true;
            push(x, y);
            cmd = cmd == 'M' ? 'L' : 'l';
        } else if (cmd == 'L' || cmd == 'l') {
            if (!hasCurrent) { err = "path must start with M"; return false; }
            double x = 0.0, y = 0.0;
            if (!readNumber(x) || !readNumber(y)) return false;
            if (cmd == 'l') {
                x += curX;
                y += curY;
            }
            curX = x;
            curY = y;
            push(x, y);
        } else if (cmd == 'H' || cmd == 'h') {
            if (!hasCurrent) { err = "path must start with M"; return false; }
            double x = 0.0;
            if (!readNumber(x)) return false;
            curX = cmd == 'h' ? curX + x : x;
            push(curX, curY);
        } else if (cmd == 'V' || cmd == 'v') {
            if (!hasCurrent) { err = "path must start with M"; return false; }
            double y = 0.0;
            if (!readNumber(y)) return false;
            curY = cmd == 'v' ? curY + y : y;
            push(curX, curY);
        } else if (cmd == 'Z' || cmd == 'z') {
            if (!hasSubpath) { err = "path close without subpath"; return false; }
            if (curX != startX || curY != startY) push(startX, startY);
            curX = startX;
            curY = startY;
            cmd = 'Z'; // no implicit repetition after close
        } else {
            err = std::string("unsupported path command '") + cmd + "'";
            return false;
        }
    }
    if (!hasSubpath) {
        err = "path data is empty";
        return false;
    }
    return true;
}

void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// Decodes the five predefined XML entities plus numeric character references.
// Unknown named entities are rejected: nothing is ever resolved externally.
bool decodeEntities(std::string_view raw, std::string& out, std::string& err) {
    out.clear();
    out.reserve(raw.size());
    const std::size_t n = raw.size();
    for (std::size_t i = 0; i < n; ++i) {
        const char c = raw[i];
        if (c == '<') {
            err = "unescaped '<' in attribute value";
            return false;
        }
        if (c != '&') {
            out.push_back(c);
            continue;
        }
        const std::size_t semi = raw.find(';', i + 1);
        if (semi == std::string_view::npos || semi - i > 12u) {
            err = "malformed entity reference";
            return false;
        }
        const std::string_view name = raw.substr(i + 1, semi - i - 1);
        if (name == "amp") out.push_back('&');
        else if (name == "lt") out.push_back('<');
        else if (name == "gt") out.push_back('>');
        else if (name == "quot") out.push_back('"');
        else if (name == "apos") out.push_back('\'');
        else if (!name.empty() && name[0] == '#') {
            std::uint32_t cp = 0;
            bool ok = name.size() >= 2u;
            if (ok && (name[1] == 'x' || name[1] == 'X')) {
                ok = name.size() >= 3u && name.size() <= 9u;
                for (std::size_t k = 2; ok && k < name.size(); ++k) {
                    const char h = name[k];
                    if (h >= '0' && h <= '9') cp = cp * 16u + static_cast<std::uint32_t>(h - '0');
                    else if (h >= 'a' && h <= 'f') cp = cp * 16u + static_cast<std::uint32_t>(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') cp = cp * 16u + static_cast<std::uint32_t>(h - 'A' + 10);
                    else ok = false;
                }
            } else {
                ok = name.size() <= 8u;
                for (std::size_t k = 1; ok && k < name.size(); ++k) {
                    const char h = name[k];
                    if (h >= '0' && h <= '9') cp = cp * 10u + static_cast<std::uint32_t>(h - '0');
                    else ok = false;
                }
            }
            if (!ok || cp == 0u || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
                err = "invalid numeric character reference";
                return false;
            }
            appendUtf8(out, cp);
        } else {
            err = "unsupported entity reference";
            return false;
        }
        i = semi;
    }
    return true;
}

} // namespace

class SvgParser {
public:
    SvgParser(std::string_view svg, const SvgImportSettings& settings, SvgImportResult& out)
        : m_text(svg), m_settings(settings), m_out(out) {
        m_settings.maxObjects = std::clamp(settings.maxObjects, 0, kHardSvgObjects);
        m_settings.curveSegments = std::clamp(settings.curveSegments, 3, 1024);
        m_settings.startId = std::clamp(settings.startId, 0, 1000000000);
        if (!(m_settings.defaultWidth > 0.0) || !std::isfinite(m_settings.defaultWidth)) m_settings.defaultWidth = 300.0;
        if (!(m_settings.defaultHeight > 0.0) || !std::isfinite(m_settings.defaultHeight)) m_settings.defaultHeight = 150.0;
    }

    OperationResult run() {
        if (m_text.size() > kMaxSvgBytes) return OperationResult::failure("svg: input exceeds 8 MiB limit");
        const std::size_t n = m_text.size();
        while (m_pos < n) {
            const std::size_t lt = m_text.find('<', m_pos);
            if (lt == std::string_view::npos) break; // trailing character data is ignored
            m_pos = lt;
            if (startsWith("<!--")) {
                const std::size_t end = m_text.find("-->", m_pos + 4u);
                if (end == std::string_view::npos) return fail("unterminated comment", m_pos);
                m_pos = end + 3u;
                continue;
            }
            if (startsWith("<![CDATA[")) {
                const std::size_t end = m_text.find("]]>", m_pos + 9u);
                if (end == std::string_view::npos) return fail("unterminated CDATA section", m_pos);
                m_pos = end + 3u;
                continue;
            }
            if (startsWith("<?")) {
                const std::size_t end = m_text.find("?>", m_pos + 2u);
                if (end == std::string_view::npos) return fail("unterminated processing instruction", m_pos);
                m_pos = end + 2u;
                continue;
            }
            if (startsWith("<!")) return fail("DOCTYPE and entity declarations are not supported", m_pos);
            if (startsWith("</")) {
                const OperationResult status = handleClose();
                if (!status) return status;
                continue;
            }
            const OperationResult status = handleStart();
            if (!status) return status;
        }
        if (!m_seenRoot) return fail("missing <svg> root element", m_pos);
        if (!m_stack.empty()) return fail("unexpected end of input (unclosed element)", m_pos);
        if (!m_rootClosed) return fail("unexpected end of input (unclosed svg)", m_pos);
        return OperationResult::success();
    }

private:
    struct Attr {
        std::string name;
        std::string value;
    };

    struct Frame {
        std::string name;
        bool ignore = false;
        bool root = false;
        Matrix matrix;
    };

    std::string_view m_text;
    std::size_t m_pos = 0;
    SvgImportSettings m_settings;
    SvgImportResult& m_out;
    std::vector<Frame> m_stack;
    bool m_seenRoot = false;
    bool m_rootClosed = false;
    int m_elementCount = 0;

    bool startsWith(std::string_view prefix) const {
        return m_text.substr(m_pos, prefix.size()) == prefix;
    }

    OperationResult fail(const std::string& message, std::size_t at) const {
        return OperationResult::failure("svg: " + message + atByte(at));
    }

    void skipWhitespace() {
        while (m_pos < m_text.size() && isSvgSpace(m_text[m_pos])) ++m_pos;
    }

    static const std::string* findAttr(const std::vector<Attr>& attrs, std::string_view name) {
        for (const auto& attr : attrs) {
            if (attr.name == name) return &attr.value;
        }
        return nullptr;
    }

    bool lengthAttr(const std::vector<Attr>& attrs, std::string_view name, double reference, bool required,
                    double fallback, double& out, std::string& err) const {
        const std::string* raw = findAttr(attrs, name);
        if (!raw) {
            if (required) {
                err = "missing required attribute '" + std::string(name) + "'";
                return false;
            }
            out = fallback;
            return true;
        }
        if (!parseLength(*raw, reference, out, err)) {
            err = "invalid attribute '" + std::string(name) + "': " + err;
            return false;
        }
        return true;
    }

    bool localTransform(const std::vector<Attr>& attrs, const Matrix& parent, Matrix& out, std::string& err) const {
        out = parent;
        if (!m_settings.applyTransforms) return true;
        const std::string* raw = findAttr(attrs, "transform");
        if (!raw) return true;
        Matrix local;
        if (!parseTransform(*raw, local, err)) return false;
        out = multiply(parent, local);
        return true;
    }

    std::string localNameOf(std::string_view qname) const {
        const std::size_t colon = qname.rfind(':');
        if (colon == std::string_view::npos) return std::string(qname);
        return std::string(qname.substr(colon + 1u));
    }

    OperationResult handleStart() {
        const std::size_t tagStart = m_pos;
        ++m_pos; // consume '<'
        if (m_pos >= m_text.size() || !isNameStart(m_text[m_pos])) return fail("malformed tag name", m_pos);
        const std::size_t nameStart = m_pos;
        while (m_pos < m_text.size() && isNameChar(m_text[m_pos])) ++m_pos;
        const std::string qname(m_text.substr(nameStart, m_pos - nameStart));
        const std::string localName = localNameOf(qname);
        std::vector<Attr> attrs;
        bool selfClosing = false;
        while (true) {
            skipWhitespace();
            if (m_pos >= m_text.size()) return fail("unterminated start tag", tagStart);
            const char c = m_text[m_pos];
            if (c == '>') {
                ++m_pos;
                break;
            }
            if (c == '/') {
                if (m_pos + 1u < m_text.size() && m_text[m_pos + 1u] == '>') {
                    m_pos += 2u;
                    selfClosing = true;
                    break;
                }
                return fail("malformed self-closing tag", m_pos);
            }
            const std::size_t attrStart = m_pos;
            while (m_pos < m_text.size() && !isSvgSpace(m_text[m_pos]) && m_text[m_pos] != '=' && m_text[m_pos] != '>'
                   && m_text[m_pos] != '/' && m_text[m_pos] != '<') {
                ++m_pos;
            }
            if (m_pos == attrStart) return fail("malformed attribute", m_pos);
            const std::string attrName(m_text.substr(attrStart, m_pos - attrStart));
            if (!isNameStart(attrName[0])) return fail("malformed attribute name", attrStart);
            for (char ac : attrName) {
                if (!isNameChar(ac)) return fail("malformed attribute name", attrStart);
            }
            skipWhitespace();
            if (m_pos >= m_text.size() || m_text[m_pos] != '=') return fail("expected '=' after attribute name", m_pos);
            ++m_pos;
            skipWhitespace();
            if (m_pos >= m_text.size() || (m_text[m_pos] != '"' && m_text[m_pos] != '\'')) {
                return fail("expected quoted attribute value", m_pos);
            }
            const char quote = m_text[m_pos++];
            const std::size_t valueStart = m_pos;
            while (m_pos < m_text.size() && m_text[m_pos] != quote) ++m_pos;
            if (m_pos >= m_text.size()) return fail("unterminated attribute value", valueStart);
            const std::string_view rawValue = m_text.substr(valueStart, m_pos - valueStart);
            ++m_pos;
            std::string decoded;
            std::string entityErr;
            if (!decodeEntities(rawValue, decoded, entityErr)) return fail(entityErr, valueStart);
            attrs.push_back(Attr{attrName, std::move(decoded)});
            if (attrs.size() > 64u) return fail("too many attributes", attrStart);
        }
        ++m_elementCount;
        if (m_elementCount > kMaxSvgElements) return fail("element limit exceeded", tagStart);

        if (!m_seenRoot) {
            if (localName != "svg") return fail("root element must be <svg>", tagStart);
            std::string err;
            Matrix base;
            if (!initRoot(attrs, base, err)) return fail(err, tagStart);
            m_seenRoot = true;
            m_out.objects.clear();
            if (selfClosing) {
                m_rootClosed = true;
            } else {
                m_stack.push_back(Frame{"svg", false, true, base});
            }
            return OperationResult::success();
        }
        if (m_rootClosed) return fail("unexpected element after root", tagStart);
        if (m_stack.empty()) return fail("internal parser state error", tagStart);
        if (m_stack.size() >= static_cast<std::size_t>(kMaxSvgDepth)) return fail("element nesting too deep", tagStart);
        const Frame parent = m_stack.back();
        const bool parentIgnored = parent.ignore;
        const bool isContainer = localName == "g" || localName == "svg";
        const bool isShape = localName == "rect" || localName == "circle" || localName == "ellipse" || localName == "line"
            || localName == "polyline" || localName == "polygon" || localName == "path";

        if (parentIgnored) {
            if (!selfClosing) m_stack.push_back(Frame{localName, true, false, Matrix{}});
            return OperationResult::success();
        }
        if (isContainer) {
            Matrix childMatrix = parent.matrix;
            std::string err;
            if (!localTransform(attrs, parent.matrix, childMatrix, err)) return fail(err, tagStart);
            if (!selfClosing) m_stack.push_back(Frame{localName, false, false, childMatrix});
            return OperationResult::success();
        }
        if (isShape) {
            Matrix shapeMatrix = parent.matrix;
            std::string err;
            if (!localTransform(attrs, parent.matrix, shapeMatrix, err)) return fail(err, tagStart);
            const OperationResult status = emitShape(localName, attrs, shapeMatrix, tagStart);
            if (!status) return status;
            if (!selfClosing) m_stack.push_back(Frame{localName, true, false, Matrix{}});
            return OperationResult::success();
        }
        ++m_out.skippedElements;
        if (!selfClosing) m_stack.push_back(Frame{localName, true, false, Matrix{}});
        return OperationResult::success();
    }

    OperationResult handleClose() {
        const std::size_t closeStart = m_pos;
        m_pos += 2u; // consume "</"
        skipWhitespace();
        const std::size_t nameStart = m_pos;
        while (m_pos < m_text.size() && isNameChar(m_text[m_pos])) ++m_pos;
        if (m_pos == nameStart) return fail("malformed closing tag", closeStart);
        const std::string localName = localNameOf(m_text.substr(nameStart, m_pos - nameStart));
        skipWhitespace();
        if (m_pos >= m_text.size() || m_text[m_pos] != '>') return fail("malformed closing tag", closeStart);
        ++m_pos;
        if (m_stack.empty()) return fail("unexpected closing tag", closeStart);
        if (m_stack.back().name != localName) return fail("mismatched closing tag </" + localName + ">", closeStart);
        const bool wasRoot = m_stack.back().root;
        m_stack.pop_back();
        if (wasRoot) m_rootClosed = true;
        return OperationResult::success();
    }

    bool initRoot(const std::vector<Attr>& attrs, Matrix& base, std::string& err) {
        double vbX = 0.0, vbY = 0.0, vbW = 0.0, vbH = 0.0;
        const std::string* viewBox = findAttr(attrs, "viewBox");
        if (viewBox) {
            std::vector<double> nums;
            if (!parseNumberList(*viewBox, nums, 4u, err)) {
                err = "invalid viewBox: " + err;
                return false;
            }
            if (nums.size() != 4u) {
                err = "viewBox requires exactly 4 numbers";
                return false;
            }
            vbX = nums[0];
            vbY = nums[1];
            vbW = nums[2];
            vbH = nums[3];
            if (!(vbW > 0.0) || !(vbH > 0.0)) {
                err = "viewBox width and height must be positive";
                return false;
            }
        }
        double viewportW = 0.0, viewportH = 0.0;
        const std::string* widthAttr = findAttr(attrs, "width");
        const std::string* heightAttr = findAttr(attrs, "height");
        if (widthAttr) {
            if (!parseLength(*widthAttr, m_settings.defaultWidth, viewportW, err)) {
                err = "invalid svg width: " + err;
                return false;
            }
        } else {
            viewportW = viewBox ? vbW : m_settings.defaultWidth;
        }
        if (heightAttr) {
            if (!parseLength(*heightAttr, m_settings.defaultHeight, viewportH, err)) {
                err = "invalid svg height: " + err;
                return false;
            }
        } else {
            viewportH = viewBox ? vbH : m_settings.defaultHeight;
        }
        if (!(viewportW > 0.0) || !(viewportH > 0.0)) {
            err = "svg width and height must be positive";
            return false;
        }
        if (!viewBox) {
            vbX = 0.0;
            vbY = 0.0;
            vbW = viewportW;
            vbH = viewportH;
        }
        const double sx = viewportW / vbW;
        const double sy = viewportH / vbH;
        base = Matrix{sx, 0.0, 0.0, sy, -vbX * sx, -vbY * sy};
        m_out.viewportWidth = viewportW;
        m_out.viewportHeight = viewportH;
        m_out.viewBoxX = vbX;
        m_out.viewBoxY = vbY;
        m_out.viewBoxWidth = vbW;
        m_out.viewBoxHeight = vbH;
        return true;
    }

    bool emitVertex(double lx, double ly, const Matrix& matrix, int shapeKind, std::size_t tagAt, OperationResult& failure) {
        const Vec2 p = applyMatrix(matrix, lx, ly);
        if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
            failure = fail("coordinate overflow", tagAt);
            return false;
        }
        if (m_out.objects.size() >= static_cast<std::size_t>(m_settings.maxObjects)) {
            m_out.truncated = true;
            ++m_out.truncatedObjects;
            return true;
        }
        EditorObject object;
        object.id = m_settings.startId + static_cast<int>(m_out.objects.size());
        object.x = p.x;
        object.y = p.y;
        object.rotation = 0.0;
        object.scaleX = 1.0;
        object.scaleY = 1.0;
        object.layer = m_settings.layer;
        if (m_settings.startGroup > 0) object.groups.push_back(m_settings.startGroup);
        object.props["svgShape"] = static_cast<double>(shapeKind);
        m_out.objects.push_back(std::move(object));
        return true;
    }

    OperationResult emitShape(const std::string& name, const std::vector<Attr>& attrs, const Matrix& matrix,
                              std::size_t tagAt) {
        const double refX = m_out.viewportWidth;
        const double refY = m_out.viewportHeight;
        const double refDiag = std::sqrt((refX * refX + refY * refY) / 2.0);
        std::string err;
        OperationResult vertexFailure = OperationResult::success();
        auto emitAll = [&](const std::vector<Vec2>& local, int kind) -> OperationResult {
            for (const Vec2& point : local) {
                if (!emitVertex(point.x, point.y, matrix, kind, tagAt, vertexFailure)) return vertexFailure;
            }
            return OperationResult::success();
        };

        if (name == "rect") {
            double x = 0.0, y = 0.0, w = 0.0, h = 0.0;
            if (!lengthAttr(attrs, "x", refX, false, 0.0, x, err)
                || !lengthAttr(attrs, "y", refY, false, 0.0, y, err)
                || !lengthAttr(attrs, "width", refX, true, 0.0, w, err)
                || !lengthAttr(attrs, "height", refY, true, 0.0, h, err)) {
                return fail(err, tagAt);
            }
            if (!(w > 0.0) || !(h > 0.0)) return fail("rect width and height must be positive", tagAt);
            return emitAll({Vec2{x, y}, Vec2{x + w, y}, Vec2{x + w, y + h}, Vec2{x, y + h}}, SvgImport::kShapeRect);
        }
        if (name == "circle") {
            double cx = 0.0, cy = 0.0, r = 0.0;
            if (!lengthAttr(attrs, "cx", refX, false, 0.0, cx, err)
                || !lengthAttr(attrs, "cy", refY, false, 0.0, cy, err)
                || !lengthAttr(attrs, "r", refDiag, true, 0.0, r, err)) {
                return fail(err, tagAt);
            }
            if (!(r > 0.0)) return fail("circle radius must be positive", tagAt);
            const int n = m_settings.curveSegments;
            std::vector<Vec2> points;
            points.reserve(static_cast<std::size_t>(n));
            for (int i = 0; i < n; ++i) {
                points.push_back(MathCurve::ellipsePoint(Vec2{cx, cy}, r, r, 360.0 * static_cast<double>(i) / static_cast<double>(n)));
            }
            return emitAll(points, SvgImport::kShapeCircle);
        }
        if (name == "ellipse") {
            double cx = 0.0, cy = 0.0, rx = 0.0, ry = 0.0;
            if (!lengthAttr(attrs, "cx", refX, false, 0.0, cx, err)
                || !lengthAttr(attrs, "cy", refY, false, 0.0, cy, err)
                || !lengthAttr(attrs, "rx", refX, true, 0.0, rx, err)
                || !lengthAttr(attrs, "ry", refY, true, 0.0, ry, err)) {
                return fail(err, tagAt);
            }
            if (!(rx > 0.0) || !(ry > 0.0)) return fail("ellipse radii must be positive", tagAt);
            const int n = m_settings.curveSegments;
            std::vector<Vec2> points;
            points.reserve(static_cast<std::size_t>(n));
            for (int i = 0; i < n; ++i) {
                points.push_back(MathCurve::ellipsePoint(Vec2{cx, cy}, rx, ry, 360.0 * static_cast<double>(i) / static_cast<double>(n)));
            }
            return emitAll(points, SvgImport::kShapeEllipse);
        }
        if (name == "line") {
            double x1 = 0.0, y1 = 0.0, x2 = 0.0, y2 = 0.0;
            if (!lengthAttr(attrs, "x1", refX, false, 0.0, x1, err)
                || !lengthAttr(attrs, "y1", refY, false, 0.0, y1, err)
                || !lengthAttr(attrs, "x2", refX, false, 0.0, x2, err)
                || !lengthAttr(attrs, "y2", refY, false, 0.0, y2, err)) {
                return fail(err, tagAt);
            }
            return emitAll({Vec2{x1, y1}, Vec2{x2, y2}}, SvgImport::kShapeLine);
        }
        if (name == "polyline" || name == "polygon") {
            const std::string* raw = findAttr(attrs, "points");
            if (!raw) return fail(name + " requires 'points'", tagAt);
            std::vector<double> nums;
            if (!parseNumberList(*raw, nums, 2u, err)) return fail("invalid points: " + err, tagAt);
            if (nums.size() % 2u != 0u) return fail("points requires coordinate pairs", tagAt);
            std::vector<Vec2> points;
            points.reserve(nums.size() / 2u);
            for (std::size_t i = 0; i + 1u < nums.size(); i += 2u) points.push_back(Vec2{nums[i], nums[i + 1u]});
            return emitAll(points, name == "polygon" ? SvgImport::kShapePolygon : SvgImport::kShapePolyline);
        }
        if (name == "path") {
            const std::string* raw = findAttr(attrs, "d");
            if (!raw) return fail("path requires 'd'", tagAt);
            std::vector<Vec2> points;
            if (!parsePathData(*raw, points, err)) return fail("invalid path data: " + err, tagAt);
            return emitAll(points, SvgImport::kShapePath);
        }
        return OperationResult::success();
    }
};

OperationResult SvgImport::parse(std::string_view svg, const SvgImportSettings& settings, SvgImportResult& out) {
    SvgImportResult result;
    SvgParser parser(svg, settings, result);
    const OperationResult status = parser.run();
    if (!status) return status;
    out = std::move(result);
    return status;
}

OperationResult SvgImport::parse(std::string_view svg, SvgImportResult& out) {
    return parse(svg, SvgImportSettings{}, out);
}

std::vector<EditorObject> SvgImport::import(std::string_view svg, const SvgImportSettings& settings) {
    SvgImportResult result;
    if (!parse(svg, settings, result)) return {};
    return result.objects;
}

} // namespace pulse::editor
