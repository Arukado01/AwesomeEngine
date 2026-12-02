#pragma once

#include "CharacterLab/Bitmap.h"

#include <compare>
#include <vector>

// Trazado en píxeles enteros sin suavizado.
namespace AeCharacterLab {
  struct Symmetry;

  struct Point {
    int x = 0;
    int y = 0;

    bool operator==(const Point &) const = default;
    auto operator<=>(const Point &) const = default;
  };

  inline constexpr int MAX_BRUSH = 8; // lado máximo del pincel cuadrado, en píxeles

  std::vector<Point> LinePoints(Point from, Point to); // Bresenham sin huecos
  std::vector<Point> RectanglePoints(Point corner, Point opposite, bool filled); // esquinas en cualquier orden
  std::vector<Point> EllipsePoints(Point corner, Point opposite, bool filled); // inscrita en ese rectángulo, simétrica
  std::vector<Point> BrushPoints(Point center, int size); // pincel cuadrado de lado 1–8
  std::vector<Point> FloodRegion(const Bitmap &image, Point seed); // cuatro vecinos y tolerancia cero
  std::vector<Point> Mirrored(Point point, const Symmetry &symmetry); // el punto y sus reflejos activos, sin repetir
  std::vector<Point> Unique(std::vector<Point> points); // sin repetir, cada píxel una vez
} // namespace AeCharacterLab
