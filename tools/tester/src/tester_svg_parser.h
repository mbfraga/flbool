#pragma once

#include <blend2d/blend2d.h>
#include <string>

namespace tester {

std::string path_to_svg(const BLPath& path);

BLPath svg_to_path(const std::string &path);

}
