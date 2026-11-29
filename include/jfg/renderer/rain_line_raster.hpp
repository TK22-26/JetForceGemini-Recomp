#pragma once
#include <cstdint>
#include <utility>

namespace jfg::rain::spatial {
struct LineArguments {
  std::uint32_t buffer = 0, width = 0, height = 0;
  std::int32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  std::uint32_t color = 0;
};
template<class Visitor>
inline void visit_line_pixels(LineArguments line, Visitor&& visit) {
    // Native clipping rejects the entire line if any endpoint is outside.
    if (std::uint32_t(line.x0)>=line.width || std::uint32_t(line.x1)>=line.width ||
        std::uint32_t(line.y0)>=line.height || std::uint32_t(line.y1)>=line.height)
      return;
    const auto dx = line.x1>=line.x0 ? line.x1-line.x0 : line.x0-line.x1;
    const auto dy = line.y1>=line.y0 ? line.y1-line.y0 : line.y0-line.y1;
    const bool horizontal = dx>dy;
    if ((horizontal && line.x0>=line.x1) || (!horizontal && line.y0>=line.y1)) {
      std::swap(line.x0,line.x1);std::swap(line.y0,line.y1);
    }
    const auto major = horizontal ? dx : dy, minor = horizontal ? dy : dx;
    const auto sign = horizontal ? (line.y1<line.y0 ? -1 : 1)
                                : (line.x1<line.x0 ? -1 : 1);
    std::int32_t error = -(major+1)/2, x = line.x0, y = line.y0;
    for (std::int32_t i=0;i<=major;++i) {
      visit(x,y);
      error += minor;
      if (horizontal) ++x; else ++y;
      if (error>=0) {error-=major;if(horizontal)y+=sign;else x+=sign;}
    }
}
} // namespace jfg::rain::spatial
