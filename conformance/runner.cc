// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "boolcases.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <utility>

#ifndef __EMSCRIPTEN__
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace boolcases {

namespace {

namespace fs = std::filesystem;

#ifndef __EMSCRIPTEN__
constexpr unsigned kTimeoutSeconds = 10;
constexpr int kUnsupportedStatus = 3;
#endif
constexpr std::string_view kUnsupported = "unsupported";

struct Outcome {
  std::optional<Path> path;
  std::string error;  ///< Set if there is no path, unless unsupported
  bool unsupported = false;
};

#ifdef __EMSCRIPTEN__

/// WebAssembly has no processes, so a crash or a hang stops the whole run
Outcome run_isolated(const Subject &subject, const Case &c, Op op) {
  try {
    if (const auto path = subject.run(c, op)) {
      return {path, {}};
    }
    return {{}, "the library reported an error"};
  } catch (const Unsupported &) {
    return {{}, {}, true};
  } catch (const std::exception &e) {
    return {{}, std::format("exception: {}", e.what())};
  }
}

#else

/// Runs in a child process, so that a crash or a hang only fails one operation
Outcome run_isolated(const Subject &subject, const Case &c, Op op) {
  // Separates whatever the library prints from the result
  constexpr char kMarker = '\x01';

  int fds[2];
  if (pipe(fds) != 0) {
    throw std::runtime_error("pipe failed");
  }
  std::cout.flush();

  const pid_t pid = fork();
  if (pid < 0) {
    throw std::runtime_error("fork failed");
  }
  if (pid == 0) {
    close(fds[0]);
    dup2(fds[1], STDOUT_FILENO);
    dup2(fds[1], STDERR_FILENO);
    alarm(kTimeoutSeconds);
    int status = 1;
    try {
      if (const auto path = subject.run(c, op)) {
        std::cout << kMarker << to_string(*path);
        status = 0;
      } else {
        std::cout << "the library reported an error";
      }
    } catch (const Unsupported &) {
      status = kUnsupportedStatus;
    } catch (const std::exception &e) {
      std::cout << "exception: " << e.what();
    }
    std::cout.flush();
    std::fflush(nullptr);
    _exit(status);
  }

  close(fds[1]);
  std::string output;
  char buffer[4096];
  for (ssize_t n; (n = read(fds[0], buffer, sizeof buffer)) > 0;) {
    output.append(buffer, size_t(n));
  }
  close(fds[0]);
  int status = 0;
  waitpid(pid, &status, 0);

  if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM) {
    return {{}, std::format("no result within {} s", kTimeoutSeconds)};
  }
  if (WIFEXITED(status) && WEXITSTATUS(status) == kUnsupportedStatus) {
    return {{}, {}, true};
  }
  const auto marker = output.rfind(kMarker);
  if (WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
      marker != std::string::npos) {
    try {
      return {parse_path(std::string_view(output).substr(marker + 1)), {}};
    } catch (const std::runtime_error &e) {
      return {{}, std::format("invalid path: {}", e.what())};
    }
  }
  std::ranges::replace(output, '\n', ' ');
  if (WIFSIGNALED(status)) {
    return {{}, std::format("signal {}: {}", WTERMSIG(status), output)};
  }
  return {{}, output};
}

#endif

using Results = std::map<std::string, std::map<Op, Outcome>, std::less<>>;

struct ResultsFile {
  Results results;
  Fill fill = Fill::NonZero;
};

Op parse_op(std::string_view word) {
  for (auto op : kOps) {
    if (to_string(op) == word) {
      return op;
    }
  }
  throw std::runtime_error(std::format("unknown operation '{}'", word));
}

ResultsFile read_results(const std::string &file) {
  std::ifstream in(file);
  if (!in) {
    throw std::runtime_error(std::format("cannot read {}", file));
  }
  ResultsFile out;
  std::map<Op, Outcome> *current = nullptr;
  std::string line;
  for (int number = 1; std::getline(in, line); ++number) {
    if (line.empty() || line.front() == '#') {
      continue;
    }
    const auto space = std::min(line.find(' '), line.size());
    const auto key = line.substr(0, space);
    const auto value = line.substr(std::min(space + 1, line.size()));
    try {
      if (key == "result-fill") {
        if (value != "nonzero" && value != "evenodd") {
          throw std::runtime_error("expected nonzero or evenodd");
        }
        out.fill = value == "evenodd" ? Fill::EvenOdd : Fill::NonZero;
      } else if (key == "case") {
        current = &out.results[value];
      } else if (!current) {
        throw std::runtime_error("expected 'case <name>' first");
      } else {
        (*current)[parse_op(key)] = value == kUnsupported
                                        ? Outcome{{}, {}, true}
                                        : Outcome{parse_path(value), {}};
      }
    } catch (const std::runtime_error &e) {
      throw std::runtime_error(
          std::format("{}:{}: {}", file, number, e.what()));
    }
  }
  return out;
}

std::string describe(const Issue &issue) {
  if (issue.kind == Issue::Kind::Messy) {
    return std::format(
        "MESSY   stray edge at ({:.6g}, {:.6g}), {:.3g} from "
        "where the outline should be",
        issue.at.x, issue.at.y, issue.distance);
  }
  if (issue.kind == Issue::Kind::Open) {
    return std::format(
        "OPEN    a figure ends at ({:.6g}, {:.6g}), {:.3g} from its start",
        issue.at.x, issue.at.y, issue.distance);
  }
  return std::format(
      "WRONG   ({:.6g}, {:.6g}) should be {}side; the closest "
      "input edge is {:.3g} away",
      issue.at.x, issue.at.y, issue.expected_inside ? "in" : "out",
      issue.distance);
}

struct Options {
  std::vector<std::string> inputs;
  std::string filter;
  std::string svg_dir;
  std::string html_file;
  std::string write_file;
  std::string check_file;
  int random_count = 0;
  int enlarge = 1;
  uint64_t seed = 1;
  bool variants = false;
  bool strict = false;
  bool self_check = false;
  bool export_cases = false;
};

constexpr std::string_view kUsage =
    R"(Usage: {} [options] [<case file or directory>...]

  --filter TEXT    Only cases whose name contains TEXT
  --random COUNT   Also run COUNT random cases. No case files are needed then
  --seed N         Get other random cases, 1 by default
  --variants       Also run swapped, reversed, rotated, scaled, offset versions
  --enlarge N      Make all paths N times as large, with the same tolerances
  --strict         Also fail because of stray edges in otherwise right results
  --svg DIR        Draw every failure to DIR
  --html FILE      Draw every result to a page, failures first
  --write FILE     Also write the results of the library to FILE
  --check FILE     Judge the results in FILE instead of running the library
  --export         Print the selected cases, and exit
  --self-check     Check the areas stated in the cases, and exit
)";

