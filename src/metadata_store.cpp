#include "vecdb_lite/metadata_store.hpp"

#include <chrono>
#include <cstring>
#include <mutex>
#include <sstream>
#include <stdexcept>

#include "sqlite3.h"
#include "posix_fs.hpp"

namespace vecdb_lite {

namespace {

std::mutex& sqlite_mutex() {
  static std::mutex mutex;
  return mutex;
}

class Statement final {
 public:
  Statement(sqlite3* db, const char* sql) {
    if (sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr) != SQLITE_OK) {
      throw std::runtime_error(sqlite3_errmsg(db));
    }
  }

  ~Statement() {
    sqlite3_finalize(stmt_);
  }

  sqlite3_stmt* get() const noexcept {
    return stmt_;
  }

 private:
  sqlite3_stmt* stmt_{nullptr};
};

void exec_or_throw(sqlite3* db, const char* sql) {
  char* error = nullptr;
  if (sqlite3_exec(db, sql, nullptr, nullptr, &error) != SQLITE_OK) {
    std::string message = error ? error : sqlite3_errmsg(db);
    sqlite3_free(error);
    throw std::runtime_error(message);
  }
}

std::vector<float> decode_embedding_blob(const void* blob, int byte_count) {
  if (byte_count < 0 || byte_count % static_cast<int>(sizeof(float)) != 0) {
    throw std::runtime_error("Invalid embedding blob length");
  }
  std::vector<float> embedding(static_cast<std::size_t>(byte_count) / sizeof(float));
  std::memcpy(embedding.data(), blob, static_cast<std::size_t>(byte_count));
  return embedding;
}

std::string column_text(sqlite3_stmt* stmt, int column) {
  const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, column));
  return text == nullptr ? std::string{} : std::string{text};
}

void bind_embedding(sqlite3_stmt* stmt, int index, const std::vector<float>& embedding) {
  const auto byte_count = static_cast<int>(embedding.size() * sizeof(float));
  if (sqlite3_bind_blob(stmt, index, embedding.data(), byte_count, SQLITE_TRANSIENT) != SQLITE_OK) {
    throw std::runtime_error("Failed to bind embedding blob");
  }
}

CollectionInfo row_to_collection(sqlite3_stmt* stmt) {
  return CollectionInfo{
      sqlite3_column_int64(stmt, 0),
      reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1)),
      static_cast<std::size_t>(sqlite3_column_int64(stmt, 2)),
      reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3)),
  };
}

}  // namespace

MetadataStore::MetadataStore(std::string db_path) : db_path_(std::move(db_path)) {}

MetadataStore::~MetadataStore() {
  if (db_ != nullptr) {
    sqlite3_close(db_);
  }
}

void MetadataStore::open() {
  std::lock_guard lock(sqlite_mutex());
  posixfs::create_directories(posixfs::parent_path(db_path_));
  if (sqlite3_open(db_path_.c_str(), &db_) != SQLITE_OK) {
    throw std::runtime_error("Failed to open SQLite database");
  }
  initialize_schema();
}

void MetadataStore::initialize_schema() {
  exec_or_throw(db_,
                "CREATE TABLE IF NOT EXISTS collections ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                "name TEXT UNIQUE NOT NULL,"
                "dimension INTEGER NOT NULL,"
                "metric TEXT NOT NULL,"
                "created_at INTEGER NOT NULL"
                ");");

  exec_or_throw(db_,
                "CREATE TABLE IF NOT EXISTS embeddings ("
                "rowid INTEGER PRIMARY KEY AUTOINCREMENT,"
                "collection_id INTEGER NOT NULL,"
                "external_id TEXT NOT NULL,"
                "embedding_blob BLOB NOT NULL,"
                "document TEXT,"
                "metadata_json TEXT NOT NULL,"
                "is_deleted INTEGER NOT NULL DEFAULT 0,"
                "created_at INTEGER NOT NULL,"
                "updated_at INTEGER NOT NULL,"
                "UNIQUE(collection_id, external_id),"
                "FOREIGN KEY(collection_id) REFERENCES collections(id)"
                ");");

  exec_or_throw(db_, "CREATE INDEX IF NOT EXISTS idx_embeddings_collection_id ON embeddings(collection_id);");
}

