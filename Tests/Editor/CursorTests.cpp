#include "Editor/CursorImage.h"
#include "TestSupport.h"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>

#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <limits>

namespace {
  using AeEditor::CursorImage;

  sf::Color Pixel(const CursorImage &image, unsigned x, unsigned y) {
    const std::size_t at = (static_cast<std::size_t>(y) * image.size.x + x) * 4;
    return sf::Color(image.pixels[at], image.pixels[at + 1], image.pixels[at + 2], image.pixels[at + 3]);
  }

  // Suma del alfa de todos los píxeles, en píxeles enteros: el área que ocupa el logo.
  double Coverage(const CursorImage &image) {
    double sum = 0;
    for (std::size_t at = 3; at < image.pixels.size(); at += 4) {
      sum += image.pixels[at] / 255.0;
    }
    return sum;
  }

  bool BorderIsTransparent(const CursorImage &image) {
    for (unsigned x = 0; x < image.size.x; ++x) {
      if (Pixel(image, x, 0).a != 0 || Pixel(image, x, image.size.y - 1).a != 0) {
        return false;
      }
    }
    for (unsigned y = 0; y < image.size.y; ++y) {
      if (Pixel(image, 0, y).a != 0 || Pixel(image, image.size.x - 1, y).a != 0) {
        return false;
      }
    }
    return true;
  }

