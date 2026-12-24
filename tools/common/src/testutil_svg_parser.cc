// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "testutil_svg_parser.h"
#include "testutil_path_traverser.h"

#include <cassert>
#include <format>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <vector>

#include <fl_geometry.h>

namespace testutil {

namespace {

struct SvgPathToken {
  char type;
  std::vector<double> params;
};

class SvgPathTokenizer {
 public:
  std::vector<SvgPathToken> tokenize(std::string_view data) {
    m_data = data;
    m_cursor = 0;
    std::vector<SvgPathToken> tokens;

    while (m_cursor < m_data.length()) {
      skipSeparators();
      if (m_cursor == m_data.length()) {
        break;
      }

      char cmd = m_data[m_cursor];
      if (isCommand(cmd)) {
        m_cursor++;
      } else {
        if (tokens.empty()) {
          throw std::runtime_error("Path starts with a number, not a command.");
        }
        char lastCmd = tokens.back().type;
        if (lastCmd == 'M')
          cmd = 'L';
        else if (lastCmd == 'm')
          cmd = 'l';
        else
          cmd = lastCmd;
      }

      SvgPathToken token{.type = cmd};
      while (true) {
        skipSeparators();
        if (m_cursor == m_data.length()) {
          break;
        }

        char next = m_data[m_cursor];
        if (isCommand(next)) {
          break;
        }

        if (isNumberStart(next)) {
          token.params.push_back(parseNumber());
        } else {
          throw std::runtime_error("Unexpected character in path data: " +
                                   std::string(1, next));
        }
      }
      tokens.push_back(token);
    }
    return tokens;
  }

 private:
  std::string_view m_data;
  size_t m_cursor = 0;

  bool isCommand(char c) const {
    switch (c) {
      case 'M':
      case 'm':
      case 'Z':
      case 'z':
      case 'L':
      case 'l':
      case 'H':
      case 'h':
      case 'V':
      case 'v':
      case 'C':
      case 'c':
      case 'S':
      case 's':
      case 'Q':
      case 'q':
      case 'T':
      case 't':
      case 'A':
      case 'a':
        return true;
      default:
        return false;
    }
  }

  bool isSeparator(char c) const {
    return std::isspace(static_cast<unsigned char>(c)) || c == ',';
  }

  bool isNumberStart(char c) const {
    return std::isdigit(static_cast<unsigned char>(c)) || c == '.' ||
           c == '-' || c == '+';
  }

  void skipSeparators() {
    while (m_cursor < m_data.length() && isSeparator(m_data[m_cursor])) {
      m_cursor++;
    }
  }

