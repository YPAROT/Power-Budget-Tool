// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "domain/custom_law.h"

#include <cctype>
#include <charconv>
#include <cmath>

namespace pbt::domain {
namespace {

class Parser {
public:
  Parser(std::string_view expression, double outputPower)
      : text_(expression), outputPower_(outputPower) {}

  std::optional<double> parse() {
    if (text_.empty() || text_.size() > 512)
      return {};
    const auto value = expression(0);
    whitespace();
    if (!valid_ || position_ != text_.size())
      return {};
    return value;
  }

private:
  double expression(int depth) {
    double value = term(depth + 1);
    while (valid_) {
      whitespace();
      if (take('+'))
        value += term(depth + 1);
      else if (take('-'))
        value -= term(depth + 1);
      else
        break;
    }
    return value;
  }

  double term(int depth) {
    double value = factor(depth + 1);
    while (valid_) {
      whitespace();
      if (take('*'))
        value *= factor(depth + 1);
      else if (take('/'))
        value /= factor(depth + 1);
      else
        break;
    }
    return value;
  }

  double factor(int depth) {
    if (depth > 64) {
      valid_ = false;
      return 0;
    }
    whitespace();
    if (take('+'))
      return factor(depth + 1);
    if (take('-'))
      return -factor(depth + 1);
    if (take('(')) {
      const double value = expression(depth + 1);
      whitespace();
      if (!take(')'))
        valid_ = false;
      return value;
    }
    if (text_.substr(position_, 4) == "Pout") {
      position_ += 4;
      return outputPower_;
    }
    return number();
  }

  double number() {
    whitespace();
    if (position_ >= text_.size()) {
      valid_ = false;
      return 0;
    }
    double value{};
    const auto *begin = text_.data() + position_;
    const auto *end = text_.data() + text_.size();
    const auto parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc{} || parsed.ptr == begin ||
        !std::isfinite(value)) {
      valid_ = false;
      return 0;
    }
    position_ += static_cast<std::size_t>(parsed.ptr - begin);
    return value;
  }

  void whitespace() {
    while (position_ < text_.size() &&
           std::isspace(static_cast<unsigned char>(text_[position_])))
      ++position_;
  }

  bool take(char expected) {
    if (position_ < text_.size() && text_[position_] == expected) {
      ++position_;
      return true;
    }
    return false;
  }

  std::string_view text_;
  double outputPower_{};
  std::size_t position_{};
  bool valid_{true};
};

} // namespace

bool validateCustomLawExpression(std::string_view expression) {
  return Parser(expression, 1.23456789).parse().has_value();
}

std::optional<double> evaluateCustomLaw(std::string_view expression,
                                        double outputPower) {
  const auto result = Parser(expression, outputPower).parse();
  if (!result || !std::isfinite(*result))
    return {};
  return result;
}

} // namespace pbt::domain
