// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "boolcases.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <numbers>
#include <set>
#include <stdexcept>
#include <utility>

namespace boolcases {

namespace {

constexpr std::string_view kSpace = " \t\r,";

/// Removes and returns the first word
std::string_view take_word(std::string_view &text) {
  text.remove_prefix(std::min(text.find_first_not_of(kSpace), text.size()));
  const auto word = text.substr(0, text.find_first_of(kSpace));
  text.remove_prefix(word.size());
  return word;
}

std::string_view trim(std::string_view text) {
  text.remove_prefix(std::min(text.find_first_not_of(kSpace), text.size()));
  return text.substr(0, text.find_last_not_of(kSpace) + 1);
}

/// Removes and returns a number, which may be directly followed by a command
double take_number(std::string_view &text) {
  text.remove_prefix(std::min(text.find_first_not_of(kSpace), text.size()));
  double value = 0;
  const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc{} || !std::isfinite(value)) {
    throw std::runtime_error(
        std::format("expected a number at '{}'", text.substr(0, 20)));
  }
  text.remove_prefix(size_t(end - text.data()));
  return value;
}

double parse_number(std::string_view text) {
  const auto value = take_number(text);
  if (!trim(text).empty()) {
    throw std::runtime_error(std::format("unexpected '{}'", text));
  }
  return value;
}

template <typename T, size_t N>
T parse_enum(std::string_view word, const std::array<T, N> &values) {
  for (auto value : values) {
    if (to_string(value) == word) {
      return value;
    }
  }
  throw std::runtime_error(std::format("unknown value '{}'", word));
}

constexpr std::array kFills = {Fill::NonZero, Fill::EvenOdd, Fill::Positive,
                               Fill::Negative};

template <typename Fn>
Path transformed(Path path, Fn fn) {
  for (auto &c : path) {
    c.c0 = fn(c.c0);
    c.c1 = fn(c.c1);
    c.p = fn(c.p);
  }
  return path;
}

/// Same outline, opposite direction. Figures come out closed.
Path reversed(const Path &path) {
  Path out;
  Path figure;
  Pt start;

  auto flush = [&] {
    if (!figure.empty()) {
      out.push_back({'M', {}, {}, figure.back().p});
      for (size_t i = figure.size(); i-- > 0;) {
        auto c = figure[i];
        if (c.type == 'C') {
          std::swap(c.c0, c.c1);
        }
        c.p = i > 0 ? figure[i - 1].p : start;
        out.push_back(c);
      }
      out.push_back({'Z', {}, {}, {}});
    }
    figure.clear();
  };

  for (const auto &c : path) {
    if (c.type == 'M') {
      flush();
      start = c.p;
    } else if (c.type == 'Z') {
      flush();
    } else {
      figure.push_back(c);
    }
  }
  flush();
  return out;
}

Fill flipped(Fill fill) {
  switch (fill) {
    case Fill::Positive:
      return Fill::Negative;
    case Fill::Negative:
      return Fill::Positive;
    default:
      return fill;
  }
}

}  // namespace

std::string_view to_string(Op op) {
  switch (op) {
    case Op::Union:
      return "union";
    case Op::Intersection:
      return "intersection";
    case Op::Xor:
      return "xor";
    case Op::AMinusB:
      return "a-b";
    case Op::BMinusA:
      return "b-a";
  }
  return "?";
}

std::string_view to_string(Fill fill) {
  switch (fill) {
    case Fill::NonZero:
      return "nonzero";
    case Fill::EvenOdd:
      return "evenodd";
    case Fill::Positive:
      return "positive";
    case Fill::Negative:
      return "negative";
  }
  return "?";
}

Path parse_path(std::string_view text) {
  Path path;
  auto point = [&text] {
    const double x = take_number(text);
    const double y = take_number(text);
    return Pt{x, y};
  };

  for (text = trim(text); !text.empty(); text = trim(text)) {
    Cmd c{text.front(), {}, {}, {}};
    text.remove_prefix(1);
    if (path.empty() && c.type != 'M') {
      throw std::runtime_error("a path has to start with M");
    }
    switch (c.type) {
      case 'M':
      case 'L':
        c.p = point();
        break;
      case 'Q':
        c.c0 = point();
        c.p = point();
        break;
      case 'C':
        c.c0 = point();
        c.c1 = point();
        c.p = point();
        break;
      case 'Z':
        break;
      default:
        throw std::runtime_error(
            std::format("unknown path command '{}'", c.type));
    }
    path.push_back(c);
  }
  return path;
}

std::string to_string(const Path &path) {
  std::string out;
  for (const auto &c : path) {
    if (!out.empty()) {
      out += ' ';
    }
    out += c.type;
    if (c.type == 'Q' || c.type == 'C') {
      out += std::format("{} {} ", c.c0.x, c.c0.y);
    }
    if (c.type == 'C') {
      out += std::format("{} {} ", c.c1.x, c.c1.y);
    }
    if (c.type != 'Z') {
      out += std::format("{} {}", c.p.x, c.p.y);
    }
  }
  return out;
}

