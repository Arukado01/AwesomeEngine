#include "Graphics/ViewFit.h"
#include "TestSupport.h"

#include <initializer_list>

namespace {
  // Copia literal del encaje anterior.
  sf::View LegacyFit(sf::Vector2f design, sf::Vector2u windowSize) {
    sf::View view(sf::FloatRect({0.f, 0.f}, design));
    const sf::Vector2f size(windowSize);
    if (size.x <= 0.f || size.y <= 0.f) {
      return view;
    }
    const float windowAspect = size.x / size.y;
    const float designAspect = design.x / design.y;
    sf::FloatRect viewport({0.f, 0.f}, {1.f, 1.f});
    if (windowAspect > designAspect) {
      viewport.size = {designAspect / windowAspect, 1.f};
      viewport.position = {(1.f - viewport.size.x) / 2.f, 0.f};
    } else {
      viewport.size = {1.f, windowAspect / designAspect};
      viewport.position = {0.f, (1.f - viewport.size.y) / 2.f};
    }
    view.setViewport(viewport);
    return view;
  }

  bool SameView(const sf::View &a, const sf::View &b) {
    return a.getViewport() == b.getViewport() && a.getCenter() == b.getCenter() && a.getSize() == b.getSize();
  }

  // Rectángulo en píxeles de ventana que ocupa el contenido.
  sf::FloatRect Pixels(const sf::View &view, sf::Vector2u window) {
    const sf::FloatRect viewport = view.getViewport();
    const sf::Vector2f size(window);
    return {viewport.position.componentWiseMul(size), viewport.size.componentWiseMul(size)};
  }

  // Píxel de ventana a diseño, como el cursor y la GUI.
  sf::Vector2f ToDesign(const sf::View &view, sf::Vector2u window, sf::Vector2f pixel) {
    const sf::FloatRect rect = Pixels(view, window);
    return (pixel - rect.position).componentWiseDiv(rect.size).componentWiseMul(view.getSize()) +
           (view.getCenter() - view.getSize() / 2.f);
  }

  bool Near(sf::FloatRect a, sf::FloatRect b) {
    return (a.position - b.position).length() < 0.01f && (a.size - b.size).length() < 0.01f;
  }
} // namespace

int main() {
  const sf::Vector2f design{800.f, 800.f};

  // Sin escala entera el encaje es el de antes.
  for (const sf::Vector2u size : {sf::Vector2u{800, 800}, {1700, 900}, {900, 1700}, {1024, 768}, {3440, 1440},
                                  {401, 799}, {1, 1}, {0, 0}, {1599, 1601}}) {
    EXPECT_TRUE(SameView(FitDesignView(design, size, false), LegacyFit(design, size)));
  }

  // Escala entera da múltiplos exactos en píxel entero.
  {
    EXPECT_TRUE(Near(Pixels(FitDesignView(design, {1700, 900}, true), {1700, 900}), {{450.f, 50.f}, {800.f, 800.f}}));
    EXPECT_TRUE(Near(Pixels(FitDesignView(design, {1600, 1700}, true), {1600, 1700}), {{0.f, 50.f}, {1600.f, 1600.f}}));
    EXPECT_TRUE(Near(Pixels(FitDesignView(design, {3440, 1440}, true), {3440, 1440}), {{1320.f, 320.f}, {800.f, 800.f}}));
    EXPECT_TRUE(Near(Pixels(FitDesignView(design, {2400, 2401}, true), {2400, 2401}), {{0.f, 0.f}, {2400.f, 2400.f}}));
  }

  // Si no cabe a escala 1, encaje fraccionario.
  for (const sf::Vector2u size : {sf::Vector2u{700, 900}, {799, 2000}, {1, 1}}) {
    EXPECT_TRUE(SameView(FitDesignView(design, size, true), LegacyFit(design, size)));
  }

  // Minimizada, vista por defecto sin dividir entre cero.
  {
    const sf::View view = FitDesignView(design, {0, 0}, true);
    EXPECT_TRUE(view.getViewport() == sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
  }

  // Esquinas y centro dan coordenadas de diseño.
  for (const bool integer : {false, true}) {
    const sf::Vector2u window{1700, 900};
    const sf::View view = FitDesignView(design, window, integer);
    const sf::FloatRect rect = Pixels(view, window);
    const sf::Vector2f topLeft = ToDesign(view, window, rect.position);
    const sf::Vector2f center = ToDesign(view, window, rect.position + rect.size / 2.f);
    const sf::Vector2f bottomRight = ToDesign(view, window, rect.position + rect.size);
    EXPECT_TRUE(topLeft.length() < 0.01f);
    EXPECT_TRUE((center - sf::Vector2f{400.f, 400.f}).length() < 0.01f);
    EXPECT_TRUE((bottomRight - design).length() < 0.01f);
  }

  // En diseño no cuadrado manda el eje corto.
  {
    const sf::Vector2f wide{800.f, 600.f};
    EXPECT_TRUE(Near(Pixels(FitDesignView(wide, {2000, 1300}, true), {2000, 1300}), {{200.f, 50.f}, {1600.f, 1200.f}}));
  }

  return TestSupport::Result();
}
