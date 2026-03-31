#include <gtest/gtest.h>

#include "vecdb_lite/filter.hpp"

namespace vecdb_lite {
namespace {

TEST(FilterTest, MatchesFlatJsonObject) {
  Filter filter;
  filter.eq("lang", std::string("en")).gt("rank", 1.0).eq("published", true);

  EXPECT_TRUE(matches_filter(filter, R"({"lang":"en","rank":2,"published":true})"));
  EXPECT_FALSE(matches_filter(filter, R"({"lang":"en","rank":1,"published":true})"));
  EXPECT_FALSE(matches_filter(filter, R"({"lang":"zh","rank":2,"published":true})"));
}

TEST(FilterTest, SupportsInequalityChecks) {
  Filter filter;
  filter.ne("lang", std::string("zh")).lt("rank", 10.0);

  EXPECT_TRUE(matches_filter(filter, R"({"lang":"en","rank":5})"));
  EXPECT_FALSE(matches_filter(filter, R"({"lang":"zh","rank":5})"));
  EXPECT_FALSE(matches_filter(filter, R"({"lang":"en","rank":11})"));
}

TEST(FilterTest, EmptyFilterMatchesEverything) {
  Filter filter;
  EXPECT_TRUE(matches_filter(filter, R"({"lang":"en"})"));
}

TEST(FilterTest, InvalidJsonThrows) {
  Filter filter;
  filter.eq("lang", std::string("en"));
  EXPECT_THROW(matches_filter(filter, R"([1,2,3])"), std::runtime_error);
}

}  // namespace
}  // namespace vecdb_lite

