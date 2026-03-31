#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "vecdb_lite/filter.hpp"
#include "vecdb_lite/metadata_store.hpp"
#include "vecdb_lite/types.hpp"
#include "vecdb_lite/vector_index.hpp"

namespace vecdb_lite {

class Collection {
 public:
  Collection(CollectionInfo info, MetadataStore* store, std::string root_dir);

  void load_or_rebuild();
  void add(const std::string& external_id, const std::vector<float>& embedding, const std::string& document,
           const std::string& metadata_json);
  void remove(const std::string& external_id);
  std::vector<SearchResult> query(const std::vector<float>& embedding, std::size_t top_k,
                                  const Filter& filter = {});
  void persist();

  [[nodiscard]] const CollectionInfo& info() const noexcept;

 private:
  void load_or_rebuild_locked();
  void rebuild_locked();
  void ensure_index_ready_locked();
  bool snapshot_is_stale_locked() const;
  bool should_rebuild_before_persist_locked() const;
  std::string snapshot_path() const;
  std::unique_ptr<VectorIndex> make_index() const;

  CollectionInfo info_;
  MetadataStore* store_;
  std::string root_dir_;
  std::unique_ptr<VectorIndex> index_;
  std::size_t active_count_{0};
  bool dirty_{false};
  bool needs_rebuild_{false};
  bool loaded_{false};
  mutable std::mutex mutex_;
};

}  // namespace vecdb_lite
