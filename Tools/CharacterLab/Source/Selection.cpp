#include "CharacterLab/Selection.h"

#include <algorithm>
#include <cmath>

namespace AeCharacterLab {
  namespace {
    std::size_t Index(int x, int y, int width) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); }
  } // namespace

  Selection::Selection(int width, int height)
      : width_(std::max(width, 0)), height_(std::max(height, 0)), mask_(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_), 0) {}

  Selection Selection::Rectangle(int width, int height, Point corner, Point opposite) {
    Selection selection(width, height);
    const int x0 = std::max(std::min(corner.x, opposite.x), 0);
    const int x1 = std::min(std::max(corner.x, opposite.x), selection.width_ - 1);
    const int y0 = std::max(std::min(corner.y, opposite.y), 0);
    const int y1 = std::min(std::max(corner.y, opposite.y), selection.height_ - 1);
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        selection.mask_[Index(x, y, selection.width_)] = 1;
      }
    }
    return selection;
  }

  Selection Selection::Lasso(int width, int height, const std::vector<Point> &path) {
    Selection selection(width, height);
    if (path.empty()) {
      return selection;
    }
    const auto mark = [&selection](Point point) {
      if (point.x >= 0 && point.y >= 0 && point.x < selection.width_ && point.y < selection.height_) {
        selection.mask_[Index(point.x, point.y, selection.width_)] = 1;
      }
    };
    // El trazo, cerrado con una recta del último punto al primero.
    for (std::size_t i = 0; i < path.size(); ++i) {
      for (const Point point : LinePoints(path[i], path[(i + 1) % path.size()])) {
        mark(point);
      }
    }
    // Lo encerrado: centros de píxel dentro del polígono por la regla par-impar, fila a fila.
    const auto [low, high] = std::ranges::minmax(path, {}, &Point::y);
    for (int y = std::max(low.y, 0); y <= std::min(high.y, selection.height_ - 1); ++y) {
      std::vector<double> crossings;
      for (std::size_t i = 0; i < path.size(); ++i) {
        const Point a = path[i];
        const Point b = path[(i + 1) % path.size()];
        if ((a.y > y) != (b.y > y)) {
          crossings.push_back(a.x + static_cast<double>(y - a.y) * (b.x - a.x) / static_cast<double>(b.y - a.y));
        }
      }
      std::ranges::sort(crossings);
      for (std::size_t i = 0; i + 1 < crossings.size(); i += 2) {
        const int from = std::max(static_cast<int>(std::ceil(crossings[i])), 0);
        const int to = std::min(static_cast<int>(std::floor(crossings[i + 1])), selection.width_ - 1);
        for (int x = from; x <= to; ++x) {
          selection.mask_[Index(x, y, selection.width_)] = 1;
        }
      }
    }
    return selection;
  }

  Selection Selection::Opaque(const Bitmap &image) {
    Selection selection(image.Width(), image.Height());
    for (int y = 0; y < image.Height(); ++y) {
      for (int x = 0; x < image.Width(); ++x) {
        selection.mask_[Index(x, y, selection.width_)] = image.At(x, y).a > 0 ? 1 : 0;
      }
    }
    return selection;
  }

  Selection Selection::Placed(int width, int height, const Bitmap &pixels, Point origin) {
    Selection selection(width, height);
    for (int y = 0; y < pixels.Height(); ++y) {
      for (int x = 0; x < pixels.Width(); ++x) {
        const int cx = origin.x + x;
        const int cy = origin.y + y;
        if (pixels.At(x, y).a > 0 && cx >= 0 && cy >= 0 && cx < selection.width_ && cy < selection.height_) {
          selection.mask_[Index(cx, cy, selection.width_)] = 1;
        }
      }
    }
    return selection;
  }

  bool Selection::Contains(int x, int y) const {
    return x >= 0 && y >= 0 && x < width_ && y < height_ && mask_[Index(x, y, width_)] != 0;
  }

  bool Selection::Empty() const {
    return std::ranges::none_of(mask_, [](std::uint8_t value) { return value != 0; });
  }

  std::optional<Area> Selection::Bounds() const {
    int x0 = width_, y0 = height_, x1 = -1, y1 = -1;
    for (int y = 0; y < height_; ++y) {
      for (int x = 0; x < width_; ++x) {
        if (mask_[Index(x, y, width_)] != 0) {
          x0 = std::min(x0, x);
          y0 = std::min(y0, y);
          x1 = std::max(x1, x);
          y1 = std::max(y1, y);
        }
      }
    }
    if (x1 < 0) {
      return std::nullopt;
    }
    return Area{x0, y0, x1 - x0 + 1, y1 - y0 + 1};
  }

  std::vector<std::pair<Point, Point>> Selection::Outline() const {
    std::vector<std::pair<Point, Point>> edges;
    for (int y = 0; y < height_; ++y) {
      for (int x = 0; x < width_; ++x) {
        if (mask_[Index(x, y, width_)] == 0) {
          continue;
        }
        if (!Contains(x, y - 1)) {
          edges.push_back({{x, y}, {x + 1, y}});
        }
        if (!Contains(x, y + 1)) {
          edges.push_back({{x, y + 1}, {x + 1, y + 1}});
        }
        if (!Contains(x - 1, y)) {
          edges.push_back({{x, y}, {x, y + 1}});
        }
        if (!Contains(x + 1, y)) {
          edges.push_back({{x + 1, y}, {x + 1, y + 1}});
        }
      }
    }
    return edges;
  }

  Bitmap Apply(const Bitmap &image, Transform transform) {
    const int w = image.Width();
    const int h = image.Height();
    switch (transform) {
    case Transform::RotateRight: {
      Bitmap result(h, w); // en el sentido de las agujas del reloj: (x, y) pasa a (h − 1 − y, x)
      for (int y = 0; y < w; ++y) {
        for (int x = 0; x < h; ++x) {
          result.Set(x, y, image.At(y, h - 1 - x));
        }
      }
      return result;
    }
    case Transform::RotateLeft: {
      Bitmap result(h, w); // al contrario: (x, y) pasa a (y, w − 1 − x)
      for (int y = 0; y < w; ++y) {
        for (int x = 0; x < h; ++x) {
          result.Set(x, y, image.At(w - 1 - y, x));
        }
      }
      return result;
    }
    case Transform::RotateHalf:
    case Transform::FlipHorizontal:
    case Transform::FlipVertical: {
      Bitmap result(w, h);
      for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
          const int sx = transform == Transform::FlipVertical ? x : w - 1 - x;
          const int sy = transform == Transform::FlipHorizontal ? y : h - 1 - y;
          result.Set(x, y, image.At(sx, sy));
        }
      }
      return result;
    }
    case Transform::ScaleDouble:
    case Transform::ScaleTriple: {
      const int factor = transform == Transform::ScaleDouble ? 2 : 3;
      Bitmap result(w * factor, h * factor);
      for (int y = 0; y < h * factor; ++y) {
        for (int x = 0; x < w * factor; ++x) {
          result.Set(x, y, image.At(x / factor, y / factor));
        }
      }
      return result;
    }
    case Transform::ScaleHalf: {
      Bitmap result((w + 1) / 2, (h + 1) / 2); // el píxel de arriba a la izquierda de cada bloque de 2×2
      for (int y = 0; y < result.Height(); ++y) {
        for (int x = 0; x < result.Width(); ++x) {
          result.Set(x, y, image.At(2 * x, 2 * y));
        }
      }
      return result;
    }
    }
    return image;
  }

  std::optional<Floating> Transformed(const Floating &floating, Transform transform) {
    const int factor = transform == Transform::ScaleTriple ? 3 : transform == Transform::ScaleDouble ? 2 : 1;
    if (std::max(floating.pixels.Width(), floating.pixels.Height()) * factor > MAX_FLOATING_SIDE) {
      return std::nullopt;
    }
    Floating result{Apply(floating.pixels, transform), floating.origin};
    result.origin.x += (floating.pixels.Width() - result.pixels.Width()) / 2;
    result.origin.y += (floating.pixels.Height() - result.pixels.Height()) / 2;
    return result;
  }

  Floating Lift(const Bitmap &layer, const Selection &selection) {
    const std::optional<Area> bounds = selection.Bounds();
    if (!bounds) {
      return Floating{};
    }
    Floating floating{Bitmap(bounds->width, bounds->height), {bounds->x, bounds->y}};
    for (int y = 0; y < bounds->height; ++y) {
      for (int x = 0; x < bounds->width; ++x) {
        if (selection.Contains(bounds->x + x, bounds->y + y)) {
          floating.pixels.Set(x, y, layer.At(bounds->x + x, bounds->y + y));
        }
      }
    }
    return floating;
  }
} // namespace AeCharacterLab
