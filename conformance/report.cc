// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "boolcases.h"

#include <algorithm>
#include <format>
#include <utility>

namespace boolcases {

namespace {

struct ViewBox {
  Pt min;
  double size;
};

/// Square around the inputs, including their control points
ViewBox view_box(const Case &c) {
  Pt lo{1e300, 1e300}, hi{-1e300, -1e300};
  auto include = [&](Pt p) {
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y)};
  };
  for (const auto *path : {&c.a, &c.b}) {
    for (const auto &cmd : *path) {
      if (cmd.type == 'Q' || cmd.type == 'C') {
        include(cmd.c0);
      }
      if (cmd.type == 'C') {
        include(cmd.c1);
      }
      if (cmd.type != 'Z') {
        include(cmd.p);
      }
    }
  }
  if (lo.x > hi.x) {
    return {{0, 0}, 1}; // Both are empty
  }
  const double size = std::max({hi.x - lo.x, hi.y - lo.y, c.tolerance});
  const double margin = size * 0.05;
  return {{lo.x - margin, lo.y - margin}, size + 2 * margin};
}

/// Zero-length lines, which round caps turn into dots of the same size at any
/// zoom level
std::string vertex_dots(const Path &path) {
  std::string out;
  for (const auto &cmd : path) {
    if (cmd.type != 'Z') {
      out += std::format("M{} {}h0", cmd.p.x, cmd.p.y);
    }
  }
  return out;
}

std::string shapes(const Case &c, const Path &result, Fill result_fill,
                   const std::optional<Issue> &issue, double size) {
  constexpr std::string_view kStroke =
      "stroke-width=\"1.5\" vector-effect=\"non-scaling-stroke\"";
  auto out = std::format(
      "<path class=\"result\" d=\"{}\" fill=\"#8888\" fill-rule=\"{}\" "
      "stroke=\"black\" {}/>\n",
      to_string(result), to_string(result_fill), kStroke);
  out += std::format("<path class=\"input\" d=\"{}\" fill=\"none\" "
                     "stroke=\"blue\" stroke-dasharray=\"6 4\" {}/>\n",
                     to_string(c.a), kStroke);
  out += std::format("<path class=\"input\" d=\"{}\" fill=\"none\" "
                     "stroke=\"orange\" stroke-dasharray=\"4 6\" {}/>\n",
                     to_string(c.b), kStroke);
  out += std::format("<path class=\"vertices\" d=\"{}\" fill=\"none\" "
                     "stroke=\"#c0c\" stroke-width=\"6\" "
                     "stroke-linecap=\"round\" "
                     "vector-effect=\"non-scaling-stroke\"/>\n",
                     vertex_dots(result));
  if (issue) {
    out += std::format("<circle cx=\"{}\" cy=\"{}\" r=\"{}\" fill=\"none\" "
                       "stroke=\"red\" stroke-width=\"3\" "
                       "vector-effect=\"non-scaling-stroke\"/>\n",
                       issue->at.x, issue->at.y, size * 0.02);
  }
  return out;
}

std::string view_box_attribute(const ViewBox &box) {
  return std::format("viewBox=\"{} {} {} {}\"", box.min.x, box.min.y, box.size,
                     box.size);
}

/// For example "4 C, 2 L in 1 figure"
std::string describe_segments(const Path &path) {
  int lines = 0;
  int quads = 0;
  int cubics = 0;
  int figures = 0;
  Pt start, current;
  for (const auto &cmd : path) {
    switch (cmd.type) {
    case 'M':
      ++figures;
      start = cmd.p;
      break;
    case 'L':
      ++lines;
      break;
    case 'Q':
      ++quads;
      break;
    case 'C':
      ++cubics;
      break;
    default:
      // Closing draws a line, unless the figure is back at its start already
      lines += current.x != start.x || current.y != start.y;
    }
    current = cmd.type == 'Z' ? start : cmd.p;
  }
  if (figures == 0) {
    return "empty";
  }
  std::string out;
  for (const auto &[count, type] :
       {std::pair{cubics, 'C'}, std::pair{quads, 'Q'}, std::pair{lines, 'L'}}) {
    if (count > 0) {
      out += std::format("{}{} {}", out.empty() ? "" : ", ", count, type);
    }
  }
  return std::format("{} in {} figure{}", out.empty() ? "nothing" : out,
                     figures, figures == 1 ? "" : "s");
}

