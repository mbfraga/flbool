// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

/// Library-agnostic boolean operation cases. Nothing here may depend on flbool:
/// see README.md for the format and for what counts as a correct result.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <istream>
#include <map>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace boolcases {

struct Pt {
  double x = 0;
  double y = 0;
};

/// `type` is one of M L Q C Z. Q uses c0; C uses c0 and c1.
struct Cmd {
  char type;
  Pt c0;
  Pt c1;
  Pt p;
};

using Path = std::vector<Cmd>;

enum struct Op { Union, Intersection, Xor, AMinusB, BMinusA };
/// The winding is positive in a figure with a positive shoelace area, which is
/// clockwise on screen if y points down
enum struct Fill { NonZero, EvenOdd, Positive, Negative };

inline constexpr std::array kOps = {Op::Union, Op::Intersection, Op::Xor,
                                    Op::AMinusB, Op::BMinusA};

struct Case {
  std::string name;
  std::string about;
  std::string file;
  Path a;
  Path b;
  Fill fill_a = Fill::NonZero;
  Fill fill_b = Fill::NonZero;
  /// How far a result may drift from the true one, in the units of the paths
  double tolerance = 0.1;
  /// Independently derived areas, to check the cases and the checker itself
  std::map<Op, double> areas;
};

// format.cc

std::string_view to_string(Op op);
std::string_view to_string(Fill fill);

/// These throw std::runtime_error on malformed input
Path parse_path(std::string_view text);
std::vector<Case> parse_cases(std::istream &in, const std::string &file);

std::string to_string(const Path &path);
std::string to_string(const Case &c);

/// The case itself, followed by versions of it that must behave the same:
/// swapped operands, one operand reversed, rotated, scaled and offset.
std::vector<Case> with_variants(const Case &c);

/// The case with larger paths, but the same tolerance. So curves are flattened
/// into more lines, unlike in the scaled version of `with_variants`.
///
/// Has no stated areas. They would be the same as those of the case, but they
/// are too imprecise for this tolerance, as circles are approximated.
Case enlarged(const Case &c, int factor);

// random.cc

/// The same for the same arguments, on every platform
std::vector<Case> random_cases(uint64_t seed, int count);

// verify.cc

struct Issue {
  enum struct Kind {
    Wrong,  ///< A point is on the wrong side, and not because of tolerance
    Open,   ///< A figure of the result does not end where it starts
    Messy,  ///< The region is right, but there are edges where it has none
  };
  Kind kind;
  Pt at;
  /// To the closest edge that could have excused it. For Open, to the start.
  double distance = 0;
  bool expected_inside = false;  ///< Only for Wrong
};

/// Worst issue of `result`, if any. The first kinds take precedence.
std::optional<Issue> verify(const Case &c,
                            Op op,
                            const Path &result,
                            Fill result_fill);

/// Exact area of the expected region (of the finely flattened input)
double expected_area(const Case &c, Op op);
/// How far `expected_area` may be from the area stated in the case
double area_allowance(const Case &c);

// report.cc

enum struct ReportStatus { Skipped, Clean, Messy, Wrong, Error };

struct ReportResult {
  Op op;
  ReportStatus status = ReportStatus::Skipped;
  Path path = {};
  std::optional<Issue> issue = {};
  std::string message = {};  ///< Empty if clean
};

struct ReportRow {
  const Case *test;
  std::vector<ReportResult> results;
};

/// Standalone drawing of a result on top of its inputs
std::string to_svg(const Case &c,
                   const Path &result,
                   Fill result_fill,
                   const std::optional<Issue> &issue);

/// Self-contained page that draws every result, worst cases first
void write_html(std::ostream &out,
                std::string_view title,
                Fill result_fill,
                std::vector<ReportRow> rows);

// runner.cc

/// Thrown by a subject for something that the library does not claim to do.
/// Counts as skipped instead of as an error.
struct Unsupported : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct Subject {
  std::string name;
  /// Fill rule that the library's results are meant to be drawn with
  Fill result_fill = Fill::NonZero;
  /// Returns nullopt if the library reports an error
  std::function<std::optional<Path>(const Case &, Op)> run;
};

/// Command line for a subject; see README.md
int run_main(int argc, char **argv, const Subject &subject);

}  // namespace boolcases
