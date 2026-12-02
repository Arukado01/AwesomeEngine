#pragma once

#include <cstdint>
#include <vector>

// Imagen RGBA de 8 bits sin ventana ni OpenGL.
namespace AeCharacterLab {
  // Píxel con alfa sin premultiplicar, como en PNG.
  struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 0; // 0 es transparente

    bool operator==(const Rgba &) const = default;
  };

  // Píxel vacío, sin TRANSPARENT por la macro de wingdi.h.
  inline constexpr Rgba TRANSPARENT_PIXEL{0, 0, 0, 0};

  class Bitmap {
  private:
    int width_ = 0;
    int height_ = 0;
    std::vector<Rgba> pixels_; // fila a fila, de arriba abajo

  public:
    Bitmap() = default;
    Bitmap(int width, int height, Rgba fill = TRANSPARENT_PIXEL); // tamaños negativos cuentan como cero

    int Width() const { return width_; }
    int Height() const { return height_; }
    bool Contains(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }
    Rgba At(int x, int y) const; // fuera de la imagen, transparente
    bool Set(int x, int y, Rgba color); // true si cambió, fuera no hace nada
    const std::vector<Rgba> &Pixels() const { return pixels_; }
    Rgba *Data() { return pixels_.data(); } // acceso directo para recorrer la imagen
    const std::uint8_t *Bytes() const; // los canales seguidos, para SFML y los PNG
    bool Empty() const; // todos sus píxeles son transparentes

    bool operator==(const Bitmap &) const = default;
  };

  // Funde src sobre dst con enteros y opacidad 0–100.
  Rgba Over(Rgba dst, Rgba src, int opacity);
} // namespace AeCharacterLab
