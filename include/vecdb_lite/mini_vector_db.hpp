#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "vecdb_lite/collection.hpp"
#include "vecdb_lite/filter.hpp"
#include "vecdb_lite/metric.hpp"
#include "vecdb_lite/types.hpp"

namespace vecdb_lite {

class MiniVectorDB {
 public:
  explicit MiniVectorDB(std::string root_dir);

  CollectionInfo create_collection(const std::string& name, std::size_t dimension, Metric metric);
  void add(const std::string& collection_name, const std::string& external_id, const std::vector<float>& embedding,
           const std::string& document, const std::string& metadata_json);
  void delete_id(const std::string& collection_name, const std::string& external_id);
  std::vector<SearchResult> query(const std::string& collection_name, const std::vector<float>& embedding,
                                  std::size_t top_k, const Filter& filter = {});
  void persist();
  void load();

 private:
  Collection& require_collection(const std::string& collection_name);

  std::string root_dir_;
  MetadataStore store_;
  std::unordered_map<std::string, std::unique_ptr<Collection>> collections_;
};

}  // namespace vecdb_lite