  double parseNumber() {
    size_t start = m_cursor;

    if (m_data[m_cursor] == '-' || m_data[m_cursor] == '+') {
      m_cursor++;
    }
    while (m_cursor < m_data.length() &&
           std::isdigit(static_cast<unsigned char>(m_data[m_cursor]))) {
      m_cursor++;
    }
    if (m_cursor < m_data.length() && m_data[m_cursor] == '.') {
      m_cursor++;
      while (m_cursor < m_data.length() &&
             std::isdigit(static_cast<unsigned char>(m_data[m_cursor]))) {
        m_cursor++;
      }
    }
    if (m_cursor < m_data.length() &&
        (m_data[m_cursor] == 'e' || m_data[m_cursor] == 'E')) {
      m_cursor++;
      if (m_cursor < m_data.length() &&
          (m_data[m_cursor] == '-' || m_data[m_cursor] == '+')) {
        m_cursor++;
      }
      while (m_cursor < m_data.length() &&
             std::isdigit(static_cast<unsigned char>(m_data[m_cursor]))) {
        m_cursor++;
      }
    }

    std::string numStr(m_data.substr(start, m_cursor - start));

    size_t processed = 0;
    try {
      return std::stod(numStr, &processed);
    } catch (const std::invalid_argument &) {
      throw std::runtime_error("Invalid number in path data: " + numStr);
    } catch (const std::out_of_range &) {
      throw std::runtime_error("Number out of range in path data: " + numStr);
    }
  }
};

class SvgPathParser {
 public:
  BLPath parse(std::string_view d) {
    m_output.clear();
    m_tokenizer = {};
    m_current = {0, 0};
    m_subpathStart = {0, 0};
    m_lastCubicControl = {0, 0};
    m_lastQuadControl = {0, 0};
    m_lastCmd = 0;

    auto tokens = m_tokenizer.tokenize(d);

    for (const auto &token : tokens) {
      bool relative = std::islower(token.type);
      const auto &p = token.params;
      size_t n = p.size();

      switch (token.type) {
        case 'M':
        case 'm':
          if (n < 2)
            throw std::runtime_error("MoveTo needs 2 parameters");
          m_current = relative ? (m_current + flbool::Point{p[0], p[1]})
                               : flbool::Point{p[0], p[1]};
          m_output.move_to(m_current.x, m_current.y);
          m_subpathStart = m_current;
          for (size_t i = 2; i + 1 < n; i += 2) {
            m_current = relative ? (m_current + flbool::Point{p[i], p[i + 1]})
                                 : flbool::Point{p[i], p[i + 1]};
            m_output.line_to(m_current.x, m_current.y);
          }
          break;

        case 'L':
        case 'l':
          if (n < 2)
            throw std::runtime_error("LineTo needs 2 parameters");
          for (size_t i = 0; i + 1 < n; i += 2) {
            m_current = relative ? (m_current + flbool::Point{p[i], p[i + 1]})
                                 : flbool::Point{p[i], p[i + 1]};
            m_output.line_to(m_current.x, m_current.y);
          }
          break;

        case 'H':
        case 'h':
          if (n < 1)
            throw std::runtime_error("HLineTo needs 1 parameter");
          for (size_t i = 0; i < n; ++i) {
            m_current.x = relative ? (m_current.x + p[i]) : p[i];
            m_output.line_to(m_current.x, m_current.y);
          }
          break;

        case 'V':
        case 'v':
          if (n < 1)
            throw std::runtime_error("VLineTo needs 1 parameter");
          for (size_t i = 0; i < n; ++i) {
            m_current.y = relative ? (m_current.y + p[i]) : p[i];
            m_output.line_to(m_current.x, m_current.y);
          }
          break;

        case 'C':
        case 'c':
          if (n % 6 != 0)
            throw std::runtime_error(
                "CubicBezier needs multiples of 6 parameters");
          for (size_t i = 0; i + 5 < n; i += 6) {
            flbool::Point c1 = relative
                                   ? (m_current + flbool::Point{p[i], p[i + 1]})
                                   : flbool::Point{p[i], p[i + 1]};
            flbool::Point c2 =
                relative ? (m_current + flbool::Point{p[i + 2], p[i + 3]})
                         : flbool::Point{p[i + 2], p[i + 3]};
            flbool::Point end =
                relative ? (m_current + flbool::Point{p[i + 4], p[i + 5]})
                         : flbool::Point{p[i + 4], p[i + 5]};
            m_output.cubic_to(c1.x, c1.y, c2.x, c2.y, end.x, end.y);
            m_lastCubicControl = c2;
            m_current = end;
          }
          break;

        case 'S':
        case 's':
          if (n % 4 != 0)
            throw std::runtime_error(
                "SmoothCubicBezier needs multiples of 4 parameters");
          for (size_t i = 0; i + 3 < n; i += 4) {
            flbool::Point c1;
            if (m_lastCmd == 'C' || m_lastCmd == 'c' || m_lastCmd == 'S' ||
                m_lastCmd == 's') {
              c1 = flbool::reflect(m_current, m_lastCubicControl);
            } else {
              c1 = m_current;
            }
            flbool::Point c2 = relative
                                   ? (m_current + flbool::Point{p[i], p[i + 1]})
                                   : flbool::Point{p[i], p[i + 1]};
            flbool::Point end =
                relative ? (m_current + flbool::Point{p[i + 2], p[i + 3]})
                         : flbool::Point{p[i + 2], p[i + 3]};
            m_output.cubic_to(c1.x, c1.y, c2.x, c2.y, end.x, end.y);
            m_lastCubicControl = c2;
            m_current = end;
          }
          break;

        case 'Q':
        case 'q':
          if (n % 4 != 0)
            throw std::runtime_error(
                "QuadraticBezier needs multiples of 4 parameters");
          for (size_t i = 0; i + 3 < n; i += 4) {
            flbool::Point c = relative
                                  ? (m_current + flbool::Point{p[i], p[i + 1]})
                                  : flbool::Point{p[i], p[i + 1]};
            flbool::Point end =
                relative ? (m_current + flbool::Point{p[i + 2], p[i + 3]})
                         : flbool::Point{p[i + 2], p[i + 3]};
            m_output.quad_to(c.x, c.y, end.x, end.y);
            m_lastQuadControl = c;
            m_current = end;
          }
          break;

        case 'T':
        case 't':
          if (n % 2 != 0)
            throw std::runtime_error(
                "SmoothQuadraticBezier needs multiples of 2 parameters");
          for (size_t i = 0; i + 1 < n; i += 2) {
            flbool::Point c;
            if (m_lastCmd == 'Q' || m_lastCmd == 'q' || m_lastCmd == 'T' ||
                m_lastCmd == 't') {
              c = flbool::reflect(m_current, m_lastQuadControl);
            } else {
              c = m_current;
            }
            flbool::Point end =
                relative ? (m_current + flbool::Point{p[i], p[i + 1]})
                         : flbool::Point{p[i], p[i + 1]};
            m_output.quad_to(c.x, c.y, end.x, end.y);
            m_lastQuadControl = c;
            m_current = end;
          }
          break;

        case 'A':
        case 'a':
          if (n % 7 != 0)
            throw std::runtime_error("Arc needs multiples of 7 parameters");
          for (size_t i = 0; i + 6 < n; i += 7) {
            [[maybe_unused]] flbool::Point r = {p[i], p[i + 1]};
            [[maybe_unused]] double rot = p[i + 2];
            [[maybe_unused]] bool large = (p[i + 3] != 0.0);
            [[maybe_unused]] bool sweep = (p[i + 4] != 0.0);
            [[maybe_unused]] flbool::Point end =
                relative ? (m_current + flbool::Point{p[i + 5], p[i + 6]})
                         : flbool::Point{p[i + 5], p[i + 6]};
            assert(false);
            m_current = end;
          }
          break;

        case 'Z':
        case 'z':
          m_output.close();
          m_current = m_subpathStart;
          break;

        default:
          throw std::runtime_error("Unhandled command type in parser.");
      }
      m_lastCmd = token.type;
    }

    return m_output;
  }

