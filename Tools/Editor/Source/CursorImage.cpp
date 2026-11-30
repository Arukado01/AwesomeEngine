#include "Editor/CursorImage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace AeEditor {
  namespace {
    constexpr int SUPERSAMPLE = 4; // muestras por lado en cada píxel: suaviza los bordes girados
    constexpr unsigned MARGIN = 1; // píxeles transparentes alrededor del logo
    constexpr float MIN_CURSOR_SIZE = 4.f;
    constexpr float MAX_CURSOR_SIZE = 256.f; // Windows no acepta cursores mayores

    using Color = std::array<float, 4>; // RGBA con el color ya multiplicado por el alfa

    // Giro del cursor con la misma matriz que sf::Transformable: SFML cambia el signo del ángulo porque la Y crece hacia abajo.
    struct Rotation {
      float cosine;
      float sine;

      Rotation() {
        const float angle = -ENGINE_CURSOR_ROTATION * std::numbers::pi_v<float> / 180.f;
        cosine = std::cos(angle);
        sine = std::sin(angle);
      }

      // Del logo sin girar al lienzo; los dos puntos son relativos a la punta.
      sf::Vector2f ToCanvas(sf::Vector2f local) const { return {cosine * local.x + sine * local.y, -sine * local.x + cosine * local.y}; }
      sf::Vector2f ToLocal(sf::Vector2f canvas) const { return {cosine * canvas.x - sine * canvas.y, sine * canvas.x + cosine * canvas.y}; }
    };

    // Reduce (o amplía) una fila o una columna promediando el trozo de origen que cubre cada píxel de destino.
    void Resample(const std::vector<Color> &source, std::size_t sourceLength, std::size_t sourceStride, std::vector<Color> &target,
                  std::size_t targetLength, std::size_t targetStride, std::size_t lines, std::size_t sourceLineStride,
                  std::size_t targetLineStride) {
      const double ratio = static_cast<double>(sourceLength) / static_cast<double>(targetLength);
      for (std::size_t line = 0; line < lines; ++line) {
        for (std::size_t t = 0; t < targetLength; ++t) {
          const double from = static_cast<double>(t) * ratio, to = static_cast<double>(t + 1) * ratio;
          Color sum{};
          const auto last = std::min(sourceLength - 1, static_cast<std::size_t>(std::ceil(to)) - 1);
          for (auto s = static_cast<std::size_t>(from); s <= last; ++s) {
            // Parte del píxel de origen s que cae dentro de [from, to).
            const double weight = std::min(to, static_cast<double>(s + 1)) - std::max(from, static_cast<double>(s));
            const Color &pixel = source[line * sourceLineStride + s * sourceStride];
            for (std::size_t c = 0; c < 4; ++c) {
              sum[c] += pixel[c] * static_cast<float>(weight);
            }
          }
          Color &out = target[line * targetLineStride + t * targetStride];
          for (std::size_t c = 0; c < 4; ++c) {
            out[c] = sum[c] / static_cast<float>(ratio);
          }
        }
      }
    }
  } // namespace

  std::optional<CursorGeometry> MeasureCursor(sf::Vector2u iconSize, float pixelSize) {
    if (iconSize.x == 0 || iconSize.y == 0 || !(pixelSize >= MIN_CURSOR_SIZE) || pixelSize > MAX_CURSOR_SIZE) {
      return std::nullopt;
    }
    const sf::Vector2f icon(iconSize);
    CursorGeometry geometry;
    geometry.drawn = icon * (pixelSize / std::max(icon.x, icon.y));

    // Las cuatro esquinas del logo, medidas desde la punta: el centro de su borde superior.
    const Rotation rotation;
    const float half = geometry.drawn.x / 2.f;
    sf::Vector2f low(0.f, 0.f), high(0.f, 0.f);
    for (const sf::Vector2f corner : {sf::Vector2f(-half, 0.f), sf::Vector2f(half, 0.f), sf::Vector2f(half, geometry.drawn.y), sf::Vector2f(-half, geometry.drawn.y)}) {
      const sf::Vector2f point = rotation.ToCanvas(corner);
      low = {std::min(low.x, point.x), std::min(low.y, point.y)};
      high = {std::max(high.x, point.x), std::max(high.y, point.y)};
    }
    geometry.hotspot = {static_cast<unsigned>(std::ceil(-low.x)) + MARGIN, static_cast<unsigned>(std::ceil(-low.y)) + MARGIN};
    geometry.size = {geometry.hotspot.x + static_cast<unsigned>(std::ceil(high.x)) + MARGIN, geometry.hotspot.y + static_cast<unsigned>(std::ceil(high.y)) + MARGIN};
    return geometry;
  }

  std::optional<CursorImage> BuildCursorImage(const sf::Image &icon, float pixelSize) {
    const std::optional<CursorGeometry> geometry = MeasureCursor(icon.getSize(), pixelSize);
    if (!geometry) {
      return std::nullopt;
    }
    const std::size_t width = icon.getSize().x, height = icon.getSize().y;

    // 1. El icono con el color multiplicado por el alfa: así los píxeles transparentes no tiñen los bordes al promediar.
    std::vector<Color> source(width * height);
    const std::uint8_t *bytes = icon.getPixelsPtr();
    for (std::size_t i = 0; i < source.size(); ++i) {
      const float alpha = static_cast<float>(bytes[i * 4 + 3]) / 255.f;
      source[i] = {static_cast<float>(bytes[i * 4]) / 255.f * alpha, static_cast<float>(bytes[i * 4 + 1]) / 255.f * alpha,
                   static_cast<float>(bytes[i * 4 + 2]) / 255.f * alpha, alpha};
    }

    // 2. Reducido al tamaño del cursor multiplicado por las muestras: primero las filas y después las columnas.
    const auto fineWidth = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(geometry->drawn.x * SUPERSAMPLE)));
    const auto fineHeight = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(geometry->drawn.y * SUPERSAMPLE)));
    std::vector<Color> rows(fineWidth * height);
    Resample(source, width, 1, rows, fineWidth, 1, height, width, fineWidth);
    std::vector<Color> fine(fineWidth * fineHeight);
    Resample(rows, height, fineWidth, fine, fineHeight, fineWidth, fineWidth, 1, 1);

    // 3. Cada píxel del lienzo promedia sus muestras: cada una busca, deshaciendo el giro, qué punto del logo le toca.
    CursorImage image;
    image.size = geometry->size;
    image.hotspot = geometry->hotspot;
    image.pixels.assign(static_cast<std::size_t>(image.size.x) * image.size.y * 4, 0);
    const Rotation rotation;
    const float half = geometry->drawn.x / 2.f;
    const float toFineX = static_cast<float>(fineWidth) / geometry->drawn.x, toFineY = static_cast<float>(fineHeight) / geometry->drawn.y;
    for (unsigned y = 0; y < image.size.y; ++y) {
      for (unsigned x = 0; x < image.size.x; ++x) {
        Color sum{};
        for (int sy = 0; sy < SUPERSAMPLE; ++sy) {
          for (int sx = 0; sx < SUPERSAMPLE; ++sx) {
            const sf::Vector2f canvas(static_cast<float>(x) + (static_cast<float>(sx) + 0.5f) / SUPERSAMPLE - static_cast<float>(image.hotspot.x),
                                      static_cast<float>(y) + (static_cast<float>(sy) + 0.5f) / SUPERSAMPLE - static_cast<float>(image.hotspot.y));
            const sf::Vector2f local = rotation.ToLocal(canvas);
            const float u = (local.x + half) * toFineX, v = local.y * toFineY;
            if (u < 0.f || v < 0.f || u >= static_cast<float>(fineWidth) || v >= static_cast<float>(fineHeight)) {
              continue; // fuera del logo: transparente
            }
            const Color &sample = fine[static_cast<std::size_t>(v) * fineWidth + static_cast<std::size_t>(u)];
            for (std::size_t c = 0; c < 4; ++c) {
              sum[c] += sample[c];
            }
          }
        }
        const float alpha = sum[3] / (SUPERSAMPLE * SUPERSAMPLE);
        if (alpha <= 0.f) {
          continue;
        }
        std::uint8_t *out = &image.pixels[(static_cast<std::size_t>(y) * image.size.x + x) * 4];
        for (std::size_t c = 0; c < 3; ++c) {
          // Se deshace la multiplicación por el alfa: el sistema espera el color tal cual.
          out[c] = static_cast<std::uint8_t>(std::lround(std::clamp(sum[c] / sum[3], 0.f, 1.f) * 255.f));
        }
        out[3] = static_cast<std::uint8_t>(std::lround(std::clamp(alpha, 0.f, 1.f) * 255.f));
      }
    }
    return image;
  }
} // namespace AeEditor
