#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace vecdb_lite {

using MetadataValue = std::variant<std::string, double, bool>;
using MetadataObject = std::unordered_map<std::string, MetadataValue>;

struct SearchResult {
  std::int64_t internal_id{0};
  std::string external_id;
  float score{0.0f};
  std::string document;
  std::string metadata_json;
};

struct CollectionInfo {
  std::int64_t id{0};
  std::string name;
  std::size_t dimension{0};
  std::string metric_name;
};

struct EmbeddingRecord {
  std::int64_t internal_id{0};
  std::string external_id;
  std::vector<float> embedding;
  std::string document;
  std::string metadata_json;
  bool is_deleted{false};
  std::int64_t created_at{0};
  std::int64_t updated_at{0};
};

struct UpsertResult {
  std::int64_t internal_id{0};
  bool inserted{false};
};

}  // namespace vecdb_lite