template <typename T>
T parse_integer(const std::string &text, T min) {
  T value{};
  const char *end = text.data() + text.size();
  const auto [last, error] = std::from_chars(text.data(), end, value);
  if (error != std::errc{} || last != end || value < min) {
    throw std::runtime_error(std::format("invalid number '{}'", text));
  }
  return value;
}

Options parse_options(int argc, char **argv) {
  Options out;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    auto value = [&] {
      if (++i == argc) {
        throw std::runtime_error(std::format("{} needs a value", arg));
      }
      return std::string(argv[i]);
    };
    if (arg == "--filter") {
      out.filter = value();
    } else if (arg == "--random") {
      out.random_count = parse_integer<int>(value(), 1);
    } else if (arg == "--seed") {
      out.seed = parse_integer<uint64_t>(value(), 0);
    } else if (arg == "--enlarge") {
      out.enlarge = parse_integer<int>(value(), 1);
    } else if (arg == "--variants") {
      out.variants = true;
    } else if (arg == "--strict") {
      out.strict = true;
    } else if (arg == "--svg") {
      out.svg_dir = value();
    } else if (arg == "--html") {
      out.html_file = value();
    } else if (arg == "--write") {
      out.write_file = value();
    } else if (arg == "--check") {
      out.check_file = value();
    } else if (arg == "--export") {
      out.export_cases = true;
    } else if (arg == "--self-check") {
      out.self_check = true;
    } else if (arg.starts_with("-")) {
      throw std::runtime_error(std::format("unknown option {}", arg));
    } else {
      out.inputs.push_back(arg);
    }
  }
  if (out.inputs.empty() && out.random_count == 0) {
    throw std::runtime_error("no case files given");
  }
  return out;
}