std::vector<Case> parse_cases(std::istream &in, const std::string &file) {
  std::vector<Case> cases;
  std::set<std::string, std::less<>> names;
  std::string line;

  for (int number = 1; std::getline(in, line); ++number) {
    auto rest = trim(line);
    if (rest.empty() || rest.front() == '#') {
      continue;
    }
    try {
      const auto key = take_word(rest);
      rest = trim(rest);

      if (key == "case") {
        if (rest.empty() || !names.emplace(rest).second) {
          throw std::runtime_error("a case needs a unique name");
        }
        cases.push_back({});
        cases.back().name = rest;
        cases.back().file = file;
        continue;
      }
      if (cases.empty()) {
        throw std::runtime_error("expected 'case <name>' first");
      }

      auto &c = cases.back();
      if (key == "about") {
        c.about += (c.about.empty() ? "" : " ") + std::string(rest);
      } else if (key == "a" || key == "b") {
        auto &path = key == "a" ? c.a : c.b;
        const auto more = parse_path(rest);
        path.insert(path.end(), more.begin(), more.end());
      } else if (key == "fill") {
        const auto operand = take_word(rest);
        if (operand != "a" && operand != "b") {
          throw std::runtime_error("expected 'fill a|b <rule>'");
        }
        (operand == "a" ? c.fill_a : c.fill_b) = parse_enum(trim(rest), kFills);
      } else if (key == "tolerance") {
        c.tolerance = parse_number(rest);
        if (c.tolerance <= 0) {
          throw std::runtime_error("tolerance has to be positive");
        }
      } else if (key == "area") {
        const auto op = parse_enum(take_word(rest), kOps);
        c.areas[op] = parse_number(rest);
      } else {
        throw std::runtime_error(std::format("unknown key '{}'", key));
      }
    } catch (const std::runtime_error &e) {
      throw std::runtime_error(
          std::format("{}:{}: {}", file, number, e.what()));
    }
  }
  return cases;
}

std::string to_string(const Case &c) {
  auto out = std::format("case {}\n", c.name);
  if (!c.about.empty()) {
    out += std::format("about {}\n", c.about);
  }
  out += std::format("a {}\nb {}\n", to_string(c.a), to_string(c.b));
  out += std::format("fill a {}\nfill b {}\ntolerance {}\n",
                     to_string(c.fill_a), to_string(c.fill_b), c.tolerance);
  for (const auto &[op, area] : c.areas) {
    out += std::format("area {} {}\n", to_string(op), area);
  }
  return out;
}

std::vector<Case> with_variants(const Case &c) {
  std::vector<Case> out{c};

  auto add = [&](std::string_view suffix) -> Case & {
    out.push_back(c);
    out.back().name += std::format("@{}", suffix);
    return out.back();
  };

  {
    auto &v = add("swap");
    std::swap(v.a, v.b);
    std::swap(v.fill_a, v.fill_b);
    v.areas.clear();
    for (const auto &[op, area] : c.areas) {
      v.areas[op == Op::AMinusB   ? Op::BMinusA
              : op == Op::BMinusA ? Op::AMinusB
                                  : op] = area;
    }
  }
  {
    // Only one of them, so that shared edges run in opposite directions
    auto &v = add("reverse");
    v.b = reversed(v.b);
    v.fill_b = flipped(v.fill_b);
  }
  {
    // Exactly shared edges are no longer exactly representable
    auto &v = add("rotate");
    const double sin = std::sin(std::numbers::pi / 6);
    const double cos = std::cos(std::numbers::pi / 6);
    auto fn = [&](Pt p) {
      return Pt{p.x * cos - p.y * sin, p.x * sin + p.y * cos};
    };
    v.a = transformed(v.a, fn);
    v.b = transformed(v.b, fn);
  }
  {
    auto &v = add("scale");
    constexpr double kScale = 1000;
    auto fn = [](Pt p) { return Pt{p.x * kScale, p.y * kScale}; };
    v.a = transformed(v.a, fn);
    v.b = transformed(v.b, fn);
    v.tolerance *= kScale;
    for (auto &[op, area] : v.areas) {
      area *= kScale * kScale;
    }
  }
  {
    // Off any round grid, and into negative coordinates
    auto &v = add("offset");
    auto fn = [](Pt p) { return Pt{p.x - 1000.0 / 7, p.y - 1000.0 / 3}; };
    v.a = transformed(v.a, fn);
    v.b = transformed(v.b, fn);
  }
  return out;
}

Case enlarged(const Case &c, int factor) {
  Case out = c;
  out.name += std::format("@{}x", factor);
  auto fn = [factor](Pt p) { return Pt{p.x * factor, p.y * factor}; };
  out.a = transformed(out.a, fn);
  out.b = transformed(out.b, fn);
  out.areas.clear();
  return out;
}

}  // namespace boolcases
