// Trazado y selección del editor de dibujo (5B.2, Docs 04 §9.1): líneas, formas, pincel, relleno, espejo y transformaciones.
#include "CharacterLab/DrawingDocument.h"
#include "CharacterLab/Raster.h"
#include "CharacterLab/Selection.h"
#include "TestSupport.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <utility>
#include <vector>

namespace {
  using namespace AeCharacterLab;

  constexpr Rgba RED{255, 0, 0, 255};
  constexpr Rgba BLUE{0, 0, 255, 255};

  bool Neighbors(Point a, Point b) { return std::abs(a.x - b.x) <= 1 && std::abs(a.y - b.y) <= 1 && !(a == b); }

  bool Has(const std::vector<Point> &points, Point point) { return std::ranges::find(points, point) != points.end(); }

  // Cada punto de la lista toca al siguiente: una línea sin huecos.
  bool Continuous(const std::vector<Point> &points) {
    for (std::size_t i = 1; i < points.size(); ++i) {
      if (!Neighbors(points[i - 1], points[i])) {
        return false;
      }
    }
    return true;
  }

  void TestLines() {
    EXPECT_TRUE(LinePoints({2, 3}, {2, 3}) == (std::vector<Point>{{2, 3}}));
    EXPECT_TRUE(LinePoints({0, 0}, {4, 0}) == (std::vector<Point>{{0, 0}, {1, 0}, {2, 0}, {3, 0}, {4, 0}}));
    EXPECT_TRUE(LinePoints({0, 0}, {3, 3}) == (std::vector<Point>{{0, 0}, {1, 1}, {2, 2}, {3, 3}}));
    for (const auto &[from, to] : std::vector<std::pair<Point, Point>>{{{0, 0}, {9, 4}}, {{9, 4}, {0, 0}}, {{3, -7}, {-5, 2}}, {{0, 0}, {1, 20}}}) {
      const std::vector<Point> line = LinePoints(from, to);
      EXPECT_TRUE(line.front() == from && line.back() == to && Continuous(line)); // los extremos y sin huecos
      EXPECT_TRUE(line.size() == static_cast<std::size_t>(std::max(std::abs(to.x - from.x), std::abs(to.y - from.y)) + 1));
    }
  }

  void TestShapes() {
    const std::vector<Point> outline = RectanglePoints({3, 1}, {0, 0}, false); // esquinas en cualquier orden
    EXPECT_TRUE(outline.size() == 8 && Has(outline, {0, 0}) && Has(outline, {3, 1}) && Has(outline, {1, 0}));
    EXPECT_TRUE(RectanglePoints({0, 0}, {2, 2}, false).size() == 8 && !Has(RectanglePoints({0, 0}, {2, 2}, false), {1, 1}));
    EXPECT_TRUE(RectanglePoints({0, 0}, {2, 2}, true).size() == 9);
    // Elipses: dentro del rectángulo, tocando sus cuatro lados, simétricas y cerradas; llena es una fila continua por altura.
    for (const auto &[a, b] : std::vector<std::pair<Point, Point>>{{{0, 0}, {0, 0}}, {{0, 0}, {6, 0}}, {{0, 0}, {0, 5}}, {{0, 0}, {9, 6}},
                                                                   {{2, 3}, {13, 12}}, {{10, 10}, {0, 0}}, {{0, 0}, {1, 1}}, {{0, 0}, {31, 15}}}) {
      const std::vector<Point> ring = EllipsePoints(a, b, false);
      const int x0 = std::min(a.x, b.x), x1 = std::max(a.x, b.x), y0 = std::min(a.y, b.y), y1 = std::max(a.y, b.y);
      const bool inside = std::ranges::all_of(ring, [&](Point p) { return p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1; });
      const bool touches = std::ranges::any_of(ring, [&](Point p) { return p.x == x0; }) && std::ranges::any_of(ring, [&](Point p) { return p.x == x1; }) &&
                           std::ranges::any_of(ring, [&](Point p) { return p.y == y0; }) && std::ranges::any_of(ring, [&](Point p) { return p.y == y1; });
      const bool symmetric = std::ranges::all_of(ring, [&](Point p) { return Has(ring, {x0 + x1 - p.x, p.y}) && Has(ring, {p.x, y0 + y1 - p.y}); });
      // Cerrada: cada píxel toca a otros dos. Las de una fila o columna son una recta y sus puntas tocan a uno.
      const bool closed = x1 - x0 < 2 || y1 - y0 < 2 || std::ranges::all_of(ring, [&](Point p) {
        return std::ranges::count_if(ring, [&](Point q) { return Neighbors(p, q); }) >= 2;
      });
      EXPECT_TRUE(inside && touches && symmetric && closed);
      if (!(inside && touches && symmetric && closed)) {
        std::fprintf(stderr, "  elipse (%d,%d)-(%d,%d): dentro %d, toca %d, simétrica %d, cerrada %d\n", a.x, a.y, b.x, b.y, inside, touches, symmetric, closed);
      }
      EXPECT_TRUE(ring == Unique(ring)); // sin píxeles repetidos
      const std::vector<Point> disc = EllipsePoints(a, b, true);
      EXPECT_TRUE(std::ranges::all_of(ring, [&](Point p) { return Has(disc, p); }) && disc.size() >= ring.size());
    }
    EXPECT_TRUE(EllipsePoints({4, 4}, {4, 4}, false) == (std::vector<Point>{{4, 4}}));
  }

