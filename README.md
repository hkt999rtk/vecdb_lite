# vecdb_lite

`vecdb_lite` is a single-process embedded vector database built in C++20. SQLite stores collections, documents, metadata, and the source-of-truth embeddings. `hnswlib` provides ANN search.

## Features

- Collection management with fixed dimension and metric
- Upsert by `external_id`
- Soft delete
- ANN query with metadata filtering
- Snapshot persistence and rebuild from SQLite
- Unit and integration tests
- Coverage target with line and branch thresholds

## Build

Initialize the submodule first:

```bash
git submodule update --init --recursive
```

Standard build and test flow:

```bash
cmake -S . -B build -DVECDB_LITE_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Coverage flow:

```bash
python3 -m pip install gcovr
cmake -S . -B build-coverage -DVECDB_LITE_BUILD_TESTS=ON -DVECDB_LITE_ENABLE_COVERAGE=ON
cmake --build build-coverage
cmake --build build-coverage --target coverage
```

Coverage artifacts:

- HTML: `build-coverage/coverage/index.html`
- XML: `build-coverage/coverage/coverage.xml`
- Text summary: `build-coverage/coverage/coverage.txt`

## Example

```cpp
#include <vecdb_lite/filter.hpp>
#include <vecdb_lite/mini_vector_db.hpp>

int main() {
    vecdb_lite::MiniVectorDB db("data");
    db.create_collection("docs", 3, vecdb_lite::Metric::Cosine);

    std::vector<float> first{1.0f, 0.0f, 0.0f};
    std::vector<float> second{0.0f, 1.0f, 0.0f};

    db.add("docs", "doc_1", first, "hello", R"({"lang":"en","rank":1})");
    db.add("docs", "doc_2", second, "world", R"({"lang":"zh","rank":2})");

    vecdb_lite::Filter filter;
    filter.eq("lang", std::string("en"));

    auto results = db.query("docs", first, 5, filter);
    return results.empty() ? 1 : 0;
}
```

## Notes

- SQLite is the source of truth, including stored embeddings as a BLOB column.
- Snapshot files are optional caches and are rebuilt when missing, stale, or corrupted.
- Metadata filtering is evaluated in C++ on top of flat JSON objects.

