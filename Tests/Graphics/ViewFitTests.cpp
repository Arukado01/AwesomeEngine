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

  // Extendido, toda la ventana es contenido.
  {
    const sf::Vector2f wide{1440.f, 900.f};
    const sf::FloatRect whole({0.f, 0.f}, {1.f, 1.f});
    const sf::View screen = FitDesignView(wide, {1920, 1080}, false, true); // 16:9 con diseño 16:10, sobra ancho
    EXPECT_TRUE(screen.getViewport() == whole);
    EXPECT_NEAR(screen.getSize().x, 1600, 0.01);
    EXPECT_NEAR(screen.getSize().y, 900, 0.01);
    EXPECT_NEAR(DesignScale(screen, {1920, 1080}), 1.2, 0.0001);
    const sf::View tall = FitDesignView(wide, {1024, 768}, false, true); // 4:3, sobra alto
    EXPECT_TRUE(tall.getViewport() == whole);
    EXPECT_NEAR(tall.getSize().x, 1440, 0.01);
    EXPECT_NEAR(tall.getSize().y, 1080, 0.01);
    const sf::View same = FitDesignView(wide, {2880, 1800}, false, true); // misma proporción, el diseño justo
    EXPECT_TRUE((same.getSize() - wide).length() < 0.01f);
    EXPECT_NEAR(DesignScale(same, {2880, 1800}), 2.0, 0.0001);
    const sf::View small = FitDesignView(wide, {1280, 720}, false, true); // menor que el diseño, se extiende igual
    EXPECT_NEAR(small.getSize().x, 1600, 0.01);
    EXPECT_NEAR(small.getSize().y, 900, 0.01);
    EXPECT_NEAR(DesignScale(small, {1280, 720}), 0.8, 0.0001);
    // El diseño va de esquina a esquina, sin bandas.
    EXPECT_TRUE(ToDesign(screen, {1920, 1080}, {0.f, 0.f}).length() < 0.01f);
    EXPECT_TRUE((ToDesign(screen, {1920, 1080}, {1920.f, 1080.f}) - sf::Vector2f{1600.f, 900.f}).length() < 0.01f);
    EXPECT_TRUE((ToDesign(screen, {1920, 1080}, {960.f, 540.f}) - sf::Vector2f{800.f, 450.f}).length() < 0.01f);
  }

  // Extendido y entero, cada unidad ocupa píxeles enteros.
  {
    const sf::View one = FitDesignView(design, {1700, 900}, true, true);
    EXPECT_TRUE((one.getSize() - sf::Vector2f{1700.f, 900.f}).length() < 0.01f);
    EXPECT_NEAR(DesignScale(one, {1700, 900}), 1.0, 0.0001);
    const sf::View two = FitDesignView(design, {2500, 1700}, true, true);
    EXPECT_TRUE((two.getSize() - sf::Vector2f{1250.f, 850.f}).length() < 0.01f);
    EXPECT_NEAR(DesignScale(two, {2500, 1700}), 2.0, 0.0001);
    const sf::View less = FitDesignView(design, {700, 900}, true, true); // no cabe a escala 1, fraccionaria
    EXPECT_NEAR(less.getSize().x, 800, 0.01);
    EXPECT_NEAR(less.getSize().y, 900.0 / 0.875, 0.01);
  }

  // Sin extender, el encaje de siempre con bandas.
  {
    EXPECT_NEAR(DesignScale(FitDesignView(design, {1700, 900}, false), {1700, 900}), 1.125, 0.0001);
    EXPECT_NEAR(DesignScale(FitDesignView(design, {1700, 900}, true), {1700, 900}), 1.0, 0.0001);
    EXPECT_NEAR(DesignScale(FitDesignView(design, {900, 1700}, false), {900, 1700}), 1.125, 0.0001);
    EXPECT_NEAR(DesignScale(FitDesignView(design, {0, 0}, false), {0, 0}), 0.0, 0.0001);
  }

  // Extender es opcional y no divide entre cero.
  for (const sf::Vector2u size : {sf::Vector2u{800, 800}, {1700, 900}, {900, 1700}, {1024, 768}, {1, 1}, {0, 0}}) {
    EXPECT_TRUE(SameView(FitDesignView(design, size, false, false), LegacyFit(design, size)));
  }
  {
    const sf::View view = FitDesignView(design, {0, 0}, false, true);
    EXPECT_TRUE(view.getViewport() == sf::FloatRect({0.f, 0.f}, {1.f, 1.f}) && view.getSize() == design);
  }

  // La interfaz tiene bandas salvo que la escena la extienda.
  {
    const sf::Vector2f base{1600.f, 900.f};
    for (const sf::Vector2u size : {sf::Vector2u{1600, 900}, {1920, 1080}, {2560, 1080}, {1280, 1024}, {1366, 768}, {800, 600}, {0, 0}}) {
      for (const bool integer : {false, true}) {
        // Sin ambos, la de siempre con bandas.
        EXPECT_TRUE(SameView(FitInterfaceView(base, size, integer, true, false), FitDesignView(base, size, integer)));
        EXPECT_TRUE(SameView(FitInterfaceView(base, size, integer, false, true), FitDesignView(base, size, integer)));
        EXPECT_TRUE(SameView(FitInterfaceView(base, size, integer, false, false), FitDesignView(base, size, integer)));
        // Con ambos, la de la escena sin bajar de la base.
        const sf::View interface = FitInterfaceView(base, size, integer, true, true);
        EXPECT_TRUE(SameView(interface, FitDesignView(base, size, integer, true)) && interface.getViewport() == sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
        EXPECT_TRUE(interface.getSize().x >= base.x - 0.01f && interface.getSize().y >= base.y - 0.01f);
      }
    }
    // Interfaz y escena coinciden en cada píxel a 21:9.
    const sf::View interface = FitInterfaceView(base, {2560, 1080}, false, true, true);
    EXPECT_TRUE((ToDesign(interface, {2560, 1080}, {1280.f, 540.f}) - sf::Vector2f{1066.667f, 450.f}).length() < 0.01f);
    EXPECT_TRUE((ToDesign(interface, {2560, 1080}, {2560.f, 0.f}) - sf::Vector2f{2133.333f, 0.f}).length() < 0.01f);
    EXPECT_TRUE(ToDesign(interface, {2560, 1080}, {0.f, 1080.f}) == ToDesign(FitDesignView(base, {2560, 1080}, false, true), {2560, 1080}, {0.f, 1080.f}));
  }

  return TestSupport::Result();
}