void MetadataStore::flush() {}

CollectionInfo MetadataStore::create_collection(const std::string& name, std::size_t dimension, Metric metric) {
  std::lock_guard lock(sqlite_mutex());
  Statement stmt(db_,
                 "INSERT INTO collections(name, dimension, metric, created_at) VALUES (?, ?, ?, ?);");
  sqlite3_bind_text(stmt.get(), 1, name.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(stmt.get(), 2, static_cast<sqlite3_int64>(dimension));
  const auto metric_text = to_string(metric);
  sqlite3_bind_text(stmt.get(), 3, metric_text.c_str(), -1, SQLITE_TRANSIENT);
  sqlite3_bind_int64(stmt.get(), 4, now_ms());

  if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
    throw std::runtime_error(sqlite3_errmsg(db_));
  }

  return CollectionInfo{sqlite3_last_insert_rowid(db_), name, dimension, metric_text};
}

std::optional<CollectionInfo> MetadataStore::get_collection(const std::string& name) const {
  std::lock_guard lock(sqlite_mutex());
  Statement stmt(db_, "SELECT id, name, dimension, metric FROM collections WHERE name = ?;");
  sqlite3_bind_text(stmt.get(), 1, name.c_str(), -1, SQLITE_TRANSIENT);
  const int rc = sqlite3_step(stmt.get());
  if (rc == SQLITE_ROW) {
    return row_to_collection(stmt.get());
  }
  if (rc == SQLITE_DONE) {
    return std::nullopt;
  }
  throw std::runtime_error(sqlite3_errmsg(db_));
}

std::vector<CollectionInfo> MetadataStore::list_collections() const {
  std::lock_guard lock(sqlite_mutex());
  Statement stmt(db_, "SELECT id, name, dimension, metric FROM collections ORDER BY id ASC;");
  std::vector<CollectionInfo> collections;
  while (true) {
    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_ROW) {
      collections.push_back(row_to_collection(stmt.get()));
      continue;
    }
    if (rc == SQLITE_DONE) {
      break;
    }
    throw std::runtime_error(sqlite3_errmsg(db_));
  }
  return collections;
}

