#include "editor/EditorAnalysis.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <limits>
#include <queue>
#include <set>
#include <system_error>

#include "core/Json.hpp"

namespace pulse::editor {

// ===========================================================================
// GroupAnalyzer
// ===========================================================================

std::map<int, std::size_t> GroupAnalyzer::collectGroupReferences(const std::vector<EditorObject>& objects) {
    std::map<int, std::size_t> references;
    for (const auto& object : objects) {
        for (int group : object.groups) ++references[group];
    }
    return references;
}

GroupAnalyzer::Report GroupAnalyzer::analyze(const std::vector<EditorObject>& objects, const std::vector<int>& declaredGroups) {
    Report report;
    report.references = collectGroupReferences(objects);

    std::set<int> invalid;
    for (const auto& [group, count] : report.references) {
        (void)count;
        if (group <= 0) invalid.insert(group);
        else report.usedGroups.push_back(group);
    }
    report.invalidGroups.assign(invalid.begin(), invalid.end());

    std::set<int> declaredSet;
    std::set<int> duplicateDeclarations;
    for (int group : declaredGroups) {
        if (!declaredSet.insert(group).second) duplicateDeclarations.insert(group);
    }
    report.duplicateDeclarations.assign(duplicateDeclarations.begin(), duplicateDeclarations.end());

    std::set<int> duplicateGroups;
    for (const auto& object : objects) {
        std::set<int> seen;
        for (int group : object.groups) {
            if (!seen.insert(group).second) duplicateGroups.insert(group);
        }
    }
    report.duplicateGroups.assign(duplicateGroups.begin(), duplicateGroups.end());

    for (int group : declaredSet) {
        if (report.references.find(group) == report.references.end()) report.unusedGroups.push_back(group);
    }

    if (!declaredGroups.empty()) {
        for (int group : report.usedGroups) {
            if (declaredSet.find(group) == declaredSet.end()) report.missingGroups.push_back(group);
        }
    }

    std::set<int> conflicts;
    conflicts.insert(report.duplicateGroups.begin(), report.duplicateGroups.end());
    conflicts.insert(report.missingGroups.begin(), report.missingGroups.end());
    conflicts.insert(report.invalidGroups.begin(), report.invalidGroups.end());
    conflicts.insert(report.duplicateDeclarations.begin(), report.duplicateDeclarations.end());
    report.conflicts.assign(conflicts.begin(), conflicts.end());
    return report;
}

std::vector<int> GroupAnalyzer::unusedGroupIds(const std::vector<EditorObject>& objects, const std::vector<int>& declaredGroups) {
    return analyze(objects, declaredGroups).unusedGroups;
}

std::vector<int> GroupAnalyzer::conflictGroups(const std::vector<EditorObject>& objects, const std::vector<int>& declaredGroups) {
    return analyze(objects, declaredGroups).conflicts;
}

OperationResult GroupAnalyzer::remapGroupIds(const std::vector<EditorObject>& objects, const std::map<int, int>& mapping,
                                             std::vector<EditorObject>& out) {
    for (const auto& [from, to] : mapping) {
        if (from <= 0) return OperationResult::failure("group remap: source id must be positive");
        if (to <= 0) return OperationResult::failure("group remap: destination id must be positive");
    }
    std::vector<EditorObject> result;
    result.reserve(objects.size());
    for (const auto& source : objects) {
        EditorObject object = source;
        object.groups.clear();
        std::set<int> seen;
        for (int group : source.groups) {
            auto it = mapping.find(group);
            const int mapped = it == mapping.end() ? group : it->second;
            if (seen.insert(mapped).second) object.groups.push_back(mapped);
        }
        result.push_back(std::move(object));
    }
    out = std::move(result);
    return OperationResult::success();
}

OperationResult GroupAnalyzer::remapGroupIds(std::vector<EditorObject>& objects, const std::map<int, int>& mapping) {
    std::vector<EditorObject> result;
    const OperationResult status = remapGroupIds(objects, mapping, result);
    if (!status) return status;
    objects = std::move(result);
    return status;
}

// ===========================================================================
// TriggerGraph
// ===========================================================================

namespace {

std::string triggerError(const std::string& message) {
    return "trigger graph: " + message;
}

bool validateDescriptor(const TriggerDescriptor& descriptor, std::string& err) {
    if (descriptor.id <= 0) {
        err = "trigger id must be positive";
        return false;
    }
    if (descriptor.kind.size() > TriggerGraph::kMaxKindLength) {
        err = "trigger kind exceeds 64 bytes";
        return false;
    }
    if (descriptor.targetGroup < 0 || descriptor.targetId < 0 || descriptor.group < 0) {
        err = "trigger targets must be non-negative";
        return false;
    }
    return true;
}

void buildAdjacency(const std::vector<TriggerDescriptor>& nodes, const std::vector<std::pair<int, int>>& edges,
                    const std::map<int, std::size_t>& index, std::vector<std::vector<std::size_t>>& outgoing,
                    std::vector<std::vector<std::size_t>>& incoming) {
    const std::size_t n = nodes.size();
    outgoing.assign(n, {});
    incoming.assign(n, {});
    for (const auto& [fromId, toId] : edges) {
        auto fromIt = index.find(fromId);
        auto toIt = index.find(toId);
        if (fromIt == index.end() || toIt == index.end()) continue;
        outgoing[fromIt->second].push_back(toIt->second);
        incoming[toIt->second].push_back(fromIt->second);
    }
}

} // namespace

bool TriggerGraph::rebuildEdges() {
    m_edges.clear();
    if (m_nodes.size() < 2u) {
        // A single trigger can only form a self-edge through direct or group targeting.
        if (m_nodes.size() == 1u) {
            const auto& a = m_nodes[0];
            if ((a.targetId != 0 && a.targetId == a.id) || (a.targetGroup != 0 && a.group == a.targetGroup)) {
                m_edges.emplace_back(a.id, a.id);
            }
        }
        return true;
    }
    std::map<int, std::vector<std::size_t>> groupMembers;
    for (std::size_t i = 0; i < m_nodes.size(); ++i) {
        if (m_nodes[i].group != 0) groupMembers[m_nodes[i].group].push_back(i);
    }
    for (std::size_t i = 0; i < m_nodes.size(); ++i) {
        const TriggerDescriptor& a = m_nodes[i];
        bool hasDirect = false;
        if (a.targetId != 0) {
            auto it = m_index.find(a.targetId);
            if (it != m_index.end()) {
                m_edges.emplace_back(a.id, m_nodes[it->second].id);
                hasDirect = true;
            }
        }
        if (a.targetGroup != 0) {
            auto git = groupMembers.find(a.targetGroup);
            if (git != groupMembers.end()) {
                for (std::size_t j : git->second) {
                    const TriggerDescriptor& b = m_nodes[j];
                    if (hasDirect && b.id == a.targetId) continue;
                    m_edges.emplace_back(a.id, b.id);
                    if (m_edges.size() > kMaxEdges) return false;
                }
            }
        }
        if (m_edges.size() > kMaxEdges) return false;
    }
    return true;
}

OperationResult TriggerGraph::addTrigger(const TriggerDescriptor& descriptor) {
    std::string err;
    if (!validateDescriptor(descriptor, err)) return OperationResult::failure(triggerError(err));
    if (m_nodes.size() >= kMaxTriggers) return OperationResult::failure(triggerError("trigger limit exceeded"));
    if (m_index.find(descriptor.id) != m_index.end()) {
        return OperationResult::failure(triggerError("duplicate trigger id " + std::to_string(descriptor.id)));
    }
    m_nodes.push_back(descriptor);
    m_index[descriptor.id] = m_nodes.size() - 1u;
    if (!rebuildEdges()) {
        m_index.erase(descriptor.id);
        m_nodes.pop_back();
        rebuildEdges();
        return OperationResult::failure(triggerError("edge limit exceeded"));
    }
    return OperationResult::success();
}

OperationResult TriggerGraph::build(const std::vector<TriggerDescriptor>& triggers, TriggerGraph& out) {
    if (triggers.size() > kMaxTriggers) return OperationResult::failure(triggerError("trigger limit exceeded"));
    TriggerGraph graph;
    graph.m_nodes.reserve(triggers.size());
    for (const auto& descriptor : triggers) {
        std::string err;
        if (!validateDescriptor(descriptor, err)) {
            return OperationResult::failure(triggerError(err + " (id " + std::to_string(descriptor.id) + ")"));
        }
        if (graph.m_index.find(descriptor.id) != graph.m_index.end()) {
            return OperationResult::failure(triggerError("duplicate trigger id " + std::to_string(descriptor.id)));
        }
        graph.m_index[descriptor.id] = graph.m_nodes.size();
        graph.m_nodes.push_back(descriptor);
    }
    if (!graph.rebuildEdges()) return OperationResult::failure(triggerError("edge limit exceeded"));
    out = std::move(graph);
    return OperationResult::success();
}

bool TriggerGraph::contains(int id) const {
    return m_index.find(id) != m_index.end();
}

std::vector<int> TriggerGraph::adjacent(int id) const {
    std::vector<int> result;
    for (const auto& [fromId, toId] : m_edges) {
        if (fromId == id) result.push_back(toId);
    }
    return result;
}

std::vector<int> TriggerGraph::dependencies(int id) const {
    std::vector<int> result;
    for (const auto& [fromId, toId] : m_edges) {
        if (toId == id) result.push_back(fromId);
    }
    return result;
}

std::vector<int> TriggerGraph::topologicalOrder() const {
    const std::size_t n = m_nodes.size();
    if (n == 0) return {};
    std::vector<std::vector<std::size_t>> outgoing;
    std::vector<std::vector<std::size_t>> incoming;
    buildAdjacency(m_nodes, m_edges, m_index, outgoing, incoming);
    std::vector<std::size_t> indegree(n, 0);
    for (std::size_t i = 0; i < n; ++i) indegree[i] = incoming[i].size();
    std::priority_queue<std::size_t, std::vector<std::size_t>, std::greater<std::size_t>> ready;
    for (std::size_t i = 0; i < n; ++i) {
        if (indegree[i] == 0) ready.push(i);
    }
    std::vector<int> order;
    order.reserve(n);
    while (!ready.empty()) {
        const std::size_t current = ready.top();
        ready.pop();
        order.push_back(m_nodes[current].id);
        for (std::size_t next : outgoing[current]) {
            if (--indegree[next] == 0) ready.push(next);
        }
    }
    if (order.size() != n) return {};
    return order;
}

bool TriggerGraph::hasCycle() const {
    const std::size_t n = m_nodes.size();
    if (n == 0) return false;
    return topologicalOrder().size() != n;
}

std::vector<int> TriggerGraph::findCycle() const {
    const std::size_t n = m_nodes.size();
    if (n == 0) return {};
    std::vector<std::vector<std::size_t>> outgoing;
    std::vector<std::vector<std::size_t>> incoming;
    buildAdjacency(m_nodes, m_edges, m_index, outgoing, incoming);
    // 0 = unvisited, 1 = on stack, 2 = finished.
    std::vector<int> color(n, 0);
    std::vector<std::size_t> stack;
    std::vector<int> cycle;
    std::function<bool(std::size_t)> dfs = [&](std::size_t u) -> bool {
        color[u] = 1;
        stack.push_back(u);
        for (std::size_t v : outgoing[u]) {
            if (color[v] == 1) {
                auto it = std::find(stack.begin(), stack.end(), v);
                for (; it != stack.end(); ++it) cycle.push_back(m_nodes[*it].id);
                return true;
            }
            if (color[v] == 0 && dfs(v)) return true;
        }
        stack.pop_back();
        color[u] = 2;
        return false;
    };
    for (std::size_t i = 0; i < n; ++i) {
        if (color[i] == 0 && dfs(i)) return cycle;
    }
    return {};
}

std::vector<int> TriggerGraph::unusedTriggers() const {
    const std::size_t n = m_nodes.size();
    if (n == 0) return {};
    std::vector<std::vector<std::size_t>> outgoing;
    std::vector<std::vector<std::size_t>> incoming;
    buildAdjacency(m_nodes, m_edges, m_index, outgoing, incoming);
    std::vector<std::uint8_t> reachable(n, 0);
    std::vector<std::size_t> queue;
    for (std::size_t i = 0; i < n; ++i) {
        if (incoming[i].empty()) {
            reachable[i] = 1;
            queue.push_back(i);
        }
    }
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const std::size_t u = queue[head];
        for (std::size_t v : outgoing[u]) {
            if (!reachable[v]) {
                reachable[v] = 1;
                queue.push_back(v);
            }
        }
    }
    std::vector<int> result;
    for (std::size_t i = 0; i < n; ++i) {
        if (!reachable[i]) result.push_back(m_nodes[i].id);
    }
    return result;
}

