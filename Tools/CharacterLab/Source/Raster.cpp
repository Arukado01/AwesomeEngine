#include "CharacterLab/Raster.h"
#include "CharacterLab/DrawingDocument.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <utility>

namespace AeCharacterLab {
  std::vector<Point> Unique(std::vector<Point> points) {
    std::ranges::sort(points);
    points.erase(std::unique(points.begin(), points.end()), points.end());
    return points;
  }

  std::vector<Point> LinePoints(Point from, Point to) {
    std::vector<Point> points;
    int x = from.x;
    int y = from.y;
    const int dx = std::abs(to.x - from.x);
    const int dy = -std::abs(to.y - from.y);
    const int sx = from.x < to.x ? 1 : -1;
    const int sy = from.y < to.y ? 1 : -1;
    int error = dx + dy;
    while (true) {
      points.push_back({x, y});
      if (x == to.x && y == to.y) {
        break;
      }
      const int twice = 2 * error;
      if (twice >= dy) {
        error += dy;
        x += sx;
      }
      if (twice <= dx) {
        error += dx;
        y += sy;
      }
    }
    return points;
  }

  std::vector<Point> RectanglePoints(Point corner, Point opposite, bool filled) {
    const int x0 = std::min(corner.x, opposite.x);
    const int x1 = std::max(corner.x, opposite.x);
    const int y0 = std::min(corner.y, opposite.y);
    const int y1 = std::max(corner.y, opposite.y);
    std::vector<Point> points;
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        if (filled || y == y0 || y == y1 || x == x0 || x == x1) {
          points.push_back({x, y});
        }
      }
    }
    return points;
  }

  std::vector<Point> EllipsePoints(Point corner, Point opposite, bool filled) {
    // Elipse dentro de un rectángulo de A. Zingl («A Rasterizing Algorithm for Drawing Curves», 2012), con enteros de 64 bits.
    std::int64_t x0 = corner.x;
    std::int64_t y0 = corner.y;
    std::int64_t x1 = opposite.x;
    std::int64_t y1 = opposite.y;
    std::int64_t a = std::abs(x1 - x0);
    const std::int64_t b = std::abs(y1 - y0);
    std::int64_t b1 = b & 1;
    std::int64_t dx = 4 * (1 - a) * b * b;
    std::int64_t dy = 4 * (b1 + 1) * a * a;
    std::int64_t error = dx + dy + b1 * a * a;
    if (x0 > x1) {
      x0 = x1;
      x1 += a;
    }
    if (y0 > y1) {
      y0 = y1;
    }
    y0 += (b + 1) / 2;
    y1 = y0 - b1;
    a *= 8 * a;
    b1 = 8 * b * b;
    std::vector<Point> outline;
    const auto put = [&outline](std::int64_t x, std::int64_t y) { outline.push_back({static_cast<int>(x), static_cast<int>(y)}); };
    do {
      put(x1, y0);
      put(x0, y0);
      put(x0, y1);
      put(x1, y1);
      const std::int64_t twice = 2 * error;
      if (twice <= dy) {
        ++y0;
        --y1;
        dy += a;
        error += dy;
      }
      if (twice >= dx || 2 * error > dy) {
        ++x0;
        --x1;
        dx += b1;
        error += dx;
      }
    } while (x0 <= x1);
    while (y0 - y1 <= b) {
      // Elipses muy estrechas: el bucle acaba antes de las puntas y se completan aquí, hasta las dos filas extremas.
      put(x0 - 1, y0);
      put(x1 + 1, y0++);
      put(x0 - 1, y1);
      put(x1 + 1, y1--);
    }
    outline = Unique(std::move(outline));
    if (!filled) {
      return outline;
    }
    // Llena: cada fila, del píxel más a la izquierda de su borde al más a la derecha.
    std::map<int, std::pair<int, int>> rows;
    for (const Point &point : outline) {
      const auto [row, inserted] = rows.try_emplace(point.y, point.x, point.x);
      if (!inserted) {
        row->second.first = std::min(row->second.first, point.x);
        row->second.second = std::max(row->second.second, point.x);
      }
    }
    std::vector<Point> points;
    for (const auto &[y, span] : rows) {
      for (int x = span.first; x <= span.second; ++x) {
        points.push_back({x, y});
      }
    }
    return points;
  }

  std::vector<Point> BrushPoints(Point center, int size) {
    const int side = std::clamp(size, 1, MAX_BRUSH);
    const int start = (side - 1) / 2; // con lado par, el centro es el de arriba a la izquierda de los cuatro centrales
    std::vector<Point> points;
    for (int y = 0; y < side; ++y) {
      for (int x = 0; x < side; ++x) {
        points.push_back({center.x - start + x, center.y - start + y});
      }
    }
    return points;
  }

  std::vector<Point> FloodRegion(const Bitmap &image, Point seed) {
    if (!image.Contains(seed.x, seed.y)) {
      return {};
    }
    const Rgba target = image.At(seed.x, seed.y);
    const int width = image.Width();
    std::vector<std::uint8_t> seen(static_cast<std::size_t>(width) * static_cast<std::size_t>(image.Height()), 0);
    const auto index = [width](Point point) { return static_cast<std::size_t>(point.y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(point.x); };
    std::vector<Point> region;
    std::vector<Point> pending{seed};
    seen[index(seed)] = 1;
    while (!pending.empty()) {
      const Point point = pending.back();
      pending.pop_back();
      region.push_back(point);
      // Cuatro vecinos: dos píxeles que solo se tocan en diagonal no se rellenan juntos.
      for (const Point next : {Point{point.x + 1, point.y}, Point{point.x - 1, point.y}, Point{point.x, point.y + 1}, Point{point.x, point.y - 1}}) {
        if (image.Contains(next.x, next.y) && seen[index(next)] == 0 && image.At(next.x, next.y) == target) {
          seen[index(next)] = 1;
          pending.push_back(next);
        }
      }
    }
    return Unique(std::move(region));
  }

  std::vector<Point> Mirrored(Point point, const Symmetry &symmetry) {
    // Reflejo sobre un eje en medios píxeles: x' = eje×2 − 1 − x vale con el eje entre dos columnas o sobre una.
    std::vector<Point> points{point};
    if (symmetry.horizontal) {
      points.push_back({symmetry.axisX2 - 1 - point.x, point.y});
    }
    if (symmetry.vertical) {
      const std::size_t count = points.size();
      for (std::size_t i = 0; i < count; ++i) {
        points.push_back({points[i].x, symmetry.axisY2 - 1 - points[i].y});
      }
    }
    return Unique(std::move(points));
  }
} // namespace AeCharacterLab
