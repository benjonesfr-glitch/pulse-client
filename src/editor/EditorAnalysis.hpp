#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/Types.hpp"
#include "editor/Creator.hpp"

namespace pulse::editor {

// ---------------------------------------------------------------------------
// GroupAnalyzer — group reference audit and safe remapping
// ---------------------------------------------------------------------------

class GroupAnalyzer {
public:
    struct Report {
        std::map<int, std::size_t> references; // group id -> total occurrences across objects
        std::vector<int> usedGroups; // sorted unique valid ids referenced by objects
        std::vector<int> unusedGroups; // declared ids never referenced (sorted)
        std::vector<int> duplicateGroups; // ids listed more than once on the same object
        std::vector<int> duplicateDeclarations; // ids repeated in the declared list
        std::vector<int> missingGroups; // referenced ids absent from a non-empty declared list
        std::vector<int> invalidGroups; // referenced ids <= 0
        std::vector<int> conflicts; // sorted union of duplicate/missing/invalid conflicts
    };

    // `declaredGroups` is the set of group ids the level defines. When it is
    // empty, missing-group detection is skipped (nothing is declared) and
    // unused-group detection returns empty.
    static Report analyze(const std::vector<EditorObject>& objects, const std::vector<int>& declaredGroups = {});
    static std::map<int, std::size_t> collectGroupReferences(const std::vector<EditorObject>& objects);
    static std::vector<int> unusedGroupIds(const std::vector<EditorObject>& objects, const std::vector<int>& declaredGroups);
    static std::vector<int> conflictGroups(const std::vector<EditorObject>& objects, const std::vector<int>& declaredGroups);

    // Replaces every group id found in `mapping`, preserving all ids not in the
    // mapping and the order of first occurrence. A remap that collapses two
    // ids on the same object deduplicates them. Keys and values must be > 0;
    // an invalid mapping fails without modifying the objects.
    static OperationResult remapGroupIds(std::vector<EditorObject>& objects, const std::map<int, int>& mapping);
    static OperationResult remapGroupIds(const std::vector<EditorObject>& objects, const std::map<int, int>& mapping,
                                         std::vector<EditorObject>& out);
};

// ---------------------------------------------------------------------------
// TriggerGraph — trigger dependency graph over simple descriptors
// ---------------------------------------------------------------------------

// A trigger targets a group (`targetGroup`) and/or a specific trigger
// (`targetId`). `group` is optional and names the group this trigger itself
// belongs to, enabling group-level edges. Edge A -> B exists when:
//   * A.targetId == B.id (direct trigger target), or
//   * A.targetGroup != 0 and B.group == A.targetGroup (A activates B's group).
// Edge direction is "A depends on B / A triggers B": A precedes B in the
// topological order.
struct TriggerDescriptor {
    int id = 0;
    std::string kind;
    int targetGroup = 0;
    int targetId = 0;
    int group = 0;

    bool operator==(const TriggerDescriptor& other) const = default;
};

class TriggerGraph {
public:
    static constexpr std::size_t kMaxTriggers = 4096;
    static constexpr std::size_t kMaxKindLength = 64;
    static constexpr std::size_t kMaxEdges = 1000000;

    // Appends a trigger and rebuilds edges. Fails on duplicate/non-positive
    // id, negative targets, over-long kind or when the edge cap is exceeded.
    OperationResult addTrigger(const TriggerDescriptor& descriptor);

    // Builds a complete graph in one pass (O(n + edges)).
    static OperationResult build(const std::vector<TriggerDescriptor>& triggers, TriggerGraph& out);

    const std::vector<TriggerDescriptor>& nodes() const { return m_nodes; }
    const std::vector<std::pair<int, int>>& edges() const { return m_edges; }
    std::size_t nodeCount() const { return m_nodes.size(); }
    std::size_t edgeCount() const { return m_edges.size(); }
    bool contains(int id) const;

    // Outgoing neighbours (ids this trigger targets), in input order.
    std::vector<int> adjacent(int id) const;
    // Incoming neighbours (ids that target this trigger), in input order.
    std::vector<int> dependencies(int id) const;

    bool hasCycle() const;
    // Returns one cycle as a list of node ids (empty when acyclic).
    std::vector<int> findCycle() const;
    // Kahn's algorithm with input-order tie-breaking. Empty when cyclic
    // (or when the graph has no nodes).
    std::vector<int> topologicalOrder() const;

    // Triggers with no dependency path from any root (in-degree 0). For a
    // DAG this is exactly the isolated nodes; it also catches closed cycles
    // that nothing can activate.
    std::vector<int> unusedTriggers() const;
    // Nodes with zero in-degree and zero out-degree.
    std::vector<int> isolatedTriggers() const;

private:
    std::vector<TriggerDescriptor> m_nodes;
    std::vector<std::pair<int, int>> m_edges;
    std::map<int, std::size_t> m_index;

    bool rebuildEdges();
};

// ---------------------------------------------------------------------------
// BackupManager — pure std::filesystem snapshot store
// ---------------------------------------------------------------------------

struct BackupEntry {
    std::string id;
    std::string label;
    std::string contentFile;
    std::string createdUtc;
    std::uint64_t sizeBytes = 0;
    std::string sha256;
    std::size_t lineCount = 0;

    bool operator==(const BackupEntry& other) const = default;
};

struct BackupComparison {
    bool identical = true;
    bool hashEqual = true;
    std::uint64_t sizeBefore = 0;
    std::uint64_t sizeAfter = 0;
    std::size_t linesBefore = 0;
    std::size_t linesAfter = 0;
    long long lineDelta = 0;
    std::string hashBefore;
    std::string hashAfter;

    bool operator==(const BackupComparison& other) const = default;
};

// Snapshot layout: <root>/<id>/manifest.json + <root>/<id>/content.bin.
// Snapshots are immutable: no operation edits an existing backup. restore
// creates a fresh "pre-restore" safety snapshot before touching the target.
class BackupManager {
public:
    static constexpr std::size_t kMaxContentBytes = 256ull * 1024ull * 1024ull;

    explicit BackupManager(std::filesystem::path rootDirectory);

    const std::filesystem::path& root() const { return m_root; }

    OperationResult createBackup(std::string_view label, std::string_view content, BackupEntry* created = nullptr);
    OperationResult createBackup(std::string_view label, const std::vector<std::uint8_t>& bytes, BackupEntry* created = nullptr);

    // Ascending by id (oldest first).
    OperationResult listBackups(std::vector<BackupEntry>& out) const;
    // Reads a snapshot after verifying size and SHA-256 against the manifest.
    OperationResult readBackup(std::string_view id, std::string& contentOut) const;

    // Verifies the snapshot, creates safety backup "pre-restore" when the
    // target exists, then replaces the target via temp file + rename.
    OperationResult restoreBackup(std::string_view id, const std::filesystem::path& targetPath,
                                  std::string* safetyBackupId = nullptr);

    // Keeps the newest `keepNewest` snapshots and deletes the rest.
    OperationResult pruneOlderThan(std::size_t keepNewest, std::vector<std::string>* removed = nullptr);

    OperationResult compareBackups(std::string_view beforeId, std::string_view afterId, BackupComparison& out) const;

    static BackupComparison compare(std::string_view before, std::string_view after);
    static std::string sha256Hex(std::string_view data);
    static std::size_t countLines(std::string_view data);

private:
    std::filesystem::path m_root;
};

} // namespace pulse::editor