std::vector<int> TriggerGraph::isolatedTriggers() const {
    std::vector<int> result;
    for (const auto& node : m_nodes) {
        bool hasEdge = false;
        for (const auto& [fromId, toId] : m_edges) {
            if (fromId == node.id || toId == node.id) {
                hasEdge = true;
                break;
            }
        }
        if (!hasEdge) result.push_back(node.id);
    }
    return result;
}

// ===========================================================================
// BackupManager
// ===========================================================================

namespace {

constexpr std::size_t kMaxManifestBytes = 64u * 1024u;
constexpr const char* kManifestName = "manifest.json";
constexpr const char* kContentName = "content.bin";

std::uint32_t rotr32(std::uint32_t value, unsigned bits) {
    return (value >> bits) | (value << (32u - bits));
}

void sha256Transform(std::uint32_t state[8], const std::uint8_t block[64]) {
    static constexpr std::uint32_t kRound[64] = {
        0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
        0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
        0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
        0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
        0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
        0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
        0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
        0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
    };
    std::uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = (static_cast<std::uint32_t>(block[i * 4]) << 24)
             | (static_cast<std::uint32_t>(block[i * 4 + 1]) << 16)
             | (static_cast<std::uint32_t>(block[i * 4 + 2]) << 8)
             | static_cast<std::uint32_t>(block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        const std::uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    std::uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    std::uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; ++i) {
        const std::uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        const std::uint32_t ch = (e & f) ^ (~e & g);
        const std::uint32_t temp1 = h + s1 + ch + kRound[i] + w[i];
        const std::uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t temp2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

bool isAsciiAlnum(unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

std::string slugify(std::string_view label) {
    std::string out;
    bool lastDash = false;
    for (unsigned char c : label) {
        if (out.size() >= 32u) break;
        if (isAsciiAlnum(c)) {
            out.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
            lastDash = false;
        } else if (!out.empty() && !lastDash) {
            out.push_back('-');
            lastDash = true;
        }
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.empty()) out = "backup";
    return out;
}

struct Timestamps {
    std::string idStamp;
    std::string iso;
};

long long nowEpochMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

Timestamps timestampsFromMs(long long msSince) {
    long long secondsCount = msSince / 1000;
    int millis = static_cast<int>(msSince % 1000);
    if (millis < 0) {
        millis += 1000;
        --secondsCount;
    }
    const std::time_t seconds = static_cast<std::time_t>(secondsCount);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &seconds);
#else
    gmtime_r(&seconds, &tm);
#endif
    char datePart[16];
    char timePart[16];
    char isoDate[32];
    char isoTime[16];
    std::snprintf(datePart, sizeof(datePart), "%04d%02d%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    std::snprintf(timePart, sizeof(timePart), "%02d%02d%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
    std::snprintf(isoDate, sizeof(isoDate), "%04d-%02d-%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
    std::snprintf(isoTime, sizeof(isoTime), "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
    char millisPart[8];
    std::snprintf(millisPart, sizeof(millisPart), "%03d", millis);
    Timestamps stamps;
    stamps.idStamp = std::string(datePart) + "-" + timePart + "-" + millisPart;
    stamps.iso = std::string(isoDate) + "T" + isoTime + "." + millisPart + "Z";
    return stamps;
}

bool writeBytes(const std::filesystem::path& path, std::string_view content, std::string& err) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        err = "cannot open file for writing";
        return false;
    }
    if (!content.empty()) out.write(content.data(), static_cast<std::streamsize>(content.size()));
    out.flush();
    if (!out.good()) {
        err = "write failed";
        return false;
    }
    out.close();
    if (out.fail()) {
        err = "close failed";
        return false;
    }
    return true;
}

bool readBytes(const std::filesystem::path& path, std::size_t maxBytes, std::string& out, std::string& err) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
        err = "file does not exist";
        return false;
    }
    const std::uintmax_t size = std::filesystem::file_size(path, ec);
    if (ec) {
        err = "cannot stat file";
        return false;
    }
    if (size > maxBytes) {
        err = "file exceeds size limit";
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = "cannot open file for reading";
        return false;
    }
    out.assign(static_cast<std::size_t>(size), '\0');
    if (size > 0) {
        in.read(out.data(), static_cast<std::streamsize>(size));
        if (!in.good() || static_cast<std::uintmax_t>(in.gcount()) != static_cast<std::uintmax_t>(size)) {
            err = "read failed";
            return false;
        }
    }
    return true;
}

bool isValidBackupId(std::string_view id) {
    if (id.empty() || id.size() > 128u || id == "." || id == "..") return false;
    if (id.find("..") != std::string_view::npos) return false;
    for (unsigned char c : id) {
        if (!isAsciiAlnum(c) && c != '-' && c != '_' && c != '.') return false;
    }
    return true;
}

bool isSimpleFileName(std::string_view name) {
    if (name.empty() || name.size() > 64u || name == "." || name == "..") return false;
    for (char c : name) {
        if (c == '/' || c == '\\' || c == ':') return false;
    }
    return true;
}

bool isHex64(std::string_view text) {
    if (text.size() != 64u) return false;
    for (char c : text) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

bool manifestInteger(const json::Value& value, long long& out) {
    if (!value.isNumber()) return false;
    const double number = value.asNumber();
    if (!std::isfinite(number) || std::floor(number) != number) return false;
    if (number < -9.0e15 || number > 9.0e15) return false;
    out = static_cast<long long>(number);
    return true;
}

bool readManifest(const std::filesystem::path& dir, BackupEntry& entry, std::string& err) {
    std::string text;
    if (!readBytes(dir / kManifestName, kMaxManifestBytes, text, err)) return false;
    const json::ParseResult parsed = json::parse(text);
    if (!parsed) {
        err = "manifest parse error";
        return false;
    }
    const json::Value& root = *parsed.value;
    if (!root.isObject()) {
        err = "manifest is not an object";
        return false;
    }
    long long formatVersion = 0;
    if (!manifestInteger(root.at("formatVersion"), formatVersion) || formatVersion != 1) {
        err = "unsupported manifest version";
        return false;
    }
    const std::string dirName = dir.filename().string();
    if (!root.at("id").isString() || root.at("id").asString() != dirName || !isValidBackupId(root.at("id").asString())) {
        err = "manifest id mismatch";
        return false;
    }
    if (!root.at("label").isString() || root.at("label").asString().size() > 1024u) {
        err = "manifest label invalid";
        return false;
    }
    if (!root.at("createdUtc").isString() || root.at("createdUtc").asString().size() > 64u) {
        err = "manifest timestamp invalid";
        return false;
    }
    if (!root.at("contentFile").isString() || !isSimpleFileName(root.at("contentFile").asString())) {
        err = "manifest content file invalid";
        return false;
    }
    long long sizeBytes = 0;
    long long lineCount = 0;
    if (!manifestInteger(root.at("sizeBytes"), sizeBytes) || sizeBytes < 0
        || static_cast<std::uint64_t>(sizeBytes) > BackupManager::kMaxContentBytes) {
        err = "manifest size invalid";
        return false;
    }
    if (!manifestInteger(root.at("lineCount"), lineCount) || lineCount < 0) {
        err = "manifest line count invalid";
        return false;
    }
    if (!root.at("sha256").isString() || !isHex64(root.at("sha256").asString())) {
        err = "manifest hash invalid";
        return false;
    }
    BackupEntry result;
    result.id = root.at("id").asString();
    result.label = root.at("label").asString();
    result.createdUtc = root.at("createdUtc").asString();
    result.contentFile = root.at("contentFile").asString();
    result.sizeBytes = static_cast<std::uint64_t>(sizeBytes);
    result.lineCount = static_cast<std::size_t>(lineCount);
    result.sha256 = root.at("sha256").asString();
    entry = std::move(result);
    return true;
}

} // namespace

std::string BackupManager::sha256Hex(std::string_view data) {
    std::uint32_t state[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                              0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    const std::size_t fullBlocks = data.size() / 64u;
    for (std::size_t i = 0; i < fullBlocks; ++i) {
        sha256Transform(state, reinterpret_cast<const std::uint8_t*>(data.data() + i * 64u));
    }
    const std::size_t remainder = data.size() % 64u;
    std::uint8_t tail[128] = {};
    if (remainder > 0) std::memcpy(tail, data.data() + fullBlocks * 64u, remainder);
    tail[remainder] = 0x80u;
    const std::size_t tailSize = (remainder + 1u + 8u <= 64u) ? 64u : 128u;
    const std::uint64_t bitLength = static_cast<std::uint64_t>(data.size()) * 8u;
    for (int i = 0; i < 8; ++i) tail[tailSize - 1u - static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(bitLength >> (8 * i));
    sha256Transform(state, tail);
    if (tailSize == 128u) sha256Transform(state, tail + 64);
    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(64);
    for (std::uint32_t word : state) {
        for (int shift = 28; shift >= 0; shift -= 4) hex.push_back(kHex[(word >> shift) & 0xFu]);
    }
    return hex;
}

std::size_t BackupManager::countLines(std::string_view data) {
    if (data.empty()) return 0;
    std::size_t lines = 0;
    for (char c : data) {
        if (c == '\n') ++lines;
    }
    if (data.back() != '\n') ++lines;
    return lines;
}

BackupComparison BackupManager::compare(std::string_view before, std::string_view after) {
    BackupComparison result;
    result.sizeBefore = before.size();
    result.sizeAfter = after.size();
    result.hashBefore = sha256Hex(before);
    result.hashAfter = sha256Hex(after);
    result.hashEqual = result.hashBefore == result.hashAfter;
    result.identical = result.hashEqual && result.sizeBefore == result.sizeAfter;
    result.linesBefore = countLines(before);
    result.linesAfter = countLines(after);
    result.lineDelta = static_cast<long long>(result.linesAfter) - static_cast<long long>(result.linesBefore);
    return result;
}

BackupManager::BackupManager(std::filesystem::path rootDirectory) : m_root(std::move(rootDirectory)) {}

OperationResult BackupManager::createBackup(std::string_view label, std::string_view content, BackupEntry* created) {
    if (content.size() > kMaxContentBytes) return OperationResult::failure("backup: content exceeds 256 MiB limit");
    if (m_root.empty()) return OperationResult::failure("backup: root directory is empty");
    std::error_code ec;
    if (std::filesystem::exists(m_root, ec) && !std::filesystem::is_directory(m_root, ec)) {
        return OperationResult::failure("backup: root path is not a directory");
    }
    std::filesystem::create_directories(m_root, ec);
    if (ec) return OperationResult::failure("backup: cannot create root directory: " + ec.message());

    const std::string storedLabel(label.substr(0, std::min<std::size_t>(label.size(), 128u)));

    // IDs begin with a sortable UTC timestamp. Bump the millisecond until it is
    // strictly greater than every existing snapshot timestamp so lexicographic
    // id order always equals creation order, even for rapid same-ms snapshots
    // with different labels or a clock that moved backwards.
    std::string maxExistingStamp;
    {
        std::error_code iterEc;
        for (std::filesystem::directory_iterator it(m_root, iterEc), end; !iterEc && it != end; it.increment(iterEc)) {
            std::error_code entryEc;
            if (!it->is_directory(entryEc)) continue;
            const std::string name = it->path().filename().string();
            if (name.size() < 19u || name[8] != '-' || name[15] != '-') continue;
            bool digitsOk = true;
            for (std::size_t i = 0; i < 19u; ++i) {
                if (i == 8u || i == 15u) continue;
                if (!std::isdigit(static_cast<unsigned char>(name[i]))) { digitsOk = false; break; }
            }
            if (!digitsOk) continue;
            maxExistingStamp = std::max(maxExistingStamp, name.substr(0, 19u));
        }
    }
    long long stampMs = nowEpochMs();
    Timestamps stamps = timestampsFromMs(stampMs);
    for (int tries = 0; tries < 100000 && !maxExistingStamp.empty() && stamps.idStamp <= maxExistingStamp; ++tries) {
        ++stampMs;
        stamps = timestampsFromMs(stampMs);
    }
    const std::string base = stamps.idStamp + "-" + slugify(storedLabel);
    std::string id;
    for (int attempt = 0; attempt < 1000; ++attempt) {
        std::string candidate = base;
        if (attempt > 0) {
            char suffix[16];
            std::snprintf(suffix, sizeof(suffix), "-b%03d", attempt + 1);
            candidate += suffix;
        }
        if (!std::filesystem::exists(m_root / candidate, ec)) {
            id = candidate;
            break;
        }
    }
    if (id.empty()) return OperationResult::failure("backup: cannot allocate unique backup id");

    BackupEntry entry;
    entry.id = id;
    entry.label = storedLabel;
    entry.contentFile = kContentName;
    entry.createdUtc = stamps.iso;
    entry.sizeBytes = content.size();
    entry.sha256 = sha256Hex(content);
    entry.lineCount = countLines(content);

    json::Value manifest = json::Value::object();
    manifest["formatVersion"] = json::Value(1);
    manifest["id"] = json::Value(entry.id);
    manifest["label"] = json::Value(entry.label);
    manifest["createdUtc"] = json::Value(entry.createdUtc);
    manifest["contentFile"] = json::Value(entry.contentFile);
    manifest["sizeBytes"] = json::Value(static_cast<std::int64_t>(entry.sizeBytes));
    manifest["sha256"] = json::Value(entry.sha256);
    manifest["lineCount"] = json::Value(static_cast<std::int64_t>(entry.lineCount));

    const std::filesystem::path tmpDir = m_root / (id + ".tmp");
    const std::filesystem::path finalDir = m_root / id;
    std::error_code cleanupEc;
    std::filesystem::remove_all(tmpDir, cleanupEc);
    std::filesystem::create_directories(tmpDir, ec);
    if (ec) return OperationResult::failure("backup: cannot create snapshot directory: " + ec.message());
    std::string err;
    bool ok = writeBytes(tmpDir / kContentName, content, err);
    if (ok) ok = writeBytes(tmpDir / kManifestName, manifest.dump(2) + "\n", err);
    if (!ok) {
        std::filesystem::remove_all(tmpDir, cleanupEc);
        return OperationResult::failure("backup: " + err);
    }
    std::filesystem::rename(tmpDir, finalDir, ec);
    if (ec) {
        const std::string message = ec.message();
        std::filesystem::remove_all(tmpDir, cleanupEc);
        return OperationResult::failure("backup: cannot finalize snapshot: " + message);
    }
    if (created) *created = entry;
    return OperationResult::success("backup created: " + id);
}

OperationResult BackupManager::createBackup(std::string_view label, const std::vector<std::uint8_t>& bytes, BackupEntry* created) {
    const std::string_view view = bytes.empty() ? std::string_view{}
                                                : std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return createBackup(label, view, created);
}

OperationResult BackupManager::listBackups(std::vector<BackupEntry>& out) const {
    out.clear();
    if (m_root.empty()) return OperationResult::failure("backup: root directory is empty");
    std::error_code ec;
    if (!std::filesystem::exists(m_root, ec)) return OperationResult::success();
    if (!std::filesystem::is_directory(m_root, ec)) return OperationResult::failure("backup: root path is not a directory");
    std::filesystem::directory_iterator it(m_root, ec);
    if (ec) return OperationResult::failure("backup: cannot iterate root: " + ec.message());
    std::vector<BackupEntry> entries;
    for (const auto& item : it) {
        std::error_code dirEc;
        if (!item.is_directory(dirEc)) continue;
        BackupEntry parsed;
        std::string err;
        if (readManifest(item.path(), parsed, err)) entries.push_back(std::move(parsed));
    }
    std::sort(entries.begin(), entries.end(), [](const BackupEntry& a, const BackupEntry& b) { return a.id < b.id; });
    out = std::move(entries);
    return OperationResult::success();
}

OperationResult BackupManager::readBackup(std::string_view id, std::string& contentOut) const {
    if (!isValidBackupId(id)) return OperationResult::failure("backup: invalid backup id");
    const std::filesystem::path dir = m_root / std::string(id);
    BackupEntry entry;
    std::string err;
    if (!readManifest(dir, entry, err)) return OperationResult::failure("backup: " + err);
    std::string content;
    if (!readBytes(dir / entry.contentFile, kMaxContentBytes, content, err)) return OperationResult::failure("backup: " + err);
    if (content.size() != entry.sizeBytes) return OperationResult::failure("backup: integrity check failed (size mismatch)");
    if (sha256Hex(content) != entry.sha256) return OperationResult::failure("backup: integrity check failed (hash mismatch)");
    contentOut = std::move(content);
    return OperationResult::success();
}

OperationResult BackupManager::restoreBackup(std::string_view id, const std::filesystem::path& targetPath,
                                             std::string* safetyBackupId) {
    if (safetyBackupId) safetyBackupId->clear();
    if (targetPath.empty()) return OperationResult::failure("backup: target path is empty");
    std::string content;
    const OperationResult read = readBackup(id, content);
    if (!read) return read;
    std::error_code ec;
    if (std::filesystem::exists(targetPath, ec) && std::filesystem::is_directory(targetPath, ec)) {
        return OperationResult::failure("backup: target path is a directory");
    }
    std::string previous;
    std::string safetyId;
    bool hadPrevious = false;
    if (std::filesystem::exists(targetPath, ec)) {
        if (!std::filesystem::is_regular_file(targetPath, ec)) {
            return OperationResult::failure("backup: target is not a regular file");
        }
        std::string err;
        if (!readBytes(targetPath, kMaxContentBytes, previous, err)) {
            return OperationResult::failure("backup: cannot read current target for safety backup: " + err);
        }
        BackupEntry safety;
        const OperationResult made = createBackup("pre-restore", previous, &safety);
        if (!made) return OperationResult::failure("backup: safety backup failed, restore aborted: " + made.message);
        safetyId = safety.id;
        hadPrevious = true;
    }
    const std::filesystem::path parent = targetPath.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) return OperationResult::failure("backup: cannot create target directory: " + ec.message());
    }
    std::filesystem::path tmp = targetPath;
    tmp += ".restore.tmp";
    std::string err;
    if (!writeBytes(tmp, content, err)) return OperationResult::failure("backup: " + err);
    if (std::filesystem::exists(targetPath, ec)) {
        std::filesystem::remove(targetPath, ec);
        if (ec) {
            std::error_code cleanup;
            std::filesystem::remove(tmp, cleanup);
            return OperationResult::failure("backup: cannot replace target: " + ec.message());
        }
    }
    std::filesystem::rename(tmp, targetPath, ec);
    if (ec) {
        const std::string message = ec.message();
        std::error_code cleanup;
        std::filesystem::remove(tmp, cleanup);
        if (hadPrevious) {
            std::string rollbackErr;
            writeBytes(targetPath, previous, rollbackErr);
        }
        return OperationResult::failure("backup: cannot finalize restore: " + message);
    }
    if (safetyBackupId) *safetyBackupId = safetyId;
    return OperationResult::success("backup restored: " + std::string(id));
}

OperationResult BackupManager::pruneOlderThan(std::size_t keepNewest, std::vector<std::string>* removed) {
    if (removed) removed->clear();
    std::vector<BackupEntry> backups;
    const OperationResult listed = listBackups(backups);
    if (!listed) return listed;
    if (backups.size() <= keepNewest) return OperationResult::success("backup: nothing to prune");
    const std::size_t removeCount = backups.size() - keepNewest;
    std::vector<std::string> failures;
    for (std::size_t i = 0; i < removeCount; ++i) {
        const std::filesystem::path dir = m_root / backups[i].id;
        std::error_code ec;
        if (!std::filesystem::exists(dir / kManifestName, ec)) {
            failures.push_back(backups[i].id + ": manifest missing");
            continue;
        }
        const std::uintmax_t count = std::filesystem::remove_all(dir, ec);
        if (ec || count == 0) {
            failures.push_back(backups[i].id + ": " + (ec ? ec.message() : std::string("not removed")));
            continue;
        }
        if (removed) removed->push_back(backups[i].id);
    }
    if (!failures.empty()) return OperationResult::failure("backup: prune incomplete (" + failures.front() + ")");
    return OperationResult::success("backup: pruned " + std::to_string(removeCount) + " snapshot(s)");
}

OperationResult BackupManager::compareBackups(std::string_view beforeId, std::string_view afterId, BackupComparison& out) const {
    std::string before;
    std::string after;
    const OperationResult first = readBackup(beforeId, before);
    if (!first) return first;
    const OperationResult second = readBackup(afterId, after);
    if (!second) return second;
    out = compare(before, after);
    return OperationResult::success();
}

} // namespace pulse::editor
