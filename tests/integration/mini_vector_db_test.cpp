#include <fstream>

#include <gtest/gtest.h>

#include "vecdb_lite/mini_vector_db.hpp"
#include "test_posix_fs.hpp"

namespace vecdb_lite {
namespace {

class MiniVectorDBTest : public ::testing::Test {
 protected:
  void SetUp() override {
    temp_dir_ = make_temp_dir("vecdb_lite_integration_test");
  }

  void TearDown() override {
    remove_tree(temp_dir_);
  }

  std::string snapshot_for_collection(std::int64_t collection_id) const {
    return join_path(temp_dir_, "collection_" + std::to_string(collection_id) + ".hnsw");
  }

  std::string temp_dir_;
};

TEST_F(MiniVectorDBTest, EndToEndLifecycleWorks) {
  MiniVectorDB db(temp_dir_);
  const auto collection = db.create_collection("docs", 3, Metric::Cosine);
  db.add("docs", "doc_1", {1.0f, 0.0f, 0.0f}, "hello", R"({"lang":"en","rank":1})");
  db.add("docs", "doc_2", {0.0f, 1.0f, 0.0f}, "world", R"({"lang":"zh","rank":2})");

  Filter filter;
  filter.eq("lang", std::string("en"));
  const auto results = db.query("docs", {1.0f, 0.0f, 0.0f}, 5, filter);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].external_id, "doc_1");

  db.persist();
  EXPECT_TRUE(file_exists(snapshot_for_collection(collection.id)));
}

TEST_F(MiniVectorDBTest, LoadRestoresPersistedSnapshot) {
  {
    MiniVectorDB db(temp_dir_);
    db.create_collection("docs", 2, Metric::L2);
    db.add("docs", "doc_1", {0.0f, 0.0f}, "zero", R"({"lang":"en"})");
    db.persist();
  }

  MiniVectorDB reopened(temp_dir_);
  const auto results = reopened.query("docs", {0.0f, 0.0f}, 1);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].external_id, "doc_1");
}

TEST_F(MiniVectorDBTest, MissingSnapshotTriggersRebuild) {
  std::int64_t collection_id = 0;
  {
    MiniVectorDB db(temp_dir_);
    const auto collection = db.create_collection("docs", 2, Metric::L2);
    collection_id = collection.id;
    db.add("docs", "doc_1", {0.0f, 0.0f}, "zero", R"({"lang":"en"})");
    db.persist();
  }

  remove_file_if_exists(snapshot_for_collection(collection_id));

  MiniVectorDB reopened(temp_dir_);
  const auto results = reopened.query("docs", {0.0f, 0.0f}, 1);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].external_id, "doc_1");
}

TEST_F(MiniVectorDBTest, CorruptSnapshotTriggersRebuild) {
  std::int64_t collection_id = 0;
  {
    MiniVectorDB db(temp_dir_);
    const auto collection = db.create_collection("docs", 2, Metric::L2);
    collection_id = collection.id;
    db.add("docs", "doc_1", {0.0f, 0.0f}, "zero", R"({"lang":"en"})");
    db.persist();
  }

  {
    std::ofstream out(snapshot_for_collection(collection_id), std::ios::binary | std::ios::trunc);
    out << "corrupt";
  }

  MiniVectorDB reopened(temp_dir_);
  const auto results = reopened.query("docs", {0.0f, 0.0f}, 1);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].external_id, "doc_1");
}

TEST_F(MiniVectorDBTest, DeleteMakesResultInvisible) {
  MiniVectorDB db(temp_dir_);
  db.create_collection("docs", 2, Metric::L2);
  db.add("docs", "doc_1", {0.0f, 0.0f}, "zero", R"({"lang":"en"})");
  db.delete_id("docs", "doc_1");

  const auto results = db.query("docs", {0.0f, 0.0f}, 1);
  EXPECT_TRUE(results.empty());
}

TEST_F(MiniVectorDBTest, DuplicateCollectionNameFails) {
  MiniVectorDB db(temp_dir_);
  db.create_collection("docs", 2, Metric::L2);
  EXPECT_THROW(db.create_collection("docs", 2, Metric::L2), std::runtime_error);
}

TEST_F(MiniVectorDBTest, DimensionMismatchFails) {
  MiniVectorDB db(temp_dir_);
  db.create_collection("docs", 3, Metric::Cosine);
  EXPECT_THROW(db.add("docs", "doc_1", {1.0f, 0.0f}, "bad", R"({"lang":"en"})"), std::invalid_argument);
}

TEST_F(MiniVectorDBTest, DeleteMissingIdIsNoOp) {
  MiniVectorDB db(temp_dir_);
  db.create_collection("docs", 2, Metric::L2);
  EXPECT_NO_THROW(db.delete_id("docs", "missing"));
}

TEST_F(MiniVectorDBTest, QueryEmptyCollectionReturnsNoResults) {
  MiniVectorDB db(temp_dir_);
  db.create_collection("docs", 2, Metric::L2);
  EXPECT_TRUE(db.query("docs", {0.0f, 0.0f}, 3).empty());
}

TEST_F(MiniVectorDBTest, CandidateExpansionAllowsLateFilterMatches) {
  MiniVectorDB db(temp_dir_);
  db.create_collection("docs", 2, Metric::L2);

  for (int i = 0; i < 60; ++i) {
    const float value = static_cast<float>(i + 1);
    const std::string lang = i == 55 ? "en" : "zh";
    db.add("docs", "doc_" + std::to_string(i), {value, value}, "doc",
           "{\"lang\":\"" + lang + "\",\"rank\":" + std::to_string(i) + "}");
  }

  Filter filter;
  filter.eq("lang", std::string("en"));
  const auto results = db.query("docs", {0.0f, 0.0f}, 1, filter);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].external_id, "doc_55");
}

TEST_F(MiniVectorDBTest, CollectionsStayIsolated) {
  MiniVectorDB db(temp_dir_);
  db.create_collection("docs_a", 2, Metric::L2);
  db.create_collection("docs_b", 2, Metric::L2);
  db.add("docs_a", "a1", {0.0f, 0.0f}, "a", R"({"lang":"en"})");
  db.add("docs_b", "b1", {10.0f, 10.0f}, "b", R"({"lang":"zh"})");

  const auto results_a = db.query("docs_a", {0.0f, 0.0f}, 1);
  const auto results_b = db.query("docs_b", {10.0f, 10.0f}, 1);

  ASSERT_EQ(results_a.size(), 1U);
  ASSERT_EQ(results_b.size(), 1U);
  EXPECT_EQ(results_a[0].external_id, "a1");
  EXPECT_EQ(results_b[0].external_id, "b1");
}

TEST_F(MiniVectorDBTest, RepeatedAddOverwritesVectorAndMetadata) {
  MiniVectorDB db(temp_dir_);
  db.create_collection("docs", 2, Metric::L2);
  db.add("docs", "doc_1", {10.0f, 10.0f}, "first", R"({"lang":"zh"})");
  db.add("docs", "doc_1", {0.0f, 0.0f}, "second", R"({"lang":"en"})");

  Filter filter;
  filter.eq("lang", std::string("en"));
  const auto results = db.query("docs", {0.0f, 0.0f}, 1, filter);
  ASSERT_EQ(results.size(), 1U);
  EXPECT_EQ(results[0].document, "second");
  EXPECT_EQ(results[0].external_id, "doc_1");
}

}  // namespace
}  // namespace vecdb_lite