 private:
  SvgPathTokenizer m_tokenizer;
  BLPath m_output;

  flbool::Point m_current{0, 0};
  flbool::Point m_subpathStart{0, 0};
  flbool::Point m_lastCubicControl{0, 0};
  flbool::Point m_lastQuadControl{0, 0};
  char m_lastCmd{0};
};
}  // namespace

std::string path_to_svg(const BLPath &path) {
  std::string buff;

  PathTraverser::traversePath(
      path.view(), [&buff](const PathTraverser::State &state) {
        switch (state.mCmd) {
          case PathTraverser::Cmd::e_NO_OP:
            break;
          case PathTraverser::Cmd::e_FIRST_MOVE_TO:
          case PathTraverser::Cmd::e_MOVE_TO:
            std::format_to(std::back_inserter(buff), " M {} {}", state.mP0.x,
                           state.mP0.y);
            break;
          case PathTraverser::Cmd::e_LINE_TO:
            std::format_to(std::back_inserter(buff), " L {} {}", state.mP1.x,
                           state.mP1.y);
            break;
          case PathTraverser::Cmd::e_QUAD_TO:
            std::format_to(std::back_inserter(buff), " Q {} {} {} {}",
                           state.mP1.x, state.mP1.y, state.mP2.x, state.mP2.y);
            break;
          case PathTraverser::Cmd::e_CUBIC_TO:
            std::format_to(std::back_inserter(buff), " C {} {} {} {} {} {}",
                           state.mP1.x, state.mP1.y, state.mP2.x, state.mP2.y,
                           state.mP3.x, state.mP3.y);
            break;
          case PathTraverser::Cmd::e_CLOSE:
            std::format_to(std::back_inserter(buff), " z");
            break;
        }
      });

  return buff;
}

BLPath svg_to_path(const std::string &path) {
  BLPath p;

  SvgPathParser parser;

  try {
    auto tmp = parser.parse(path);
    std::swap(p, tmp);
  } catch (...) {
    assert(false);
    return p;
  }

  return p;
}

}  // namespace testutil
