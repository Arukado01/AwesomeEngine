#pragma once

#include <cstdint>
#include <vector>

// Imagen RGBA de 8 bits por canal, sin ventana ni OpenGL: la materia de cada capa de un dibujo (Docs 04 §9.2).
namespace AeCharacterLab {
  // Un píxel con alfa directo (sin premultiplicar), como lo guarda un PNG.
  struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 0; // 0: transparente

    bool operator==(const Rgba &) const = default;
  };

  // Sin color: lo que deja el borrador y el fondo de una capa nueva (wingdi.h ya usa TRANSPARENT como macro).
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
    Rgba At(int x, int y) const; // fuera de la imagen: transparente
    bool Set(int x, int y, Rgba color); // true si el píxel cambió; fuera de la imagen no hace nada
    const std::vector<Rgba> &Pixels() const { return pixels_; }
    Rgba *Data() { return pixels_.data(); } // escritura directa, fila a fila: la composición recorre la imagen entera
    const std::uint8_t *Bytes() const; // los canales seguidos, para SFML y los PNG
    bool Empty() const; // todos sus píxeles son transparentes

    bool operator==(const Bitmap &) const = default;
  };

  // Pone src encima de dst con la opacidad de su capa (0–100): fusión normal con enteros, igual en cualquier equipo.
  Rgba Over(Rgba dst, Rgba src, int opacity);
} // namespace AeCharacterLab
