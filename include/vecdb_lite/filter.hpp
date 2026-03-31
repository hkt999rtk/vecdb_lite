#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "vecdb_lite/types.hpp"

namespace vecdb_lite {

enum class FilterOperator {
  Eq,
  Ne,
  Gt,
  Lt,
};

struct FilterCondition {
  std::string field;
  FilterOperator op;
  MetadataValue value;
};

class Filter {
 public:
  Filter& eq(std::string field, std::string value);
  Filter& eq(std::string field, double value);
  Filter& eq(std::string field, bool value);
  Filter& ne(std::string field, std::string value);
  Filter& ne(std::string field, double value);
  Filter& ne(std::string field, bool value);
  Filter& gt(std::string field, double value);
  Filter& lt(std::string field, double value);

  [[nodiscard]] const std::vector<FilterCondition>& conditions() const noexcept;
  [[nodiscard]] bool empty() const noexcept;

 private:
  std::vector<FilterCondition> conditions_;
};

bool matches_filter(const Filter& filter, std::string_view metadata_json);

}  // namespace vecdb_lite

