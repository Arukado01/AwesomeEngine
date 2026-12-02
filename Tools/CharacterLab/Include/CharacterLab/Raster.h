#pragma once

#include "CharacterLab/Bitmap.h"

#include <compare>
#include <vector>

// Trazado en píxeles enteros para las herramientas de dibujo (Docs 04 §9.1): sin suavizado, igual en cualquier equipo.
namespace AeCharacterLab {
  struct Symmetry;

  struct Point {
    int x = 0;
    int y = 0;

    bool operator==(const Point &) const = default;
    auto operator<=>(const Point &) const = default;
  };

  inline constexpr int MAX_BRUSH = 8; // lado máximo del pincel cuadrado, en píxeles

  std::vector<Point> LinePoints(Point from, Point to); // Bresenham: los dos extremos y sin huecos entre vecinos
  std::vector<Point> RectanglePoints(Point corner, Point opposite, bool filled); // esquinas en cualquier orden
  std::vector<Point> EllipsePoints(Point corner, Point opposite, bool filled); // inscrita en ese rectángulo, simétrica
  std::vector<Point> BrushPoints(Point center, int size); // pincel cuadrado de lado 1–8; con lado par, el centro es el de arriba a la izquierda de los cuatro centrales
  std::vector<Point> FloodRegion(const Bitmap &image, Point seed); // cuatro vecinos y tolerancia cero; vacía fuera de la imagen
  std::vector<Point> Mirrored(Point point, const Symmetry &symmetry); // el punto y sus reflejos activos, sin repetir
  std::vector<Point> Unique(std::vector<Point> points); // ordenados y sin repetir: cada píxel se pinta una vez
} // namespace AeCharacterLab