UpsertResult MetadataStore::upsert_embedding(std::int64_t collection_id, const std::string& external_id,
                                             const std::vector<float>& embedding, const std::string& document,
                                             const std::string& metadata_json) {
  std::lock_guard lock(sqlite_mutex());
  exec_or_throw(db_, "BEGIN IMMEDIATE;");
  try {
    Statement lookup(db_, "SELECT rowid FROM embeddings WHERE collection_id = ? AND external_id = ?;");
    sqlite3_bind_int64(lookup.get(), 1, collection_id);
    sqlite3_bind_text(lookup.get(), 2, external_id.c_str(), -1, SQLITE_TRANSIENT);

    const std::int64_t now = now_ms();
    const int rc = sqlite3_step(lookup.get());
    if (rc == SQLITE_ROW) {
      const auto rowid = sqlite3_column_int64(lookup.get(), 0);
      Statement update(
          db_,
          "UPDATE embeddings "
          "SET embedding_blob = ?, document = ?, metadata_json = ?, is_deleted = 0, updated_at = ? "
          "WHERE rowid = ?;");
      bind_embedding(update.get(), 1, embedding);
      sqlite3_bind_text(update.get(), 2, document.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(update.get(), 3, metadata_json.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_bind_int64(update.get(), 4, now);
      sqlite3_bind_int64(update.get(), 5, rowid);
      if (sqlite3_step(update.get()) != SQLITE_DONE) {
        throw std::runtime_error(sqlite3_errmsg(db_));
      }
      exec_or_throw(db_, "COMMIT;");
      return {rowid, false};
    }

    if (rc != SQLITE_DONE) {
      throw std::runtime_error(sqlite3_errmsg(db_));
    }

    Statement insert(
        db_,
        "INSERT INTO embeddings(collection_id, external_id, embedding_blob, document, metadata_json, is_deleted, "
        "created_at, updated_at) "
        "VALUES (?, ?, ?, ?, ?, 0, ?, ?);");
    sqlite3_bind_int64(insert.get(), 1, collection_id);
    sqlite3_bind_text(insert.get(), 2, external_id.c_str(), -1, SQLITE_TRANSIENT);
    bind_embedding(insert.get(), 3, embedding);
    sqlite3_bind_text(insert.get(), 4, document.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(insert.get(), 5, metadata_json.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(insert.get(), 6, now);
    sqlite3_bind_int64(insert.get(), 7, now);
    if (sqlite3_step(insert.get()) != SQLITE_DONE) {
      throw std::runtime_error(sqlite3_errmsg(db_));
    }
    exec_or_throw(db_, "COMMIT;");
    return {sqlite3_last_insert_rowid(db_), true};
  } catch (...) {
    exec_or_throw(db_, "ROLLBACK;");
    throw;
  }
}

std::optional<std::int64_t> MetadataStore::soft_delete(std::int64_t collection_id, const std::string& external_id) {
  std::lock_guard lock(sqlite_mutex());
  exec_or_throw(db_, "BEGIN IMMEDIATE;");
  try {
    Statement lookup(
        db_, "SELECT rowid FROM embeddings WHERE collection_id = ? AND external_id = ? AND is_deleted = 0;");
    sqlite3_bind_int64(lookup.get(), 1, collection_id);
    sqlite3_bind_text(lookup.get(), 2, external_id.c_str(), -1, SQLITE_TRANSIENT);
    const int rc = sqlite3_step(lookup.get());
    if (rc == SQLITE_DONE) {
      exec_or_throw(db_, "COMMIT;");
      return std::nullopt;
    }
    if (rc != SQLITE_ROW) {
      throw std::runtime_error(sqlite3_errmsg(db_));
    }

    const auto rowid = sqlite3_column_int64(lookup.get(), 0);
    Statement stmt(
        db_,
        "UPDATE embeddings SET is_deleted = 1, updated_at = ? WHERE rowid = ?;");
    sqlite3_bind_int64(stmt.get(), 1, now_ms());
    sqlite3_bind_int64(stmt.get(), 2, rowid);
    if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
      throw std::runtime_error(sqlite3_errmsg(db_));
    }
    exec_or_throw(db_, "COMMIT;");
    return rowid;
  } catch (...) {
    exec_or_throw(db_, "ROLLBACK;");
    throw;
  }
}

std::vector<EmbeddingRecord> MetadataStore::fetch_embeddings_by_ids(std::int64_t collection_id,
                                                                    const std::vector<std::int64_t>& ids,
                                                                    bool include_embedding) const {
  if (ids.empty()) {
    return {};
  }

  std::lock_guard lock(sqlite_mutex());
  std::ostringstream sql;
  sql << "SELECT rowid, external_id, ";
  if (include_embedding) {
    sql << "embedding_blob, ";
  }
  sql << "document, metadata_json, is_deleted, created_at, updated_at "
         "FROM embeddings WHERE collection_id = ? AND rowid IN (";
  for (std::size_t i = 0; i < ids.size(); ++i) {
    if (i != 0) {
      sql << ", ";
    }
    sql << "?";
  }
  sql << ");";

  Statement stmt(db_, sql.str().c_str());
  sqlite3_bind_int64(stmt.get(), 1, collection_id);
  for (std::size_t i = 0; i < ids.size(); ++i) {
    sqlite3_bind_int64(stmt.get(), static_cast<int>(i + 2), ids[i]);
  }

  std::vector<EmbeddingRecord> records;
  while (true) {
    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_ROW) {
      EmbeddingRecord record;
      record.internal_id = sqlite3_column_int64(stmt.get(), 0);
      record.external_id = column_text(stmt.get(), 1);
      int column = 2;
      if (include_embedding) {
        const void* blob = sqlite3_column_blob(stmt.get(), column);
        const int bytes = sqlite3_column_bytes(stmt.get(), column);
        record.embedding = decode_embedding_blob(blob, bytes);
        ++column;
      }
      record.document = column_text(stmt.get(), column++);
      record.metadata_json = column_text(stmt.get(), column++);
      record.is_deleted = sqlite3_column_int(stmt.get(), column++) != 0;
      record.created_at = sqlite3_column_int64(stmt.get(), column++);
      record.updated_at = sqlite3_column_int64(stmt.get(), column++);
      records.push_back(std::move(record));
      continue;
    }
    if (rc == SQLITE_DONE) {
      break;
    }
    throw std::runtime_error(sqlite3_errmsg(db_));
  }

  return records;
}

std::vector<EmbeddingRecord> MetadataStore::load_active_embeddings(std::int64_t collection_id) const {
  std::lock_guard lock(sqlite_mutex());
  Statement stmt(
      db_,
      "SELECT rowid, external_id, embedding_blob, document, metadata_json, is_deleted, created_at, updated_at "
      "FROM embeddings WHERE collection_id = ? AND is_deleted = 0 ORDER BY rowid ASC;");
  sqlite3_bind_int64(stmt.get(), 1, collection_id);

  std::vector<EmbeddingRecord> records;
  while (true) {
    const int rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_ROW) {
      EmbeddingRecord record;
      record.internal_id = sqlite3_column_int64(stmt.get(), 0);
      record.external_id = column_text(stmt.get(), 1);
      record.embedding =
          decode_embedding_blob(sqlite3_column_blob(stmt.get(), 2), sqlite3_column_bytes(stmt.get(), 2));
      record.document = column_text(stmt.get(), 3);
      record.metadata_json = column_text(stmt.get(), 4);
      record.is_deleted = sqlite3_column_int(stmt.get(), 5) != 0;
      record.created_at = sqlite3_column_int64(stmt.get(), 6);
      record.updated_at = sqlite3_column_int64(stmt.get(), 7);
      records.push_back(std::move(record));
      continue;
    }
    if (rc == SQLITE_DONE) {
      break;
    }
    throw std::runtime_error(sqlite3_errmsg(db_));
  }

  return records;
}

std::size_t MetadataStore::count_active_embeddings(std::int64_t collection_id) const {
  std::lock_guard lock(sqlite_mutex());
  Statement stmt(db_, "SELECT COUNT(*) FROM embeddings WHERE collection_id = ? AND is_deleted = 0;");
  sqlite3_bind_int64(stmt.get(), 1, collection_id);
  if (sqlite3_step(stmt.get()) != SQLITE_ROW) {
    throw std::runtime_error(sqlite3_errmsg(db_));
  }
  return static_cast<std::size_t>(sqlite3_column_int64(stmt.get(), 0));
}

std::size_t MetadataStore::count_total_embeddings(std::int64_t collection_id) const {
  std::lock_guard lock(sqlite_mutex());
  Statement stmt(db_, "SELECT COUNT(*) FROM embeddings WHERE collection_id = ?;");
  sqlite3_bind_int64(stmt.get(), 1, collection_id);
  if (sqlite3_step(stmt.get()) != SQLITE_ROW) {
    throw std::runtime_error(sqlite3_errmsg(db_));
  }
  return static_cast<std::size_t>(sqlite3_column_int64(stmt.get(), 0));
}

std::optional<std::int64_t> MetadataStore::max_updated_at(std::int64_t collection_id) const {
  std::lock_guard lock(sqlite_mutex());
  Statement stmt(db_, "SELECT MAX(updated_at) FROM embeddings WHERE collection_id = ?;");
  sqlite3_bind_int64(stmt.get(), 1, collection_id);
  if (sqlite3_step(stmt.get()) != SQLITE_ROW) {
    throw std::runtime_error(sqlite3_errmsg(db_));
  }
  if (sqlite3_column_type(stmt.get(), 0) == SQLITE_NULL) {
    return std::nullopt;
  }
  return sqlite3_column_int64(stmt.get(), 0);
}

const std::string& MetadataStore::db_path() const noexcept {
  return db_path_;
}

std::int64_t MetadataStore::now_ms() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

}  // namespace vecdb_lite
