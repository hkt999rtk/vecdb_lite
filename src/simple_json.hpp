#pragma once

#include <cctype>
#include <stdexcept>
#include <string>
#include <string_view>

#include "vecdb_lite/types.hpp"

namespace vecdb_lite::detail {

class SimpleJsonParser {
 public:
  explicit SimpleJsonParser(std::string_view input) : input_(input) {}

  MetadataObject parse_object() {
    MetadataObject result;
    skip_ws();
    expect('{');
    skip_ws();
    if (peek() == '}') {
      advance();
      skip_ws();
      ensure_finished();
      return result;
    }

    while (true) {
      skip_ws();
      std::string key = parse_string();
      skip_ws();
      expect(':');
      skip_ws();
      result.emplace(std::move(key), parse_value());
      skip_ws();
      if (peek() == ',') {
        advance();
        continue;
      }
      if (peek() == '}') {
        advance();
        break;
      }
      throw std::runtime_error("Invalid metadata JSON object");
    }

    skip_ws();
    ensure_finished();
    return result;
  }

 private:
  MetadataValue parse_value() {
    const char ch = peek();
    if (ch == '"') {
      return parse_string();
    }
    if (ch == '-' || std::isdigit(static_cast<unsigned char>(ch))) {
      return parse_number();
    }
    if (starts_with("true")) {
      pos_ += 4;
      return true;
    }
    if (starts_with("false")) {
      pos_ += 5;
      return false;
    }
    throw std::runtime_error("Unsupported metadata value");
  }

  std::string parse_string() {
    expect('"');
    std::string result;
    while (pos_ < input_.size()) {
      const char ch = advance();
      if (ch == '"') {
        return result;
      }
      if (ch == '\\') {
        const char escaped = advance();
        switch (escaped) {
          case '"':
          case '\\':
          case '/':
            result.push_back(escaped);
            break;
          case 'b':
            result.push_back('\b');
            break;
          case 'f':
            result.push_back('\f');
            break;
          case 'n':
            result.push_back('\n');
            break;
          case 'r':
            result.push_back('\r');
            break;
          case 't':
            result.push_back('\t');
            break;
          default:
            throw std::runtime_error("Unsupported escape sequence");
        }
        continue;
      }
      result.push_back(ch);
    }
    throw std::runtime_error("Unterminated JSON string");
  }

  double parse_number() {
    const std::size_t start = pos_;
    if (peek() == '-') {
      advance();
    }
    consume_digits();
    if (peek() == '.') {
      advance();
      consume_digits();
    }
    if (peek() == 'e' || peek() == 'E') {
      advance();
      if (peek() == '+' || peek() == '-') {
        advance();
      }
      consume_digits();
    }
    return std::stod(std::string(input_.substr(start, pos_ - start)));
  }

  void consume_digits() {
    if (!std::isdigit(static_cast<unsigned char>(peek()))) {
      throw std::runtime_error("Expected digit in JSON number");
    }
    while (std::isdigit(static_cast<unsigned char>(peek()))) {
      advance();
    }
  }

  void skip_ws() {
    while (pos_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[pos_]))) {
      ++pos_;
    }
  }

  bool starts_with(std::string_view prefix) const {
    return input_.substr(pos_, prefix.size()) == prefix;
  }

  char peek() const {
    if (pos_ >= input_.size()) {
      return '\0';
    }
    return input_[pos_];
  }

  char advance() {
    if (pos_ >= input_.size()) {
      throw std::runtime_error("Unexpected end of JSON input");
    }
    return input_[pos_++];
  }

  void expect(char expected) {
    if (advance() != expected) {
      throw std::runtime_error("Unexpected JSON token");
    }
  }

  void ensure_finished() const {
    if (pos_ != input_.size()) {
      throw std::runtime_error("Trailing JSON content");
    }
  }

  std::string_view input_;
  std::size_t pos_{0};
};

inline MetadataObject parse_metadata_json(std::string_view json) {
  return SimpleJsonParser(json).parse_object();
}

}  // namespace vecdb_lite::detail

