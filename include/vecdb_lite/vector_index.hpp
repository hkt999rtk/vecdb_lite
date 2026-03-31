#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vecdb_lite {

struct IndexSearchResult {
  std::int64_t internal_id{0};
  float raw_distance{0.0f};
  float score{0.0f};
};

struct IndexedVector {
  std::int64_t internal_id{0};
  std::vector<float> values;
};

class VectorIndex {
 public:
  virtual ~VectorIndex() = default;

  virtual void add_or_update(std::int64_t internal_id, const std::vector<float>& vector) = 0;
  virtual void mark_deleted(std::int64_t internal_id) = 0;
  virtual std::vector<IndexSearchResult> search(const std::vector<float>& query, std::size_t k) const = 0;
  virtual void save(const std::string& path) const = 0;
  virtual void load(const std::string& path) = 0;
  virtual void rebuild(const std::vector<IndexedVector>& records) = 0;
  [[nodiscard]] virtual std::size_t size() const = 0;
  [[nodiscard]] virtual std::size_t max_elements() const = 0;
};

}  // namespace vecdb_lite
