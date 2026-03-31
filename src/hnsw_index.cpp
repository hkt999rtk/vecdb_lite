#include "vecdb_lite/hnsw_index.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <stdexcept>

#include "hnswlib/hnswalg.h"
#include "hnswlib/space_ip.h"
#include "hnswlib/space_l2.h"
#include "posix_fs.hpp"

namespace vecdb_lite {

namespace {

std::vector<float> normalize_vector(const std::vector<float>& input) {
  float norm = 0.0f;
  for (const float value : input) {
    norm += value * value;
  }
  if (norm <= 0.0f) {
    throw std::invalid_argument("Cosine metric requires a non-zero vector");
  }
  norm = std::sqrt(norm);
  std::vector<float> result = input;
  for (float& value : result) {
    value /= norm;
  }
  return result;
}

}  // namespace

HnswIndex::HnswIndex(std::size_t dimension, Metric metric, std::size_t max_elements, std::size_t m,
                     std::size_t ef_construction, std::size_t ef_search)
    : dimension_(dimension),
      metric_(metric),
      max_elements_(max_elements),
      m_(m),
      ef_construction_(ef_construction),
      ef_search_(ef_search) {
  create_empty_index(max_elements_);
}

HnswIndex::~HnswIndex() = default;

void HnswIndex::create_empty_index(std::size_t max_elements) {
  max_elements_ = std::max<std::size_t>(max_elements, 1);
  switch (metric_) {
    case Metric::Cosine:
      space_ = std::make_unique<hnswlib::InnerProductSpace>(dimension_);
      break;
    case Metric::L2:
      space_ = std::make_unique<hnswlib::L2Space>(dimension_);
      break;
  }
  index_ = std::make_unique<hnswlib::HierarchicalNSW<float>>(space_.get(), max_elements_, m_, ef_construction_, 100,
                                                             true);
  index_->setEf(std::max<std::size_t>(ef_search_, 16));
}

void HnswIndex::ensure_capacity(std::size_t required_size) {
  if (required_size <= index_->getMaxElements()) {
    return;
  }
  std::size_t new_capacity = index_->getMaxElements();
  while (new_capacity < required_size) {
    new_capacity *= 2;
  }
  index_->resizeIndex(new_capacity);
  max_elements_ = new_capacity;
}

std::vector<float> HnswIndex::prepare_vector(const std::vector<float>& vector) const {
  if (vector.size() != dimension_) {
    throw std::invalid_argument("Vector dimension mismatch");
  }
  if (metric_ == Metric::Cosine) {
    return normalize_vector(vector);
  }
  return vector;
}

float HnswIndex::score_from_distance(float raw_distance) const {
  if (metric_ == Metric::Cosine) {
    return 1.0f - raw_distance;
  }
  return -raw_distance;
}

void HnswIndex::add_or_update(std::int64_t internal_id, const std::vector<float>& vector) {
  const std::vector<float> prepared = prepare_vector(vector);
  ensure_capacity(index_->getCurrentElementCount() + 1);
  index_->addPoint(prepared.data(), static_cast<hnswlib::labeltype>(internal_id));
}

void HnswIndex::mark_deleted(std::int64_t internal_id) {
  if (size() == 0) {
    return;
  }
  try {
    index_->markDelete(static_cast<hnswlib::labeltype>(internal_id));
  } catch (const std::runtime_error&) {
    // Missing labels are a no-op for vecdb_lite delete semantics.
  }
}

std::vector<IndexSearchResult> HnswIndex::search(const std::vector<float>& query, std::size_t k) const {
  if (k == 0 || size() == 0) {
    return {};
  }

  const std::vector<float> prepared = prepare_vector(query);
  const auto requested = std::min<std::size_t>(k, size());
  auto queue = index_->searchKnn(prepared.data(), requested);

  std::vector<IndexSearchResult> results;
  results.reserve(queue.size());
  while (!queue.empty()) {
    const auto [raw_distance, label] = queue.top();
    queue.pop();
    results.push_back({static_cast<std::int64_t>(label), raw_distance, score_from_distance(raw_distance)});
  }

  std::sort(results.begin(), results.end(), [](const auto& lhs, const auto& rhs) {
    return lhs.raw_distance < rhs.raw_distance;
  });
  return results;
}

void HnswIndex::save(const std::string& path) const {
  posixfs::create_directories(posixfs::parent_path(path));
  index_->saveIndex(path);
}

void HnswIndex::load(const std::string& path) {
  if (!posixfs::exists(path)) {
    throw std::runtime_error("Index snapshot does not exist");
  }
  switch (metric_) {
    case Metric::Cosine:
      space_ = std::make_unique<hnswlib::InnerProductSpace>(dimension_);
      break;
    case Metric::L2:
      space_ = std::make_unique<hnswlib::L2Space>(dimension_);
      break;
  }
  index_ = std::make_unique<hnswlib::HierarchicalNSW<float>>(space_.get(), path, false, 0, true);
  index_->setEf(std::max<std::size_t>(ef_search_, 16));
  max_elements_ = index_->getMaxElements();
}

void HnswIndex::rebuild(const std::vector<IndexedVector>& records) {
  create_empty_index(std::max<std::size_t>(records.size() * 2, 128));
  for (const auto& record : records) {
    add_or_update(record.internal_id, record.values);
  }
}

std::size_t HnswIndex::size() const {
  return index_->getCurrentElementCount();
}

std::size_t HnswIndex::max_elements() const {
  return index_->getMaxElements();
}

}  // namespace vecdb_lite
