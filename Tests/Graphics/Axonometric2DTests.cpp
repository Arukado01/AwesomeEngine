#include "Graphics/Projection/Axonometric2D.h"
#include "Navigation/HexGrid.h"
#include "TestSupport.h"

#include <cmath>
#include <limits>

namespace {
  using Basis = Axonometric2D::Basis;

  // Base histórica de Plaguefront: Raw(q, r, h) = (30q, 14q + 28r - 6h), multiplicada por el zoom.
  Basis Historic(float zoom = 1.f) {
    return {{400.f, 300.f}, sf::Vector2f{30.f, 14.f} * zoom, sf::Vector2f{0.f, 28.f} * zoom, sf::Vector2f{0.f, -6.f} * zoom};
  }

  // Girar el tablero equivale a usar los ejes girados: proyectar (q, r) girado con la base original.
  Basis Rotated(const Basis &basis, int turns) {
    const sf::Vector2f x = HexGrid::Rotate(sf::Vector2f{1.f, 0.f}, turns);
    const sf::Vector2f y = HexGrid::Rotate(sf::Vector2f{0.f, 1.f}, turns);
    return {basis.origin, basis.axisX * x.x + basis.axisY * x.y, basis.axisX * y.x + basis.axisY * y.y, basis.axisZ};
  }

  // Puntos de prueba: casillas, posiciones intermedias y alturas variadas.
  struct Sample {
    sf::Vector2f world;
    float height;
  };
  constexpr Sample SAMPLES[] = {{{0.f, 0.f}, 0.f}, {{3.f, -2.f}, 2.f}, {{-4.f, 5.f}, 0.f}, {{0.5f, 0.25f}, 1.5f}, {{7.f, -7.f}, -1.f}};
} // namespace

int main() {
  // 1. Con la base histórica, la proyección coincide con la fórmula de Plaguefront.
  {
    const auto projection = Axonometric2D::Create(Historic());
    EXPECT_TRUE(projection.has_value());
    for (const Sample &sample : SAMPLES) {
      if (!projection) {
        break;
      }
      const sf::Vector2f screen = projection->Project(sample.world, sample.height);
      EXPECT_NEAR(screen.x, 400.f + 30.f * sample.world.x, 1e-4);
      EXPECT_NEAR(screen.y, 300.f + 14.f * sample.world.x + 28.f * sample.world.y - 6.f * sample.height, 1e-4);
    }
  }

  // 2. Ida y vuelta en las seis orientaciones y con zoom: se recupera el punto con error menor de un píxel.
  for (int turns = 0; turns < 6; ++turns) {
    for (const float zoom : {1.f, 3.f}) {
      const auto projection = Axonometric2D::Create(Rotated(Historic(zoom), turns));
      EXPECT_TRUE(projection.has_value());
      for (const Sample &sample : SAMPLES) {
        if (!projection) {
          break;
        }
        const sf::Vector2f screen = projection->Project(sample.world, sample.height);
        const sf::Vector2f back = projection->Unproject(screen, sample.height);
        EXPECT_NEAR(back.x, sample.world.x, 1e-3);
        EXPECT_NEAR(back.y, sample.world.y, 1e-3);
        EXPECT_TRUE((projection->Project(back, sample.height) - screen).length() < 1.f);
      }
    }
  }

  // 3. Seis giros devuelven exactamente la base inicial.
  {
    const Basis start = Historic();
    const Basis full = Rotated(start, 6);
    EXPECT_TRUE(full.axisX == start.axisX && full.axisY == start.axisY);
  }

  // 4. La inversa coincide con la de Plaguefront: q = x / 30; r = (y + 6h - 14q) / 28.
  {
    const auto projection = Axonometric2D::Create(Historic());
    for (const Sample &sample : SAMPLES) {
      if (!projection) {
        break;
      }
      const sf::Vector2f screen = sf::Vector2f{123.f, 456.f} + sample.world * 10.f;
      const float x = screen.x - 400.f;
      const float y = screen.y - 300.f;
      const float q = x / 30.f;
      const sf::Vector2f back = projection->Unproject(screen, sample.height);
      EXPECT_NEAR(back.x, q, 1e-4);
      EXPECT_NEAR(back.y, (y + 6.f * sample.height - 14.f * q) / 28.f, 1e-4);
    }
  }

  // 5. La inversa depende de la altura: el mismo píxel cae en otro punto si se supone otra altura.
  {
    const auto projection = Axonometric2D::Create(Historic());
    if (projection) {
      const sf::Vector2f screen = projection->Project({2.f, 1.f}, 3.f);
      const sf::Vector2f atKnownHeight = projection->Unproject(screen, 3.f);
      const sf::Vector2f atGround = projection->Unproject(screen, 0.f);
      EXPECT_NEAR(atKnownHeight.x, 2.f, 1e-4);
      EXPECT_NEAR(atKnownHeight.y, 1.f, 1e-4);
      EXPECT_TRUE((atGround - atKnownHeight).length() > 0.5f);
      EXPECT_TRUE((projection->Project(atGround, 0.f) - screen).length() < 1e-3f);
    }
  }

  // 6. Bases que no se pueden invertir se rechazan con la causa correcta.
  {
    using Error = Axonometric2D::BasisError;
    Error error = Error::NotFinite;

    EXPECT_FALSE(Axonometric2D::Create({{0.f, 0.f}, {30.f, 14.f}, {60.f, 28.f}, {0.f, -6.f}}, &error).has_value());
    EXPECT_TRUE(error == Error::Degenerate); // ejes paralelos

    error = Error::NotFinite;
    EXPECT_FALSE(Axonometric2D::Create({{0.f, 0.f}, {30.f, 14.f}, {0.f, 0.f}, {0.f, -6.f}}, &error).has_value());
    EXPECT_TRUE(error == Error::Degenerate); // eje nulo

    error = Error::Degenerate;
    EXPECT_FALSE(Axonometric2D::Create({{0.f, 0.f}, {std::numeric_limits<float>::quiet_NaN(), 0.f}, {0.f, 28.f}, {0.f, -6.f}}, &error).has_value());
    EXPECT_TRUE(error == Error::NotFinite);

    error = Error::Degenerate;
    EXPECT_FALSE(Axonometric2D::Create({{0.f, 0.f}, {30.f, 14.f}, {0.f, 28.f}, {0.f, std::numeric_limits<float>::infinity()}}, &error).has_value());
    EXPECT_TRUE(error == Error::NotFinite);

    EXPECT_FALSE(Axonometric2D::Create({{0.f, 0.f}, {1.f, 0.f}, {2.f, 0.f}, {0.f, 0.f}}).has_value()); // sin puntero de error
  }

  // 7. Una base muy aplanada pero válida se acepta, y la altura puede no mover nada (vista cenital).
  {
    const auto flat = Axonometric2D::Create({{0.f, 0.f}, {30.f, 14.f}, {30.f, 15.f}, {0.f, 0.f}});
    EXPECT_TRUE(flat.has_value());
    if (flat) {
      const sf::Vector2f screen = flat->Project({2.f, -3.f}, 5.f);
      const sf::Vector2f back = flat->Unproject(screen, 5.f);
      EXPECT_TRUE((flat->Project(back, 5.f) - screen).length() < 1.f);
    }
  }

  return TestSupport::Result();
}
