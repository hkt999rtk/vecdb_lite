#include <gtest/gtest.h>

#include "vecdb_lite/metadata_store.hpp"
#include "test_posix_fs.hpp"

namespace vecdb_lite {
namespace {

class MetadataStoreTest : public ::testing::Test {
 protected:
  void SetUp() override {
    temp_dir_ = make_temp_dir("vecdb_lite_metadata_store_test");
    store_ = std::make_unique<MetadataStore>(join_path(temp_dir_, "test.sqlite3"));
    store_->open();
    collection_ = store_->create_collection("docs", 3, Metric::Cosine);
  }

  void TearDown() override {
    remove_tree(temp_dir_);
  }

  std::string temp_dir_;
  std::unique_ptr<MetadataStore> store_;
  CollectionInfo collection_;
};

TEST_F(MetadataStoreTest, UpsertOverwritesInPlace) {
  const auto first = store_->upsert_embedding(collection_.id, "doc_1", {1.0f, 0.0f, 0.0f}, "v1",
                                              R"({"lang":"en","rank":1})");
  const auto second = store_->upsert_embedding(collection_.id, "doc_1", {0.0f, 1.0f, 0.0f}, "v2",
                                               R"({"lang":"zh","rank":2})");

  EXPECT_EQ(first.internal_id, second.internal_id);
  const auto records = store_->load_active_embeddings(collection_.id);
  ASSERT_EQ(records.size(), 1U);
  EXPECT_EQ(records[0].document, "v2");
  EXPECT_EQ(records[0].metadata_json, R"({"lang":"zh","rank":2})");
}

TEST_F(MetadataStoreTest, SoftDeleteHidesActiveCount) {
  store_->upsert_embedding(collection_.id, "doc_1", {1.0f, 0.0f, 0.0f}, "v1", R"({"lang":"en"})");
  EXPECT_TRUE(store_->soft_delete(collection_.id, "doc_1"));
  EXPECT_EQ(store_->count_active_embeddings(collection_.id), 0U);
  EXPECT_EQ(store_->count_total_embeddings(collection_.id), 1U);
}

TEST_F(MetadataStoreTest, FetchByIdsReturnsSelectedRows) {
  const auto first = store_->upsert_embedding(collection_.id, "doc_1", {1.0f, 0.0f, 0.0f}, "v1",
                                              R"({"lang":"en"})");
  const auto second = store_->upsert_embedding(collection_.id, "doc_2", {0.0f, 1.0f, 0.0f}, "v2",
                                               R"({"lang":"zh"})");

  const auto records = store_->fetch_embeddings_by_ids(collection_.id, {second.internal_id, first.internal_id}, true);
  ASSERT_EQ(records.size(), 2U);
  EXPECT_FALSE(records[0].embedding.empty());
  EXPECT_FALSE(records[1].embedding.empty());
}

}  // namespace
}  // namespace vecdb_lite
