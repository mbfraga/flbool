#include "tester_svg_parser.h"
#include <string>
#include <vector>

void drawCurves(const std::vector<std::string> svgs,
                const std::string &filename, int w = 800, int h = 600) {

  BLImage img(w, h, BL_FORMAT_PRGB32);

  {
    BLContext ctx(img);

    ctx.set_fill_style(BLRgba32(0xFFFFFFFF)); // white background
    ctx.fill_all();

    ctx.set_stroke_width(2.0);
    ctx.set_stroke_style(BLRgba(1.f, 0.f, 0.f, 1.f));

    for (const auto &svg : svgs) {
      auto path = tester::svg_to_path(svg);
      if (path.is_empty()) {
        continue;
      }

      ctx.stroke_path(path);
    }
  }

  BLImageCodec codec;
  codec.find_by_name("PNG");
  std::string fname = filename + ".png";
  img.write_to_file(fname.c_str(), codec);
}

int main() {
  drawCurves({"m 30,30 100,100"}, "test");
  return 0;
}
