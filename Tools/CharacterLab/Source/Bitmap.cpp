#include "CharacterLab/Bitmap.h"

#include <algorithm>
#include <cstddef>

namespace AeCharacterLab {
  static_assert(sizeof(Rgba) == 4, "Bytes() reads the pixels as packed channels");

  namespace {
    // Posición de un píxel dentro del vector, ya comprobado que está dentro.
    std::size_t Index(int x, int y, int width) {
      return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
    }
  } // namespace

  Bitmap::Bitmap(int width, int height, Rgba fill)
      : width_(std::max(width, 0)), height_(std::max(height, 0)),
        pixels_(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_), fill) {}

  Rgba Bitmap::At(int x, int y) const { return Contains(x, y) ? pixels_[Index(x, y, width_)] : TRANSPARENT_PIXEL; }

  bool Bitmap::Set(int x, int y, Rgba color) {
    if (!Contains(x, y)) {
      return false;
    }
    Rgba &pixel = pixels_[Index(x, y, width_)];
    if (pixel == color) {
      return false;
    }
    pixel = color;
    return true;
  }

  const std::uint8_t *Bitmap::Bytes() const { return reinterpret_cast<const std::uint8_t *>(pixels_.data()); }

  bool Bitmap::Empty() const {
    return std::ranges::all_of(pixels_, [](Rgba pixel) { return pixel.a == 0; });
  }

  Rgba Over(Rgba dst, Rgba src, int opacity) {
    const int level = std::clamp(opacity, 0, 100);
    const int sa = (src.a * level + 50) / 100; // alfa de la capa con su opacidad, redondeado
    if (sa == 0) {
      return dst;
    }
    if (sa == 255) {
      return Rgba{src.r, src.g, src.b, 255};
    }
    const int below = dst.a * (255 - sa); // peso del fondo, escalado por 255
    const int total = sa * 255 + below; // alfa resultante escalado por 255; nunca cero aquí
    const auto channel = [&](int s, int d) { return static_cast<std::uint8_t>((s * sa * 255 + d * below + total / 2) / total); };
    return Rgba{channel(src.r, dst.r), channel(src.g, dst.g), channel(src.b, dst.b), static_cast<std::uint8_t>((total + 127) / 255)};
  }
} // namespace AeCharacterLab
