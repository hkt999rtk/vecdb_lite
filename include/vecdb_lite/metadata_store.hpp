#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "vecdb_lite/metric.hpp"
#include "vecdb_lite/types.hpp"

struct sqlite3;

namespace vecdb_lite {

class MetadataStore {
 public:
  explicit MetadataStore(std::string db_path);
  ~MetadataStore();

  MetadataStore(const MetadataStore&) = delete;
  MetadataStore& operator=(const MetadataStore&) = delete;

  void open();
  void flush();

  CollectionInfo create_collection(const std::string& name, std::size_t dimension, Metric metric);
  std::optional<CollectionInfo> get_collection(const std::string& name) const;
  std::vector<CollectionInfo> list_collections() const;

  UpsertResult upsert_embedding(std::int64_t collection_id, const std::string& external_id,
                                const std::vector<float>& embedding, const std::string& document,
                                const std::string& metadata_json);
  std::optional<std::int64_t> soft_delete(std::int64_t collection_id, const std::string& external_id);

  std::vector<EmbeddingRecord> fetch_embeddings_by_ids(std::int64_t collection_id,
                                                       const std::vector<std::int64_t>& ids,
                                                       bool include_embedding = false) const;
  std::vector<EmbeddingRecord> load_active_embeddings(std::int64_t collection_id) const;

  [[nodiscard]] std::size_t count_active_embeddings(std::int64_t collection_id) const;
  [[nodiscard]] std::size_t count_total_embeddings(std::int64_t collection_id) const;
  [[nodiscard]] std::optional<std::int64_t> max_updated_at(std::int64_t collection_id) const;
  [[nodiscard]] const std::string& db_path() const noexcept;

 private:
  void initialize_schema();
  static std::int64_t now_ms();

  std::string db_path_;
  sqlite3* db_{nullptr};
};

}  // namespace vecdb_lite
