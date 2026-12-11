#include "Graphics/PresentationSurface.h"
#include "Graphics/ViewFit.h"
#include "TestSupport.h"

#include <SFML/Graphics/RenderTarget.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>

namespace {
  const sf::Vector2f DESIGN{800.f, 800.f}; // resolución de diseño de Config.json

  // Destino sin OpenGL: SFML convierte entre píxeles y coordenadas solo con su tamaño, la misma cuenta que con una ventana real.
  class SizedTarget final : public sf::RenderTarget {
  public:
    explicit SizedTarget(sf::Vector2u size) : size_(size) {}
    sf::Vector2u getSize() const override { return size_; }

  private:
    sf::Vector2u size_;
  };

  // Una superficie dentro (o fuera) de una ventana, con el nombre que se imprime si falla.
  struct Case {
    const char *name;
    sf::Vector2u window;
    PresentationSurface surface;
  };

  // Rectángulo en píxeles de la ventana que ocupa el contenido según el viewport de la vista.
  sf::FloatRect ContentPixels(const sf::View &view, sf::Vector2u window) {
    const sf::FloatRect viewport = view.getViewport();
    const sf::Vector2f size(window);
    return {viewport.position.componentWiseMul(size), viewport.size.componentWiseMul(size)};
  }

  // Mayor diferencia por eje entre dos puntos: «a lo sumo un píxel» es caer en el mismo píxel o en el de al lado.
  float AxisDistance(sf::Vector2f a, sf::Vector2f b) { return std::max(std::fabs(a.x - b.x), std::fabs(a.y - b.y)); }

  // Aserción con el caso y los valores a la vista, para saber qué superficie falló.
  void Check(bool condition, const Case &test, bool integer, const char *what, double actual, double limit) {
    if (!condition) {
      std::fprintf(stderr, "%s: fallo en '%s' (escala entera %s): %s = %g, límite %g\n", __FILE__, test.name,
                   integer ? "sí" : "no", what, actual, limit);
      ++TestSupport::failures;
    }
  }

  // Encaje centrado y sin deformar dentro de la superficie, e ida y vuelta de puntos de diseño con la conversión de SFML.
  void CheckSurface(const Case &test, bool integer) {
    const sf::View surfaceView = FitDesignView(DESIGN, test.surface.size, integer);
    const sf::View windowView = PlaceInWindow(surfaceView, test.surface, test.window);
    const sf::FloatRect content = ContentPixels(windowView, test.window);
    const sf::Vector2f origin(test.surface.position);
    const sf::Vector2f size(test.surface.size);

    // El mundo sigue siendo el rectángulo de diseño: solo cambia dónde se dibuja.
    Check(windowView.getSize() == DESIGN && windowView.getCenter() == DESIGN / 2.f, test, integer, "mundo distinto del diseño", 0, 0);

    // El contenido está donde lo deja el encaje dentro de la superficie, desplazado a la esquina de esta.
    const sf::FloatRect inner = surfaceView.getViewport();
    const float placed = std::max(AxisDistance(content.position, origin + inner.position.componentWiseMul(size)),
                                  AxisDistance(content.size, inner.size.componentWiseMul(size)));
    Check(placed < 0.01f, test, integer, "rectángulo del contenido frente al encaje de la superficie (px)", placed, 0.01);

    // Sin deformar: el contenido conserva la relación de aspecto del diseño.
    const double aspect = content.size.x / content.size.y;
    Check(std::fabs(aspect - DESIGN.x / DESIGN.y) < 1e-3, test, integer, "relación de aspecto", aspect, DESIGN.x / DESIGN.y);

    // Dentro de la superficie y centrado; la escala entera redondea el margen hacia abajo y puede dejar un píxel más a un lado.
    const sf::Vector2f before = content.position - origin;
    const sf::Vector2f after = origin + size - (content.position + content.size);
    const float inside = std::min({before.x, before.y, after.x, after.y});
    const float centered = AxisDistance(before, after);
    const float tolerance = integer ? 1.01f : 0.01f;
    Check(inside > -0.01f, test, integer, "contenido fuera de la superficie", inside, 0);
    Check(centered <= tolerance, test, integer, "diferencia entre márgenes opuestos", centered, tolerance);

    // En el encaje fraccionario el contenido llena la superficie en uno de los ejes.
    if (!integer) {
      const float gap = std::min(size.x - content.size.x, size.y - content.size.y);
      Check(std::fabs(gap) < 0.01f, test, integer, "eje sin llenar", gap, 0);
    }

    const SizedTarget window(test.window);
    const SizedTarget texture(test.surface.size);
    const float scale = content.size.x / DESIGN.x; // píxeles de ventana por unidad de diseño
    for (const sf::Vector2f point : {sf::Vector2f{0.f, 0.f}, sf::Vector2f{400.f, 400.f}, sf::Vector2f{799.f, 799.f},
                                     sf::Vector2f{123.4f, 567.8f}, sf::Vector2f{799.f, 1.f}, sf::Vector2f{1.f, 799.f}}) {
      // Ida y vuelta: diseño -> píxel de la ventana -> diseño, medido en píxeles.
      const sf::Vector2i pixel = window.mapCoordsToPixel(point, windowView);
      const sf::Vector2f back = window.mapPixelToCoords(pixel, windowView);
      const float roundTrip = AxisDistance(back, point) * scale;
      Check(roundTrip <= 1.f, test, integer, "ida y vuelta (px)", roundTrip, 1);

      // El ratón en ese píxel de la ventana cae donde el panel enseña el punto: el píxel de la textura más la esquina de la superficie.
      const sf::Vector2i shown = texture.mapCoordsToPixel(point, surfaceView) + test.surface.position;
      const float apart = AxisDistance(sf::Vector2f(shown), sf::Vector2f(pixel));
      Check(apart <= 1.f, test, integer, "píxel de la ventana frente al de la textura", apart, 1);
    }
  }
} // namespace

