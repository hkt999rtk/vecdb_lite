#pragma once

#include <memory>

#include "vecdb_lite/metric.hpp"
#include "vecdb_lite/vector_index.hpp"

namespace hnswlib {
template <typename dist_t>
class HierarchicalNSW;
template <typename dist_t>
class SpaceInterface;
}  // namespace hnswlib

namespace vecdb_lite {

class HnswIndex final : public VectorIndex {
 public:
  HnswIndex(std::size_t dimension, Metric metric, std::size_t max_elements = 128,
            std::size_t m = 16, std::size_t ef_construction = 200, std::size_t ef_search = 64);
  ~HnswIndex() override;

  void add_or_update(std::int64_t internal_id, const std::vector<float>& vector) override;
  void mark_deleted(std::int64_t internal_id) override;
  std::vector<IndexSearchResult> search(const std::vector<float>& query, std::size_t k) const override;
  void save(const std::string& path) const override;
  void load(const std::string& path) override;
  void rebuild(const std::vector<IndexedVector>& records) override;
  [[nodiscard]] std::size_t size() const override;
  [[nodiscard]] std::size_t max_elements() const override;

 private:
  void create_empty_index(std::size_t max_elements);
  void ensure_capacity(std::size_t required_size);
  std::vector<float> prepare_vector(const std::vector<float>& vector) const;
  float score_from_distance(float raw_distance) const;

  std::size_t dimension_;
  Metric metric_;
  std::size_t max_elements_;
  std::size_t m_;
  std::size_t ef_construction_;
  std::size_t ef_search_;
  std::unique_ptr<hnswlib::SpaceInterface<float>> space_;
  std::unique_ptr<hnswlib::HierarchicalNSW<float>> index_;
};

}  // namespace vecdb_lite
