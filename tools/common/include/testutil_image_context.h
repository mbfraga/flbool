// Copyright (C) 2026 Martin Fraga
// This Source Code is subject to the LGPLv3 license.
//
// Author: Martin B. Fraga

#pragma once

#include <blend2d/blend2d.h>

#include <string>

namespace flbool {
struct RawGraph;
}

namespace testutil {

// Just a helper RAII class to wrap some common test functionality
class ImageContext {
 public:
  ImageContext(std::string filename, int imgW, int imgH, int scale = 1)
      : m_img(imgW * std::max(scale, 1),
              imgH * std::max(scale, 1),
              BL_FORMAT_PRGB32),
        m_ctx(m_img),
        m_filename(std::move(filename)) {
    if (m_img) {
      m_ctx.set_fill_style(BLRgba32(0xFFFFFFFF));  // white background
      m_ctx.fill_all();
      m_ctx.set_stroke_width(2.0);
      if (scale > 0) {
        m_ctx.scale(double(scale));
      }
    }
  }

  ~ImageContext() {
    if (m_img && !m_filename.empty()) {
      m_ctx.flush(BL_CONTEXT_FLUSH_SYNC);
      BLImageCodec codec;
      codec.find_by_name("PNG");
      std::string fname = m_filename + ".png";
      m_img.write_to_file(fname.c_str(), codec);
    }
  }

  void set_stroke_width(double sw);
  void stroke_path(const BLPath &path);
  void stroke_circle(BLCircle circ);

  void draw_raw_graph(const flbool::RawGraph &g,
                      bool drawVertices,
                      double scale = 1.0);

 private:
  int m_w = 0;
  int m_h = 0;
  BLImage m_img;
  BLContext m_ctx;
  std::string m_filename;

  size_t m_shape_ct = 0;
};

}  // namespace testutil