  void TestBrush() {
    EXPECT_TRUE(BrushPoints({5, 5}, 1) == (std::vector<Point>{{5, 5}}));
    const std::vector<Point> two = BrushPoints({5, 5}, 2);
    EXPECT_TRUE(two.size() == 4 && Has(two, {5, 5}) && Has(two, {6, 6}) && !Has(two, {4, 4})); // el centro arriba a la izquierda
    const std::vector<Point> three = BrushPoints({5, 5}, 3);
    EXPECT_TRUE(three.size() == 9 && Has(three, {4, 4}) && Has(three, {6, 6}));
    EXPECT_TRUE(BrushPoints({0, 0}, 99).size() == static_cast<std::size_t>(MAX_BRUSH * MAX_BRUSH) && BrushPoints({0, 0}, -3).size() == 1);
  }

  void TestFlood() {
    // Un cuadrado rojo abierto en diagonal: los cuatro vecinos no salen por la esquina, ocho sí saldrían.
    Bitmap image(6, 6);
    for (const Point p : RectanglePoints({1, 1}, {4, 4}, false)) {
      image.Set(p.x, p.y, RED);
    }
    image.Set(4, 4, TRANSPARENT_PIXEL);
    image.Set(5, 5, RED);
    const std::vector<Point> inside = FloodRegion(image, {2, 2});
    EXPECT_TRUE(inside.size() == 4 && Has(inside, {3, 3}) && !Has(inside, {0, 0}));
    const std::vector<Point> outside = FloodRegion(image, {0, 0});
    EXPECT_TRUE(!Has(outside, {2, 2}) && Has(outside, {4, 4}) && Has(outside, {5, 0}));
    EXPECT_TRUE(FloodRegion(image, {1, 1}).size() == 11); // el borde rojo, sin la esquina quitada
    EXPECT_TRUE(FloodRegion(image, {-1, 2}).empty() && FloodRegion(image, {6, 0}).empty());
  }

  void TestMirror() {
    // Eje entre dos columnas (ancho par) y sobre una columna (eje impar): x' = eje×2 − 1 − x en los dos casos.
    EXPECT_TRUE(Mirrored({1, 2}, Symmetry{true, false, 8, 8}) == (std::vector<Point>{{1, 2}, {6, 2}}));
    EXPECT_TRUE(Mirrored({1, 2}, Symmetry{true, false, 7, 8}) == (std::vector<Point>{{1, 2}, {5, 2}}));
    EXPECT_TRUE(Mirrored({3, 2}, Symmetry{true, false, 7, 8}) == (std::vector<Point>{{3, 2}})); // sobre el eje: uno solo
    EXPECT_TRUE(Mirrored({1, 2}, Symmetry{false, true, 8, 8}) == (std::vector<Point>{{1, 2}, {1, 5}}));
    EXPECT_TRUE(Mirrored({1, 2}, Symmetry{true, true, 8, 8}).size() == 4);
    EXPECT_TRUE(Mirrored({1, 2}, Symmetry{}) == (std::vector<Point>{{1, 2}}));
  }