std::vector<Case> load_cases(const Options &options) {
  std::vector<fs::path> files;
  for (const auto &input : options.inputs) {
    if (!fs::is_directory(input)) {
      files.emplace_back(input);
      continue;
    }
    for (const auto &entry : fs::directory_iterator(input)) {
      if (entry.path().extension() == ".cases") {
        files.push_back(entry.path());
      }
    }
  }
  std::ranges::sort(files);

  std::vector<Case> out;
  std::map<std::string, std::string> names;
  auto add = [&](const Case &original) {
    if (const auto [it, added] = names.emplace(original.name, original.file);
        !added) {
      throw std::runtime_error(std::format("case {} is in both {} and {}",
                                           original.name, it->second,
                                           original.file));
    }
    const Case c =
        options.enlarge > 1 ? enlarged(original, options.enlarge) : original;
    const auto all = options.variants ? with_variants(c) : std::vector{c};
    std::ranges::copy_if(all, std::back_inserter(out), [&](const Case &v) {
      return v.name.find(options.filter) != std::string::npos;
    });
  };
  for (const auto &file : files) {
    std::ifstream in(file);
    if (!in) {
      throw std::runtime_error(std::format("cannot read {}", file.string()));
    }
    for (const auto &c : parse_cases(in, file.filename().string())) {
      add(c);
    }
  }
  if (options.random_count > 0) {
    for (const auto &c : random_cases(options.seed, options.random_count)) {
      add(c);
    }
  }
  if (out.empty()) {
    throw std::runtime_error("no cases selected");
  }
  return out;
}

int self_check(const std::vector<Case> &cases) {
  int checked = 0;
  int bad = 0;
  for (const auto &c : cases) {
    const double allowance = area_allowance(c);
    for (const auto &[op, stated] : c.areas) {
      ++checked;
      const double computed = expected_area(c, op);
      if (std::abs(computed - stated) > allowance) {
        ++bad;
        std::cout << std::format("{} {}: stated area {}, computed {:.6g}\n",
                                 c.name, to_string(op), stated, computed);
      }
    }
  }
  std::cout << std::format("{} cases, {} stated areas, {} disagree\n",
                           cases.size(), checked, bad);
  return bad == 0 ? 0 : 1;
}

