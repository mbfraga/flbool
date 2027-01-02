// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#include "../../../include/flbool/fl_boolean_op.h"
#include "testutil_image_context.h"
#include "testutil_path_traverser.h"
#include "testutil_svg_parser.h"

#include <memory>
#include <string>
#include <vector>

namespace {

class SourceBLPath : public flbool::IPathSource {
 public:
  SourceBLPath(const BLPath &path) : m_path(path) {}
  ~SourceBLPath() override {};

  BLPath path() const { return m_path; }

  void stream_to(flbool::IPathSink &sink) const override {
    testutil::PathTraverser::traversePath(
        m_path.view(), [&sink](const testutil::PathTraverser::State &state) {
          switch (state.mCmd) {
            case testutil::PathTraverser::Cmd::e_FIRST_MOVE_TO: {
              case testutil::PathTraverser::Cmd::e_MOVE_TO: {
                sink.move_to(state.mP0.x, state.mP0.y);
                break;
              }
              case testutil::PathTraverser::Cmd::e_LINE_TO: {
                sink.line_to(state.mP1.x, state.mP1.y);
                break;
              }
              case testutil::PathTraverser::Cmd::e_QUAD_TO: {
                sink.quad_to(state.mP1.x, state.mP1.y, state.mP2.x,
                             state.mP2.y);
                break;
              }
              case testutil::PathTraverser::Cmd::e_CUBIC_TO: {
                sink.cubic_to(state.mP1.x, state.mP1.y, state.mP2.x,
                              state.mP2.y, state.mP3.x, state.mP3.y);
                break;
              }
              case testutil::PathTraverser::Cmd::e_CLOSE: {
                sink.close();
                break;
              }
              default:
                break;
            }
          }
        });
  }

 private:
  BLPath m_path;
};

class SinkBLPath : public flbool::IPathSink {
 public:
  SinkBLPath(BLPath &path) : m_path(path) {}
  ~SinkBLPath() override {};

  void move_to(double x, double y) override { m_path.move_to(x, y); }
  void line_to(double x, double y) override { m_path.line_to(x, y); }
  void quad_to(double c0x, double c0y, double x, double y) override {
    m_path.quad_to(c0x, c0y, x, y);
  }
  void cubic_to(double c0x,
                double c0y,
                double c1x,
                double c1y,
                double x,
                double y) override {
    m_path.cubic_to(c0x, c0y, c1x, c1y, x, y);
  }
  void conic_to(double c0x,
                double c0y,
                double x,
                double y,
                double weight) override {
    m_path.conic_to(c0x, c0y, x, y, weight);
  }
  void close() override { m_path.close(); }

 private:
  BLPath &m_path;
};

void drawCurves(const std::vector<std::string> svgs,
                const std::string &filename,
                int w = 800,
                int h = 600) {
  BLImage img(w, h, BL_FORMAT_PRGB32);

  {
    BLContext ctx(img);

    ctx.set_fill_style(BLRgba32(0xFFFFFFFF));  // white background
    ctx.fill_all();

    ctx.set_stroke_width(2.0);
    ctx.set_stroke_style(BLRgba(1.f, 0.f, 0.f, 1.f));

    std::vector<std::unique_ptr<SourceBLPath>> sources;

    for (const auto &svg : svgs) {
      auto path = testutil::svg_to_path(svg);
      if (path.is_empty()) {
        continue;
      }
      ctx.stroke_path(path);
      sources.push_back(std::make_unique<SourceBLPath>(std::move(path)));
    }

    std::vector<const flbool::IPathSource *> sourcesAsPtrs;
    for (const auto &s : sources) {
      sourcesAsPtrs.push_back(s.get());
    }

    BLPath res;
    auto sink = std::make_unique<SinkBLPath>(res);

    flbool::boolean_op(sourcesAsPtrs, flbool::BooleanOptions{}, sink.get());
  }

  BLImageCodec codec;
  codec.find_by_name("PNG");
  std::string fname = filename + ".png";
  img.write_to_file(fname.c_str(), codec);
}

template <bool Circle>
void drawOverlapping(const std::string &filename, int w = 800, int h = 600) {
  BLImage img(w, h, BL_FORMAT_PRGB32);

  {
    BLContext ctx(img);

    ctx.set_fill_style(BLRgba32(0xFFFFFFFF));  // white background
    ctx.fill_all();

    std::vector<std::unique_ptr<SourceBLPath>> sources;

    {
      BLPath c0;
      if constexpr (Circle) {
        c0.add_circle(BLCircle(200, 200, 150));
        c0.add_circle(BLCircle(200, 200, 50),
                      BLGeometryDirection::BL_GEOMETRY_DIRECTION_CCW);
      } else {
        c0.add_box(BLBox(50, 50, 250, 250));
      }
      BLPath c1;
      if constexpr (Circle) {
        c1.add_circle(BLCircle(300, 300, 100));
      } else {
        c1.add_box(BLBox(200, 200, 300, 300));
      }

      sources.push_back(std::make_unique<SourceBLPath>(std::move(c0)));
      sources.push_back(std::make_unique<SourceBLPath>(std::move(c1)));
    }

    std::vector<const flbool::IPathSource *> sourcesAsPtrs;
    for (const auto &s : sources) {
      sourcesAsPtrs.push_back(s.get());
    }

    BLPath res;
    auto sink = std::make_unique<SinkBLPath>(res);

    flbool::boolean_op(sourcesAsPtrs, flbool::BooleanOptions{}, sink.get());

    ctx.set_stroke_width(4.0);
    ctx.set_stroke_style(BLRgba(0.f, 0.f, 1.f, 0.5f));
    ctx.stroke_path(res);
  }

  BLImageCodec codec;
  codec.find_by_name("PNG");
  std::string fname = filename + ".png";
  img.write_to_file(fname.c_str(), codec);
}

/// Shows the colors that `ImageContext` cycles through
void drawColors(const std::string &filename) {
  testutil::ImageContext ctx(filename, 100, 100);
  for (int i = 0; i < 7; ++i) {
    const double pos = (i + 4) * 7.0;
    ctx.stroke_circle(BLCircle(pos, pos, 25));
  }
}

}  // namespace

int main() {
  drawColors("colors");
  drawCurves({"m 30,30 100,100"}, "test");
  drawOverlapping<true>("circles");
  drawOverlapping<false>("squares");
  return 0;
}
