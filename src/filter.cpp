#include "vecdb_lite/filter.hpp"

#include <stdexcept>

#include "simple_json.hpp"

namespace vecdb_lite {

namespace {

bool compare_values(const MetadataValue& lhs, FilterOperator op, const MetadataValue& rhs) {
  if (lhs.index() != rhs.index()) {
    return false;
  }

  if (const auto* lhs_string = std::get_if<std::string>(&lhs)) {
    const auto& rhs_string = std::get<std::string>(rhs);
    switch (op) {
      case FilterOperator::Eq:
        return *lhs_string == rhs_string;
      case FilterOperator::Ne:
        return *lhs_string != rhs_string;
      case FilterOperator::Gt:
        return *lhs_string > rhs_string;
      case FilterOperator::Lt:
        return *lhs_string < rhs_string;
    }
  }

  if (const auto* lhs_number = std::get_if<double>(&lhs)) {
    const double rhs_number = std::get<double>(rhs);
    switch (op) {
      case FilterOperator::Eq:
        return *lhs_number == rhs_number;
      case FilterOperator::Ne:
        return *lhs_number != rhs_number;
      case FilterOperator::Gt:
        return *lhs_number > rhs_number;
      case FilterOperator::Lt:
        return *lhs_number < rhs_number;
    }
  }

  if (const auto* lhs_bool = std::get_if<bool>(&lhs)) {
    const bool rhs_bool = std::get<bool>(rhs);
    switch (op) {
      case FilterOperator::Eq:
        return *lhs_bool == rhs_bool;
      case FilterOperator::Ne:
        return *lhs_bool != rhs_bool;
      case FilterOperator::Gt:
      case FilterOperator::Lt:
        return false;
    }
  }

  throw std::runtime_error("Unsupported metadata comparison");
}

}  // namespace

Filter& Filter::eq(std::string field, std::string value) {
  conditions_.push_back({std::move(field), FilterOperator::Eq, std::move(value)});
  return *this;
}

Filter& Filter::eq(std::string field, double value) {
  conditions_.push_back({std::move(field), FilterOperator::Eq, value});
  return *this;
}

Filter& Filter::eq(std::string field, bool value) {
  conditions_.push_back({std::move(field), FilterOperator::Eq, value});
  return *this;
}

Filter& Filter::ne(std::string field, std::string value) {
  conditions_.push_back({std::move(field), FilterOperator::Ne, std::move(value)});
  return *this;
}

Filter& Filter::ne(std::string field, double value) {
  conditions_.push_back({std::move(field), FilterOperator::Ne, value});
  return *this;
}

Filter& Filter::ne(std::string field, bool value) {
  conditions_.push_back({std::move(field), FilterOperator::Ne, value});
  return *this;
}

Filter& Filter::gt(std::string field, double value) {
  conditions_.push_back({std::move(field), FilterOperator::Gt, value});
  return *this;
}

Filter& Filter::lt(std::string field, double value) {
  conditions_.push_back({std::move(field), FilterOperator::Lt, value});
  return *this;
}

const std::vector<FilterCondition>& Filter::conditions() const noexcept {
  return conditions_;
}

bool Filter::empty() const noexcept {
  return conditions_.empty();
}

bool matches_filter(const Filter& filter, std::string_view metadata_json) {
  if (filter.empty()) {
    return true;
  }

  MetadataObject metadata = detail::parse_metadata_json(metadata_json);
  for (const auto& condition : filter.conditions()) {
    const auto iter = metadata.find(condition.field);
    if (iter == metadata.end()) {
      return false;
    }
    if (!compare_values(iter->second, condition.op, condition.value)) {
      return false;
    }
  }
  return true;
}

}  // namespace vecdb_lite

