#include <gtest/gtest.h>

#include "vecdb_lite/hnsw_index.hpp"
#include "test_posix_fs.hpp"

namespace vecdb_lite {
namespace {

TEST(HnswIndexTest, CosineSearchOrdersClosestFirst) {
  HnswIndex index(3, Metric::Cosine);
  index.add_or_update(1, {1.0f, 0.0f, 0.0f});
  index.add_or_update(2, {0.0f, 1.0f, 0.0f});

  const auto results = index.search({1.0f, 0.0f, 0.0f}, 2);
  ASSERT_EQ(results.size(), 2U);
  EXPECT_EQ(results[0].internal_id, 1);
  EXPECT_GT(results[0].score, results[1].score);
}

TEST(HnswIndexTest, UpdateUsesSameLabel) {
  HnswIndex index(2, Metric::L2);
  index.add_or_update(42, {10.0f, 10.0f});
  index.add_or_update(42, {0.0f, 0.0f});

  const auto results = index.search({0.0f, 0.0f}, 1);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].internal_id, 42);
}

TEST(HnswIndexTest, MarkDeleteRemovesResultVisibility) {
  HnswIndex index(2, Metric::L2);
  index.add_or_update(1, {0.0f, 0.0f});
  index.add_or_update(2, {1.0f, 1.0f});
  index.mark_deleted(1);

  const auto results = index.search({0.0f, 0.0f}, 2);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].internal_id, 2);
}

TEST(HnswIndexTest, SaveAndLoadRoundTrips) {
  const auto temp_dir = make_temp_dir("vecdb_lite_hnsw_unit");

  const auto snapshot = join_path(temp_dir, "index.hnsw");
  {
    HnswIndex index(2, Metric::L2);
    index.add_or_update(5, {1.0f, 1.0f});
    index.save(snapshot);
  }

  HnswIndex restored(2, Metric::L2);
  restored.load(snapshot);
  const auto results = restored.search({1.0f, 1.0f}, 1);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].internal_id, 5);
  remove_tree(temp_dir);
}

}  // namespace
}  // namespace vecdb_lite