int main() {
  const Case cases[] = {
      {"toda la ventana", {1280, 720}, {{0, 0}, {1280, 720}}},
      {"menor que el diseño", {1600, 900}, {{300, 120}, {320, 240}}},
      {"más ancha que el diseño", {1600, 900}, {{37, 55}, {1000, 300}}},
      {"más alta que el diseño", {1600, 900}, {{1200, 10}, {250, 880}}},
      {"mayor que el diseño", {3440, 1440}, {{500, 100}, {2000, 1300}}},
      {"márgenes impares", {3440, 1440}, {{17, 23}, {1801, 1001}}},
      {"panel diminuto", {1280, 720}, {{5, 5}, {40, 30}}},
      {"sale por arriba y por la izquierda", {1280, 720}, {{-150, -90}, {600, 500}}},
      {"en otra ventana, a la derecha", {1280, 720}, {{1500, 300}, {640, 480}}},
  };

  // 1. En cada superficie: encaje centrado y sin deformar, e ida y vuelta de un punto de diseño en un píxel como mucho.
  for (const Case &test : cases) {
    for (const bool integer : {false, true}) {
      CheckSurface(test, integer);
    }
  }

  // 2. Una superficie que ocupa toda la ventana deja el encaje de siempre.
  for (const sf::Vector2u window : {sf::Vector2u{800, 800}, {1700, 900}, {900, 1700}, {3440, 1440}, {401, 799}}) {
    const sf::View fit = FitDesignView(DESIGN, window, false);
    const sf::View placed = PlaceInWindow(fit, {{0, 0}, window}, window);
    const sf::FloatRect a = fit.getViewport();
    const sf::FloatRect b = placed.getViewport();
    EXPECT_TRUE((a.position - b.position).length() < 1e-6f && (a.size - b.size).length() < 1e-6f);
  }

  // 3. Ventana minimizada: la vista no cambia y no se divide entre cero.
  {
    const sf::View fit = FitDesignView(DESIGN, {640, 480}, false);
    const sf::View placed = PlaceInWindow(fit, {{10, 10}, {640, 480}}, {0, 0});
    EXPECT_TRUE(placed.getViewport() == fit.getViewport());
  }

  // 4. Superficie sin área (panel cerrado): el viewport queda finito y vacío, sin NaN.
  {
    const sf::View fit = FitDesignView(DESIGN, {0, 0}, false);
    const sf::FloatRect viewport = PlaceInWindow(fit, {{20, 30}, {0, 0}}, {1280, 720}).getViewport();
    EXPECT_TRUE(std::isfinite(viewport.position.x) && std::isfinite(viewport.position.y));
    EXPECT_TRUE(viewport.size.x == 0.f && viewport.size.y == 0.f);
  }

  // 5. Interfaz extendida con la escena (R67), también en el panel de un anfitrión: llena la superficie y lleva cada punto al píxel de la escena (el cursor del motor).
  {
    const sf::Vector2f base{1600.f, 900.f};
    for (const Case &test : cases) {
      const sf::View scene = PlaceInWindow(FitDesignView(base, test.surface.size, false, true), test.surface, test.window);
      const sf::View interface = PlaceInWindow(FitInterfaceView(base, test.surface.size, false, true, true), test.surface, test.window);
      const sf::FloatRect content = ContentPixels(interface, test.window);
      const float filled = std::max(AxisDistance(content.position, sf::Vector2f(test.surface.position)), AxisDistance(content.size, sf::Vector2f(test.surface.size)));
      Check(filled < 0.01f, test, false, "interfaz extendida frente a la superficie (px)", filled, 0.01);
      Check(interface.getSize() == scene.getSize() && interface.getViewport() == scene.getViewport(), test, false, "interfaz distinta de la escena", 0, 0);
      const SizedTarget window(test.window);
      const sf::Vector2f extent = interface.getSize();
      for (const sf::Vector2f point : {sf::Vector2f{0.f, 0.f}, extent * 0.5f, extent - sf::Vector2f{1.f, 1.f}, sf::Vector2f{extent.x - 1.f, 1.f}, sf::Vector2f{1.f, extent.y - 1.f}}) {
        const sf::Vector2i pixel = window.mapCoordsToPixel(point, interface);
        const float shared = AxisDistance(sf::Vector2f(pixel), sf::Vector2f(window.mapCoordsToPixel(point, scene)));
        Check(shared == 0.f, test, false, "píxel de la interfaz frente al de la escena", shared, 0);
      }
    }
  }

  return TestSupport::Result();
}