  // Píxel del lienzo donde cae un punto del logo sin girar, medido desde la punta (x a la derecha, y hacia abajo).
  sf::Vector2u CanvasPixel(const CursorImage &image, float localX, float localY) {
    const float angle = -AeEditor::ENGINE_CURSOR_ROTATION * 3.14159265f / 180.f; // la misma matriz que sf::Transformable
    const float x = std::cos(angle) * localX + std::sin(angle) * localY;
    const float y = -std::sin(angle) * localX + std::cos(angle) * localY;
    return {static_cast<unsigned>(std::floor(x + static_cast<float>(image.hotspot.x))), static_cast<unsigned>(std::floor(y + static_cast<float>(image.hotspot.y)))};
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // Sin icono o con un tamaño que no es el de un cursor no hay geometría: quien llama se queda con el cursor del sistema.
  {
    EXPECT_FALSE(AeEditor::MeasureCursor({0, 64}, 21.f).has_value());
    EXPECT_FALSE(AeEditor::MeasureCursor({64, 0}, 21.f).has_value());
    EXPECT_FALSE(AeEditor::MeasureCursor({64, 64}, 0.f).has_value());
    EXPECT_FALSE(AeEditor::MeasureCursor({64, 64}, 1000.f).has_value());
    EXPECT_FALSE(AeEditor::MeasureCursor({64, 64}, std::numeric_limits<float>::quiet_NaN()).has_value());
    EXPECT_FALSE(AeEditor::BuildCursorImage(sf::Image(), 21.f).has_value());
  }

  // Icono cuadrado a 21 px, el caso del motor: lienzo de 32 x 32 con la punta en (11, 7), como midió el ensayo 4E.2.
  {
    const auto geometry = AeEditor::MeasureCursor({438, 438}, 21.f);
    EXPECT_TRUE(geometry.has_value());
    EXPECT_TRUE(geometry->size == sf::Vector2u(32, 32));
    EXPECT_TRUE(geometry->hotspot == sf::Vector2u(11, 7));
    EXPECT_NEAR(geometry->drawn.x, 21.f, 0.001);
    EXPECT_NEAR(geometry->drawn.y, 21.f, 0.001);
  }

  // Un icono apaisado se reduce por su lado mayor y conserva la proporción.
  {
    const auto geometry = AeEditor::MeasureCursor({200, 100}, 20.f);
    EXPECT_TRUE(geometry.has_value());
    EXPECT_NEAR(geometry->drawn.x, 20.f, 0.001);
    EXPECT_NEAR(geometry->drawn.y, 10.f, 0.001);
    EXPECT_TRUE(geometry->hotspot.x < geometry->size.x && geometry->hotspot.y < geometry->size.y);
  }

  // Cuadrado opaco: el dibujo conserva el área (21 x 21 px), el color y un margen transparente; el giro es el del motor.
  {
    const sf::Image icon({64, 64}, sf::Color(200, 100, 50, 255));
    const auto image = AeEditor::BuildCursorImage(icon, 21.f);
    EXPECT_TRUE(image.has_value());
    EXPECT_TRUE(image->size == sf::Vector2u(32, 32) && image->hotspot == sf::Vector2u(11, 7));
    EXPECT_TRUE(image->pixels.size() == 32u * 32u * 4u);
    EXPECT_NEAR(Coverage(*image), 21.0 * 21.0, 21.0 * 21.0 * 0.01); // los bordes suavizados reparten el área, no la pierden
    EXPECT_TRUE(BorderIsTransparent(*image));

    // Puntos del cuadrado sin girar, medidos desde la punta: bajo la punta, en el centro y cerca de sus esquinas inferiores.
    for (const sf::Vector2f inside : {sf::Vector2f(0.f, 3.f), sf::Vector2f(0.f, 10.5f), sf::Vector2f(-8.f, 18.f), sf::Vector2f(8.f, 18.f), sf::Vector2f(8.f, 3.f)}) {
      const sf::Vector2u at = CanvasPixel(*image, inside.x, inside.y);
      const sf::Color color = Pixel(*image, at.x, at.y);
      EXPECT_TRUE(color.a == 255);
      EXPECT_TRUE(std::abs(color.r - 200) <= 1 && std::abs(color.g - 100) <= 1 && std::abs(color.b - 50) <= 1);
    }
    // Fuera del cuadrado girado no hay nada: encima de la punta y a los lados de ella.
    EXPECT_TRUE(Pixel(*image, image->hotspot.x, image->hotspot.y - 4).a == 0);
    EXPECT_TRUE(Pixel(*image, 1, image->size.y - 2).a == 0);
  }

  // Mitad opaca y mitad transparente: cada mitad cae en su lado del giro y lo transparente no tiñe el borde.
  {
    sf::Image icon({64, 64}, sf::Color(0, 0, 255, 0)); // el azul de los píxeles transparentes no debe aparecer
    for (unsigned y = 0; y < 64; ++y) {
      for (unsigned x = 0; x < 32; ++x) {
        icon.setPixel({x, y}, sf::Color(255, 0, 0, 255));
      }
    }
    const auto image = AeEditor::BuildCursorImage(icon, 21.f);
    EXPECT_TRUE(image.has_value());
    const sf::Vector2u left = CanvasPixel(*image, -5.f, 10.f), right = CanvasPixel(*image, 5.f, 10.f);
    EXPECT_TRUE(Pixel(*image, left.x, left.y) == sf::Color(255, 0, 0, 255));
    EXPECT_TRUE(Pixel(*image, right.x, right.y).a == 0);
    EXPECT_NEAR(Coverage(*image), 21.0 * 10.5, 21.0 * 10.5 * 0.02);
    int tinted = 0; // píxeles visibles con algo de azul
    for (unsigned y = 0; y < image->size.y; ++y) {
      for (unsigned x = 0; x < image->size.x; ++x) {
        const sf::Color color = Pixel(*image, x, y);
        tinted += (color.a > 0 && color.b > 2) ? 1 : 0;
      }
    }
    EXPECT_TRUE(tinted == 0);
  }

  // Un icono transparente da un lienzo vacío, no basura.
  {
    const auto image = AeEditor::BuildCursorImage(sf::Image({16, 16}, sf::Color(255, 255, 255, 0)), 21.f);
    EXPECT_TRUE(image.has_value());
    EXPECT_NEAR(Coverage(*image), 0.0, 0.0001);
  }

  // El icono real del motor: mismo lienzo y misma punta que el cursor del juego, con dibujo y margen; siempre el mismo resultado.
  {
    sf::Image icon;
    EXPECT_TRUE(icon.loadFromFile(AE_TEST_ICON_PATH));
    const auto image = AeEditor::BuildCursorImage(icon, AeEditor::ENGINE_CURSOR_SIZE);
    EXPECT_TRUE(image.has_value());
    const auto geometry = AeEditor::MeasureCursor(icon.getSize(), AeEditor::ENGINE_CURSOR_SIZE);
    EXPECT_TRUE(geometry.has_value() && image->size == geometry->size && image->hotspot == geometry->hotspot);
    EXPECT_TRUE(image->size.x <= 48 && image->size.y <= 48);
    EXPECT_TRUE(Coverage(*image) > 40.0); // hay logo que ver
    EXPECT_TRUE(BorderIsTransparent(*image));
    bool nearTip = false; // hay dibujo junto a la punta: el clic cae donde se ve la A
    for (int dy = 0; dy <= 4; ++dy) {
      for (int dx = -2; dx <= 3; ++dx) {
        nearTip = nearTip || Pixel(*image, static_cast<unsigned>(static_cast<int>(image->hotspot.x) + dx), static_cast<unsigned>(static_cast<int>(image->hotspot.y) + dy)).a > 96;
      }
    }
    EXPECT_TRUE(nearTip);
    const auto again = AeEditor::BuildCursorImage(icon, AeEditor::ENGINE_CURSOR_SIZE);
    EXPECT_TRUE(again.has_value() && again->pixels == image->pixels);

    // Al doble de escala el cursor crece el doble, con la punta en proporción.
    const auto doubled = AeEditor::BuildCursorImage(icon, AeEditor::ENGINE_CURSOR_SIZE * 2.f);
    EXPECT_TRUE(doubled.has_value());
    EXPECT_NEAR(doubled->size.x, image->size.x * 2.0, 4.0);
    EXPECT_NEAR(doubled->hotspot.x, image->hotspot.x * 2.0, 3.0);
    EXPECT_NEAR(Coverage(*doubled), Coverage(*image) * 4.0, Coverage(*image) * 4.0 * 0.05);
  }

  return TestSupport::Result();
}