int judge(const std::vector<Case> &cases,
          const Options &options,
          const Subject &subject) {
  struct Tally {
    int cases = 0;
    int clean_cases = 0;
    int ops = 0;
    int wrong = 0;
    int messy = 0;
    int error = 0;
    int skipped = 0;
  };
  std::map<std::string, Tally> tallies;
  Tally total;

  std::optional<ResultsFile> given;
  if (!options.check_file.empty()) {
    given = read_results(options.check_file);
  }
  const Fill fill = given ? given->fill : subject.result_fill;

  std::ofstream written;
  if (!options.write_file.empty()) {
    written.open(options.write_file);
    if (!written) {
      throw std::runtime_error(
          std::format("cannot write {}", options.write_file));
    }
    written << std::format("result-fill {}\n", to_string(fill));
  }
  if (!options.svg_dir.empty()) {
    fs::create_directories(options.svg_dir);
  }
  std::ofstream html;
  std::vector<ReportRow> rows;
  if (!options.html_file.empty()) {
    html.open(options.html_file);
    if (!html) {
      throw std::runtime_error(
          std::format("cannot write {}", options.html_file));
    }
  }

  for (const auto &c : cases) {
    Tally tally{.cases = 1};
    ReportRow report_row{.test = &c, .results = {}};
    if (written.is_open()) {
      written << std::format("case {}\n", c.name);
    }

    for (auto op : kOps) {
      Outcome outcome;
      if (!given) {
        outcome = run_isolated(subject, c, op);
      } else {
        const auto found = given->results.find(c.name);
        if (found != given->results.end() && found->second.contains(op)) {
          outcome = found->second.at(op);
        } else {
          outcome.error = "no result in file";
        }
      }
      if (outcome.unsupported) {
        ++tally.skipped;
        if (written.is_open()) {
          written << std::format("{} {}\n", to_string(op), kUnsupported);
        }
        report_row.results.push_back({.op = op, .message = "unsupported"});
        continue;
      }
      ++tally.ops;

      std::string message;
      std::optional<Issue> issue;
      if (!outcome.path) {
        ++tally.error;
        message = std::format("ERROR   {}", outcome.error);
      } else {
        if (written.is_open()) {
          written << std::format("{} {}\n", to_string(op),
                                 to_string(*outcome.path));
        }
        issue = verify(c, op, *outcome.path, fill);
        if (!issue) {
          report_row.results.push_back(
              {.op = op, .status = ReportStatus::Clean, .path = *outcome.path});
          continue;
        }
        ++(issue->kind == Issue::Kind::Messy ? tally.messy : tally.wrong);
        message = describe(*issue);
      }

      std::cout << std::format("{} {}\n    {}\n", c.name, to_string(op),
                               message);
      if (!options.svg_dir.empty()) {
        std::ofstream svg(fs::path(options.svg_dir) /
                          std::format("{}.{}.svg", c.name, to_string(op)));
        svg << to_svg(c, outcome.path.value_or(Path{}), fill, issue);
      }
      const auto status = !issue ? ReportStatus::Error
                          : issue->kind == Issue::Kind::Messy
                              ? ReportStatus::Messy
                              : ReportStatus::Wrong;
      report_row.results.push_back({.op = op,
                                    .status = status,
                                    .path = outcome.path.value_or(Path{}),
                                    .issue = issue,
                                    .message = message});
    }
    if (html.is_open()) {
      rows.push_back(std::move(report_row));
    }

    tally.clean_cases = tally.wrong + tally.messy + tally.error == 0;
    if (tally.ops == 0) {
      tally.cases = tally.clean_cases = 0;
    }
    for (auto *sum : {&tallies[c.file], &total}) {
      sum->cases += tally.cases;
      sum->clean_cases += tally.clean_cases;
      sum->ops += tally.ops;
      sum->wrong += tally.wrong;
      sum->messy += tally.messy;
      sum->error += tally.error;
      sum->skipped += tally.skipped;
    }
  }

  auto row = [](std::string_view name, const Tally &t) {
    std::cout << std::format("{:<24}{:>5}/{:<5}{:>6}{:>7}{:>7}{:>7}{:>9}\n",
                             name, t.clean_cases, t.cases, t.ops, t.wrong,
                             t.messy, t.error, t.skipped);
  };
  std::cout << std::format("\n{:<24}{:>11}{:>6}{:>7}{:>7}{:>7}{:>9}\n",
                           given ? "results file" : subject.name, "clean cases",
                           "ops", "wrong", "messy", "error", "skipped");
  for (const auto &[file, tally] : tallies) {
    row(file, tally);
  }
  row("total", total);

  if (html.is_open()) {
    write_html(html, given ? options.check_file : subject.name, fill,
               std::move(rows));
    html.close();
    if (!html) {
      throw std::runtime_error(
          std::format("cannot write {}", options.html_file));
    }
  }

  const int failed =
      total.wrong + total.error + (options.strict ? total.messy : 0);
  return failed == 0 ? 0 : 1;
}

}  // namespace

int run_main(int argc, char **argv, const Subject &subject) {
  try {
    const auto options = parse_options(argc, argv);
    const auto cases = load_cases(options);
    if (options.export_cases) {
      for (const auto &c : cases) {
        std::cout << to_string(c) << '\n';
      }
      return 0;
    }
    return options.self_check ? self_check(cases)
                              : judge(cases, options, subject);
  } catch (const std::exception &e) {
    std::cerr << e.what() << "\n\n"
              << std::vformat(kUsage, std::make_format_args(argv[0]));
    return 2;
  }
}

}  // namespace boolcases
