#pragma once

#include "engine/core/Types.hpp"

#include <string>
#include <vector>

namespace oc {

struct SoftwareText {
  int x{};
  int y{};
  u32 colorRgb{0xffffffu};
  std::string text;
};

struct SoftwareFrame {
  u32 width{};
  u32 height{};
  std::vector<u32> pixelsRgb;
  std::vector<SoftwareText> text;
};

} // namespace oc

