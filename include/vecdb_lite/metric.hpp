#pragma once

#include <stdexcept>
#include <string>
#include <string_view>

namespace vecdb_lite {

enum class Metric {
  Cosine,
  L2,
};

inline std::string to_string(Metric metric) {
  switch (metric) {
    case Metric::Cosine:
      return "cosine";
    case Metric::L2:
      return "l2";
  }
  throw std::invalid_argument("Unsupported metric");
}

inline Metric metric_from_string(std::string_view value) {
  if (value == "cosine") {
    return Metric::Cosine;
  }
  if (value == "l2") {
    return Metric::L2;
  }
  throw std::invalid_argument("Unknown metric string");
}

}  // namespace vecdb_lite