std::string escaped(std::string_view text) {
  std::string out;
  for (const char ch : text) {
    switch (ch) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    case '"':
      out += "&quot;";
      break;
    default:
      out += ch;
    }
  }
  return out;
}

std::string_view to_string(ReportStatus status) {
  switch (status) {
  case ReportStatus::Skipped:
    return "skipped";
  case ReportStatus::Clean:
    return "clean";
  case ReportStatus::Messy:
    return "messy";
  case ReportStatus::Wrong:
    return "wrong";
  case ReportStatus::Error:
    return "error";
  }
  return "";
}

ReportStatus worst_status(const ReportRow &row) {
  auto worst = ReportStatus::Skipped;
  for (const auto &result : row.results) {
    worst = std::max(worst, result.status);
  }
  return worst;
}

constexpr std::string_view kStyle = R"(
body { font: 14px system-ui, sans-serif; margin: 0; color: #222; background: #fff }
header { position: sticky; top: 0; z-index: 1; padding: 10px 16px; background: #fff;
  border-bottom: 1px solid #ccc; display: flex; flex-wrap: wrap; gap: 8px 16px;
  align-items: center }
h1 { font-size: 16px; margin: 0 }
section { padding: 12px 16px; border-bottom: 1px solid #ddd;
  content-visibility: auto; contain-intrinsic-size: auto 300px }
h2 { font-size: 15px; margin: 0 }
p { margin: 4px 0; color: #555 }
.results { display: grid; gap: 10px;
  grid-template-columns: repeat(5, minmax(120px, 1fr)) }
figure { margin: 0; min-width: 0; overflow-wrap: anywhere }
figure button { display: block; width: 100%; padding: 0; background: #fff;
  border: 2px solid #ccc; cursor: zoom-in }
figure svg { display: block; width: 100%; aspect-ratio: 1 }
.messy button { border-color: #d90 }
.wrong button, .error button { border-color: #d00 }
.skipped button { opacity: .4 }
.no-inputs .input, .no-vertices .vertices, [hidden] { display: none }
dialog { padding: 12px; border: 1px solid #888 }
dialog svg { display: block; width: min(90vw, 80vh); height: min(90vw, 80vh);
  cursor: grab; touch-action: none }
@media (max-width: 700px) { .results { grid-template-columns: 1fr 1fr } }
)";

constexpr std::string_view kControls = R"(
<label>Name <input id="name" type="search"></label>
<label>Status <select id="status"><option value="">all</option>
<option>clean</option><option>messy</option><option>wrong</option>
<option>error</option><option>skipped</option></select></label>
<label><input id="variants" type="checkbox" checked> variants</label>
<label><input id="inputs" type="checkbox" checked> inputs</label>
<label><input id="vertices" type="checkbox" checked> vertices</label>
<span id="count"></span>
)";

constexpr std::string_view kDialog = R"(
<dialog><p><strong id="caption"></strong> Scroll to zoom, drag to move.
<button id="reset">Reset</button> <button id="close">Close</button></p>
<div id="stage"></div></dialog>
)";

constexpr std::string_view kScript = R"(
const $ = id => document.getElementById(id);
const sections = [...document.querySelectorAll('section')];

function update() {
  const name = $('name').value.trim().toLowerCase();
  const status = $('status').value;
  let shown = 0;
  for (const s of sections) {
    const visible = s.dataset.name.toLowerCase().includes(name) &&
      (!status || s.querySelector('figure.' + status)) &&
      ($('variants').checked || !s.dataset.name.includes('@'));
    s.hidden = !visible;
    shown += visible ? 1 : 0;
  }
  $('count').textContent = `${shown} of ${sections.length} cases shown`;
  document.body.classList.toggle('no-inputs', !$('inputs').checked);
  document.body.classList.toggle('no-vertices', !$('vertices').checked);
}
for (const id of ['name', 'status', 'variants', 'inputs', 'vertices']) {
  $(id).addEventListener('input', update);
}
update();

const dialog = document.querySelector('dialog');
let svg, box, initial;

function setBox(b) {
  box = b;
  svg.setAttribute('viewBox', b.join(' '));
}
function toUser(e) {
  return new DOMPoint(e.clientX, e.clientY)
    .matrixTransform(svg.getScreenCTM().inverse());
}
document.querySelector('main').addEventListener('click', e => {
  const button = e.target.closest('figure button');
  if (!button) return;
  svg = button.querySelector('svg').cloneNode(true);
  initial = svg.getAttribute('viewBox').split(' ').map(Number);
  setBox(initial);
  $('stage').replaceChildren(svg);
  $('caption').textContent = button.getAttribute('aria-label') + '.';
  dialog.showModal();
});
$('stage').addEventListener('wheel', e => {
  e.preventDefault();
  const p = toUser(e);
  const f = Math.exp(Math.max(-100, Math.min(100, e.deltaY)) * 0.003);
  setBox([p.x - (p.x - box[0]) * f, p.y - (p.y - box[1]) * f,
          box[2] * f, box[3] * f]);
}, {passive: false});
let last = null;
$('stage').addEventListener('pointerdown', e => {
  last = [e.clientX, e.clientY];
  $('stage').setPointerCapture(e.pointerId);
});
$('stage').addEventListener('pointermove', e => {
  if (!last) return;
  const scale = box[2] / svg.getBoundingClientRect().width;
  setBox([box[0] - (e.clientX - last[0]) * scale,
          box[1] - (e.clientY - last[1]) * scale, box[2], box[3]]);
  last = [e.clientX, e.clientY];
});
for (const type of ['pointerup', 'pointercancel']) {
  $('stage').addEventListener(type, () => { last = null; });
}
$('reset').addEventListener('click', () => setBox(initial));
$('close').addEventListener('click', () => dialog.close());
)";

} // namespace

std::string to_svg(const Case &c, const Path &result, Fill result_fill,
                   const std::optional<Issue> &issue) {
  const auto box = view_box(c);
  return std::format("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"800\" "
                     "height=\"800\" {}>\n"
                     "<rect x=\"{}\" y=\"{}\" width=\"{}\" height=\"{}\" "
                     "fill=\"white\"/>\n{}</svg>\n",
                     view_box_attribute(box), box.min.x, box.min.y, box.size,
                     box.size, shapes(c, result, result_fill, issue, box.size));
}

void write_html(std::ostream &out, std::string_view title, Fill result_fill,
                std::vector<ReportRow> rows) {
  std::ranges::stable_sort(rows, std::ranges::greater{}, worst_status);

  out << "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
         "<meta name=\"viewport\" content=\"width=device-width\">\n"
      << std::format("<title>Boolean cases: {}</title>\n", escaped(title))
      << "<style>" << kStyle << "</style>\n</head>\n<body>\n"
      << std::format("<header><h1>{}</h1>", escaped(title)) << kControls
      << "</header>\n<main>\n";

  for (const auto &row : rows) {
    const auto &c = *row.test;
    const auto box = view_box(c);
    out << std::format("<section data-name=\"{0}\">\n<h2>{0}</h2>\n",
                       escaped(c.name));
    if (!c.about.empty()) {
      out << std::format("<p>{}</p>\n", escaped(c.about));
    }
    out << std::format("<p>{}. a (blue): {}, {}. b (orange): {}, {}. "
                       "Tolerance {}</p>\n<div class=\"results\">\n",
                       escaped(c.file), describe_segments(c.a),
                       to_string(c.fill_a), describe_segments(c.b),
                       to_string(c.fill_b), c.tolerance);
    for (const auto &result : row.results) {
      const auto status = to_string(result.status);
      out << std::format("<figure class=\"{0}\"><button aria-label=\"{1} {2}\">"
                         "<svg {3}>\n{4}</svg></button>"
                         "<figcaption><strong>{2}</strong> {0}",
                         status, escaped(c.name), to_string(result.op),
                         view_box_attribute(box),
                         shapes(c, result.path, result_fill, result.issue,
                                box.size));
      if (result.status != ReportStatus::Error &&
          result.status != ReportStatus::Skipped) {
        out << "<br>" << describe_segments(result.path);
      }
      if (!result.message.empty()) {
        out << "<br>" << escaped(result.message);
      }
      out << "</figcaption></figure>\n";
    }
    out << "</div>\n</section>\n";
  }
  out << "</main>\n" << kDialog << "<script>" << kScript
      << "</script>\n</body>\n</html>\n";
}

} // namespace boolcases
