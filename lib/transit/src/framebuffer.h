#pragma once
#include <cstdint>
#include <vector>

namespace transit {
using Color = uint32_t; // RGB888; driver chooses its physical representation.
class Framebuffer {
public:
  Framebuffer(int width, int height);
  int width() const { return width_; }
  int height() const { return height_; }
  void clear(Color color = 0);
  void pixel(int x, int y, Color color);
  Color pixel(int x, int y) const;
  void rect(int x, int y, int width, int height, Color color);

private:
  int width_, height_;
  std::vector<Color> pixels_;
};
// Map only the physical output. Logical frames remain in design coordinates.
template <typename WritePixel>
void outputPixels(const Framebuffer &frame, uint8_t orientation, WritePixel write) {
  const int width = frame.width(), height = frame.height();
  const bool rotated = orientation == 180;
  const int step = rotated ? -1 : 1;
  int py = rotated ? height - 1 : 0;
  for (int y = 0; y < height; ++y, py += step) {
    int px = rotated ? width - 1 : 0;
    for (int x = 0; x < width; ++x, px += step)
      write(px, py, frame.pixel(x, y));
  }
}
class DisplayDriver {
public:
  virtual ~DisplayDriver() = default;
  virtual bool begin() = 0;
  virtual void present(const Framebuffer &frame, uint8_t brightness) = 0;
};
} // namespace transit
