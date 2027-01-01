#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "core/Json.hpp"
#include "core/Types.hpp"
#include "editor/Creator.hpp"

namespace pulse::editor {

inline constexpr int kBlueprintFormatVersion = 1;
inline constexpr std::size_t kMaxBlueprintObjects = 65536;
inline constexpr std::size_t kMaxBlueprintNameLength = 128;
inline constexpr std::size_t kMaxBlueprintAuthorLength = 128;
inline constexpr std::size_t kMaxBlueprintMetadataBytes = 256u * 1024u;
inline constexpr std::size_t kMaxBlueprintProps = 128;
inline constexpr std::size_t kMaxBlueprintPropKeyLength = 96;
inline constexpr std::size_t kMaxBlueprintGroups = 64;
inline constexpr double kMaxBlueprintCoordinate = 1e9;
inline constexpr double kMaxBlueprintPropValue = 1e12;
inline constexpr int kMaxBlueprintGroupId = 1000000;
inline constexpr std::size_t kMaxBlueprintFileBytes = 64u * 1024u * 1024u;

json::Value objectToJson(const EditorObject& object);
OperationResult objectFromJson(const json::Value& value, EditorObject& out);

// Versioned blueprint document. toJson()/fromJson() are strict and symmetric;
// saveToFile() writes through `<path>.tmp` and keeps the previous file as
// `<path>.bak` (best-effort atomic, no silent overwrite of a good file).
struct Blueprint {
    int formatVersion = kBlueprintFormatVersion;
    std::string name;
    std::string author;
    std::vector<EditorObject> objects;
    json::Value metadata = json::Value::object();

    json::Value toJson() const;
    static OperationResult fromJson(const json::Value& value, Blueprint& out);

    // Bounds, finite values, unique non-negative object IDs, positive group
    // IDs, bounded property maps and metadata size.
    OperationResult validate() const;

    OperationResult saveToFile(const std::filesystem::path& path) const;
    static OperationResult loadFromFile(const std::filesystem::path& path, Blueprint& out);

    bool operator==(const Blueprint& other) const = default;
};

using BlueprintStore = Blueprint;

} // namespace pulse::editor