  void TestSelections() {
    const Selection box = Selection::Rectangle(8, 8, {6, 5}, {2, 3});
    EXPECT_TRUE(box.Bounds() == (Area{2, 3, 5, 3}) && box.Contains(6, 5) && !box.Contains(7, 5));
    EXPECT_TRUE(Selection::Rectangle(8, 8, {-5, -5}, {20, 1}).Bounds() == (Area{0, 0, 8, 2})); // recortada al lienzo
    EXPECT_TRUE(Selection(8, 8).Empty() && !Selection(8, 8).Bounds());
    // Lazo: un triángulo; dentro lo encerrado, fuera lo demás, y el trazo incluido.
    const Selection lasso = Selection::Lasso(16, 16, {{2, 2}, {12, 2}, {2, 12}});
    EXPECT_TRUE(lasso.Contains(3, 3) && lasso.Contains(2, 2) && lasso.Contains(12, 2) && lasso.Contains(7, 7) && !lasso.Contains(10, 10) && !lasso.Contains(1, 1));
    Bitmap layer(4, 4);
    layer.Set(1, 1, RED);
    layer.Set(2, 3, BLUE);
    EXPECT_TRUE(Selection::Opaque(layer).Bounds() == (Area{1, 1, 2, 3}));
    const Selection placed = Selection::Placed(4, 4, layer, {2, 0});
    EXPECT_TRUE(placed.Contains(3, 1) && !placed.Contains(1, 1)); // el píxel (2, 3) cae fuera del lienzo
    EXPECT_TRUE(Selection::Rectangle(4, 4, {1, 1}, {2, 2}).Outline().size() == 8); // un cuadrado de 2×2 tiene ocho bordes
    // Levantar: lo elegido en su recuadro, el resto transparente.
    const Floating lifted = Lift(layer, Selection::Rectangle(4, 4, {1, 1}, {2, 2}));
    EXPECT_TRUE(lifted.origin == (Point{1, 1}) && lifted.pixels.Width() == 2 && lifted.pixels.At(0, 0) == RED && lifted.pixels.At(1, 1) == TRANSPARENT_PIXEL);
  }

  void TestTransforms() {
    // Una imagen de 3×2 que distingue las ocho posiciones: A B C / D E F.
    Bitmap image(3, 2);
    const Rgba A{1, 0, 0, 255}, B{2, 0, 0, 255}, C{3, 0, 0, 255}, D{4, 0, 0, 255}, E{5, 0, 0, 255}, F{6, 0, 0, 255};
    image.Set(0, 0, A), image.Set(1, 0, B), image.Set(2, 0, C), image.Set(0, 1, D), image.Set(1, 1, E), image.Set(2, 1, F);
    const auto row = [](const Bitmap &bitmap, int y) {
      std::vector<Rgba> colors;
      for (int x = 0; x < bitmap.Width(); ++x) {
        colors.push_back(bitmap.At(x, y));
      }
      return colors;
    };
    const Bitmap right = Apply(image, Transform::RotateRight); // D A / E B / F C
    EXPECT_TRUE(right.Width() == 2 && right.Height() == 3 && row(right, 0) == (std::vector<Rgba>{D, A}) && row(right, 2) == (std::vector<Rgba>{F, C}));
    const Bitmap left = Apply(image, Transform::RotateLeft); // C F / B E / A D
    EXPECT_TRUE(row(left, 0) == (std::vector<Rgba>{C, F}) && row(left, 2) == (std::vector<Rgba>{A, D}));
    EXPECT_TRUE(row(Apply(image, Transform::RotateHalf), 0) == (std::vector<Rgba>{F, E, D}));
    EXPECT_TRUE(row(Apply(image, Transform::FlipHorizontal), 0) == (std::vector<Rgba>{C, B, A}));
    EXPECT_TRUE(row(Apply(image, Transform::FlipVertical), 0) == (std::vector<Rgba>{D, E, F}));
    EXPECT_TRUE(Apply(Apply(image, Transform::RotateRight), Transform::RotateLeft) == image);
    const Bitmap twice = Apply(image, Transform::ScaleDouble);
    EXPECT_TRUE(twice.Width() == 6 && twice.Height() == 4 && twice.At(1, 1) == A && twice.At(5, 3) == F);
    EXPECT_TRUE(Apply(image, Transform::ScaleTriple).Width() == 9 && Apply(twice, Transform::ScaleHalf) == image);
    // El flotante transformado conserva su centro; uno que pasaría del tope no se escala.
    const std::optional<Floating> turned = Transformed(Floating{image, {10, 10}}, Transform::RotateRight);
    EXPECT_TRUE(turned && turned->origin == (Point{10, 10}) && turned->pixels.Width() == 2);
    const std::optional<Floating> grown = Transformed(Floating{image, {10, 10}}, Transform::ScaleDouble);
    EXPECT_TRUE(grown && grown->origin == (Point{9, 9}));
    EXPECT_FALSE(Transformed(Floating{Bitmap(MAX_FLOATING_SIDE, 1), {}}, Transform::ScaleDouble).has_value());
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestLines();
  TestShapes();
  TestBrush();
  TestFlood();
  TestMirror();
  TestSelections();
  TestTransforms();
  return TestSupport::Result();
}
