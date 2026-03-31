#include "vecdb_lite/mini_vector_db.hpp"

#include <stdexcept>

#include "posix_fs.hpp"

namespace vecdb_lite {

MiniVectorDB::MiniVectorDB(std::string root_dir)
    : root_dir_(std::move(root_dir)), store_(posixfs::join(root_dir_, "vecdb_lite.sqlite3")) {
  posixfs::create_directories(root_dir_);
  store_.open();
  load();
}

CollectionInfo MiniVectorDB::create_collection(const std::string& name, std::size_t dimension, Metric metric) {
  CollectionInfo info = store_.create_collection(name, dimension, metric);
  auto collection = std::make_unique<Collection>(info, &store_, root_dir_);
  collection->load_or_rebuild();
  collections_[name] = std::move(collection);
  return info;
}

void MiniVectorDB::add(const std::string& collection_name, const std::string& external_id,
                       const std::vector<float>& embedding, const std::string& document,
                       const std::string& metadata_json) {
  require_collection(collection_name).add(external_id, embedding, document, metadata_json);
}

void MiniVectorDB::delete_id(const std::string& collection_name, const std::string& external_id) {
  require_collection(collection_name).remove(external_id);
}

std::vector<SearchResult> MiniVectorDB::query(const std::string& collection_name,
                                              const std::vector<float>& embedding,
                                              std::size_t top_k, const Filter& filter) {
  return require_collection(collection_name).query(embedding, top_k, filter);
}

void MiniVectorDB::persist() {
  for (auto& [_, collection] : collections_) {
    collection->persist();
  }
}

void MiniVectorDB::load() {
  collections_.clear();
  for (const auto& info : store_.list_collections()) {
    auto collection = std::make_unique<Collection>(info, &store_, root_dir_);
    collection->load_or_rebuild();
    collections_[info.name] = std::move(collection);
  }
}

Collection& MiniVectorDB::require_collection(const std::string& collection_name) {
  const auto iter = collections_.find(collection_name);
  if (iter == collections_.end()) {
    throw std::runtime_error("Collection not found: " + collection_name);
  }
  return *iter->second;
}

}  // namespace vecdb_lite
