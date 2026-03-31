#include "vecdb_lite/collection.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>

#include "vecdb_lite/hnsw_index.hpp"
#include "vecdb_lite/metric.hpp"
#include "posix_fs.hpp"

namespace vecdb_lite {

Collection::Collection(CollectionInfo info, MetadataStore* store, std::string root_dir)
    : info_(std::move(info)), store_(store), root_dir_(std::move(root_dir)), index_(make_index()) {
  active_count_ = store_->count_active_embeddings(info_.id);
}

std::unique_ptr<VectorIndex> Collection::make_index() const {
  return std::make_unique<HnswIndex>(info_.dimension, metric_from_string(info_.metric_name));
}

std::string Collection::snapshot_path() const {
  return posixfs::join(root_dir_, "collection_" + std::to_string(info_.id) + ".hnsw");
}

bool Collection::snapshot_is_stale_locked() const {
  const auto path = snapshot_path();
  if (!posixfs::exists(path)) {
    return true;
  }
  const auto max_updated = store_->max_updated_at(info_.id);
  if (!max_updated.has_value()) {
    return false;
  }
  const auto mtime_ms = posixfs::last_write_time_ms(path);
  return mtime_ms < *max_updated;
}

void Collection::rebuild_locked() {
  index_ = make_index();
  std::vector<IndexedVector> records;
  for (const auto& record : store_->load_active_embeddings(info_.id)) {
    records.push_back({record.internal_id, record.embedding});
  }
  index_->rebuild(records);
  active_count_ = records.size();
  needs_rebuild_ = false;
  loaded_ = true;
  dirty_ = true;
}

void Collection::load_or_rebuild_locked() {
  index_ = make_index();
  try {
    if (!snapshot_is_stale_locked()) {
      index_->load(snapshot_path());
      active_count_ = store_->count_active_embeddings(info_.id);
      loaded_ = true;
      needs_rebuild_ = false;
      dirty_ = false;
      return;
    }
  } catch (const std::exception&) {
    needs_rebuild_ = true;
  }

  rebuild_locked();
}

void Collection::load_or_rebuild() {
  std::lock_guard lock(mutex_);
  load_or_rebuild_locked();
}

void Collection::ensure_index_ready_locked() {
  if (!loaded_ || needs_rebuild_) {
    load_or_rebuild_locked();
  }
}

void Collection::add(const std::string& external_id, const std::vector<float>& embedding, const std::string& document,
                     const std::string& metadata_json) {
  if (embedding.size() != info_.dimension) {
    throw std::invalid_argument("Vector dimension mismatch");
  }

  std::lock_guard lock(mutex_);
  ensure_index_ready_locked();
  const UpsertResult upsert = store_->upsert_embedding(info_.id, external_id, embedding, document, metadata_json);
  try {
    index_->add_or_update(upsert.internal_id, embedding);
    active_count_ = store_->count_active_embeddings(info_.id);
    dirty_ = true;
  } catch (...) {
    needs_rebuild_ = true;
    dirty_ = true;
    throw;
  }
}

void Collection::remove(const std::string& external_id) {
  std::lock_guard lock(mutex_);
  ensure_index_ready_locked();
  const auto deleted_id = store_->soft_delete(info_.id, external_id);
  if (!deleted_id.has_value()) {
    return;
  }
  index_->mark_deleted(*deleted_id);
  active_count_ = store_->count_active_embeddings(info_.id);
  dirty_ = true;
}

std::vector<SearchResult> Collection::query(const std::vector<float>& embedding, std::size_t top_k,
                                            const Filter& filter) {
  if (embedding.size() != info_.dimension) {
    throw std::invalid_argument("Vector dimension mismatch");
  }
  if (top_k == 0) {
    return {};
  }

  std::lock_guard lock(mutex_);
  ensure_index_ready_locked();
  if (active_count_ == 0) {
    return {};
  }

  const std::size_t max_candidates = std::max<std::size_t>(active_count_, 1);
  std::size_t candidate_k = std::min<std::size_t>(std::max<std::size_t>(top_k * 10, 50), max_candidates);
  std::vector<SearchResult> filtered_results;

  for (int round = 0; round < 4; ++round) {
    const auto raw_results = index_->search(embedding, candidate_k);
    std::vector<std::int64_t> ids;
    ids.reserve(raw_results.size());
    for (const auto& result : raw_results) {
      ids.push_back(result.internal_id);
    }

    std::unordered_map<std::int64_t, EmbeddingRecord> records_by_id;
    for (auto& record : store_->fetch_embeddings_by_ids(info_.id, ids, false)) {
      records_by_id.emplace(record.internal_id, std::move(record));
    }

    filtered_results.clear();
    for (const auto& raw : raw_results) {
      const auto iter = records_by_id.find(raw.internal_id);
      if (iter == records_by_id.end() || iter->second.is_deleted) {
        continue;
      }
      if (!matches_filter(filter, iter->second.metadata_json)) {
        continue;
      }
      filtered_results.push_back(
          {raw.internal_id, iter->second.external_id, raw.score, iter->second.document, iter->second.metadata_json});
      if (filtered_results.size() >= top_k) {
        break;
      }
    }

    if (filtered_results.size() >= top_k || candidate_k >= max_candidates) {
      break;
    }
    candidate_k = std::min<std::size_t>(candidate_k * 2, max_candidates);
  }

  return filtered_results;
}

bool Collection::should_rebuild_before_persist_locked() const {
  const auto total = store_->count_total_embeddings(info_.id);
  if (total == 0) {
    return false;
  }
  const auto deleted = total - active_count_;
  return (static_cast<double>(deleted) / static_cast<double>(total)) > 0.2;
}

void Collection::persist() {
  std::lock_guard lock(mutex_);
  ensure_index_ready_locked();
  if (should_rebuild_before_persist_locked()) {
    rebuild_locked();
  }
  if (!dirty_) {
    return;
  }
  store_->flush();
  index_->save(snapshot_path());
  dirty_ = false;
}

const CollectionInfo& Collection::info() const noexcept {
  return info_;
}

}  // namespace vecdb_lite
