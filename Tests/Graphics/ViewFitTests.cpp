#include "Graphics/ViewFit.h"
#include "TestSupport.h"

#include <initializer_list>

namespace {
  // Copia literal del encaje anterior a F3B.2: el modo por defecto debe dar exactamente lo mismo.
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

  // Píxel de ventana -> coordenadas de diseño, la misma cuenta que hacen el cursor y la GUI con esta vista.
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

  // 1. Sin escala entera el encaje es idéntico al de antes, en cualquier tamaño.
  for (const sf::Vector2u size : {sf::Vector2u{800, 800}, {1700, 900}, {900, 1700}, {1024, 768}, {3440, 1440},
                                  {401, 799}, {1, 1}, {0, 0}, {1599, 1601}}) {
    EXPECT_TRUE(SameView(FitDesignView(design, size, false), LegacyFit(design, size)));
  }

  // 2. Escala entera: el contenido mide un múltiplo exacto del diseño y empieza en un píxel entero.
  {
    EXPECT_TRUE(Near(Pixels(FitDesignView(design, {1700, 900}, true), {1700, 900}), {{450.f, 50.f}, {800.f, 800.f}}));
    EXPECT_TRUE(Near(Pixels(FitDesignView(design, {1600, 1700}, true), {1600, 1700}), {{0.f, 50.f}, {1600.f, 1600.f}}));
    EXPECT_TRUE(Near(Pixels(FitDesignView(design, {3440, 1440}, true), {3440, 1440}), {{1320.f, 320.f}, {800.f, 800.f}}));
    EXPECT_TRUE(Near(Pixels(FitDesignView(design, {2400, 2401}, true), {2400, 2401}), {{0.f, 0.f}, {2400.f, 2400.f}}));
  }

  // 3. Si el diseño no cabe ni a escala 1, se usa el encaje fraccionario de siempre.
  for (const sf::Vector2u size : {sf::Vector2u{700, 900}, {799, 2000}, {1, 1}}) {
    EXPECT_TRUE(SameView(FitDesignView(design, size, true), LegacyFit(design, size)));
  }

  // 4. Ventana minimizada: vista por defecto, sin dividir entre cero.
  {
    const sf::View view = FitDesignView(design, {0, 0}, true);
    EXPECT_TRUE(view.getViewport() == sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
  }

  // 5. Picking en los dos modos: las esquinas y el centro del contenido son las coordenadas de diseño.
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

  // 6. Diseño no cuadrado: la escala entera respeta el eje más corto.
  {
    const sf::Vector2f wide{800.f, 600.f};
    EXPECT_TRUE(Near(Pixels(FitDesignView(wide, {2000, 1300}, true), {2000, 1300}), {{200.f, 50.f}, {1600.f, 1200.f}}));
  }

  // 7. Diseño extendido: toda la ventana es contenido. El lado que encaja mide lo que el diseño y el otro crece.
  {
    const sf::Vector2f wide{1440.f, 900.f};
    const sf::FloatRect whole({0.f, 0.f}, {1.f, 1.f});
    const sf::View screen = FitDesignView(wide, {1920, 1080}, false, true); // 16:9 con un diseño 16:10: sobra ancho
    EXPECT_TRUE(screen.getViewport() == whole);
    EXPECT_NEAR(screen.getSize().x, 1600, 0.01);
    EXPECT_NEAR(screen.getSize().y, 900, 0.01);
    EXPECT_NEAR(DesignScale(screen, {1920, 1080}), 1.2, 0.0001);
    const sf::View tall = FitDesignView(wide, {1024, 768}, false, true); // 4:3: sobra alto
    EXPECT_TRUE(tall.getViewport() == whole);
    EXPECT_NEAR(tall.getSize().x, 1440, 0.01);
    EXPECT_NEAR(tall.getSize().y, 1080, 0.01);
    const sf::View same = FitDesignView(wide, {2880, 1800}, false, true); // la misma proporción: el diseño justo
    EXPECT_TRUE((same.getSize() - wide).length() < 0.01f);
    EXPECT_NEAR(DesignScale(same, {2880, 1800}), 2.0, 0.0001);
    const sf::View small = FitDesignView(wide, {1280, 720}, false, true); // más pequeña que el diseño: se extiende igual
    EXPECT_NEAR(small.getSize().x, 1600, 0.01);
    EXPECT_NEAR(small.getSize().y, 900, 0.01);
    EXPECT_NEAR(DesignScale(small, {1280, 720}), 0.8, 0.0001);
    // El diseño empieza en la esquina de la ventana y termina en la opuesta: no queda banda que no sea escena.
    EXPECT_TRUE(ToDesign(screen, {1920, 1080}, {0.f, 0.f}).length() < 0.01f);
    EXPECT_TRUE((ToDesign(screen, {1920, 1080}, {1920.f, 1080.f}) - sf::Vector2f{1600.f, 900.f}).length() < 0.01f);
    EXPECT_TRUE((ToDesign(screen, {1920, 1080}, {960.f, 540.f}) - sf::Vector2f{800.f, 450.f}).length() < 0.01f);
  }

  // 8. Extendido con escala entera: cada unidad de diseño ocupa un número entero de píxeles.
  {
    const sf::View one = FitDesignView(design, {1700, 900}, true, true);
    EXPECT_TRUE((one.getSize() - sf::Vector2f{1700.f, 900.f}).length() < 0.01f);
    EXPECT_NEAR(DesignScale(one, {1700, 900}), 1.0, 0.0001);
    const sf::View two = FitDesignView(design, {2500, 1700}, true, true);
    EXPECT_TRUE((two.getSize() - sf::Vector2f{1250.f, 850.f}).length() < 0.01f);
    EXPECT_NEAR(DesignScale(two, {2500, 1700}), 2.0, 0.0001);
    const sf::View less = FitDesignView(design, {700, 900}, true, true); // no cabe a escala 1: la fraccionaria
    EXPECT_NEAR(less.getSize().x, 800, 0.01);
    EXPECT_NEAR(less.getSize().y, 900.0 / 0.875, 0.01);
  }

  // 9. Sin extender, la escala es la del encaje de siempre, con bandas.
  {
    EXPECT_NEAR(DesignScale(FitDesignView(design, {1700, 900}, false), {1700, 900}), 1.125, 0.0001);
    EXPECT_NEAR(DesignScale(FitDesignView(design, {1700, 900}, true), {1700, 900}), 1.0, 0.0001);
    EXPECT_NEAR(DesignScale(FitDesignView(design, {900, 1700}, false), {900, 1700}), 1.125, 0.0001);
    EXPECT_NEAR(DesignScale(FitDesignView(design, {0, 0}, false), {0, 0}), 0.0, 0.0001);
  }

  // 10. Extender se pide: por defecto el encaje no cambia, y una ventana sin área tampoco divide entre cero al extender.
  for (const sf::Vector2u size : {sf::Vector2u{800, 800}, {1700, 900}, {900, 1700}, {1024, 768}, {1, 1}, {0, 0}}) {
    EXPECT_TRUE(SameView(FitDesignView(design, size, false, false), LegacyFit(design, size)));
  }
  {
    const sf::View view = FitDesignView(design, {0, 0}, false, true);
    EXPECT_TRUE(view.getViewport() == sf::FloatRect({0.f, 0.f}, {1.f, 1.f}) && view.getSize() == design);
  }

  // 11. La interfaz del motor (R67): con bandas salvo que la escena extienda su diseño y también su interfaz; entonces, la misma vista que la escena.
  {
    const sf::Vector2f base{1600.f, 900.f};
    for (const sf::Vector2u size : {sf::Vector2u{1600, 900}, {1920, 1080}, {2560, 1080}, {1280, 1024}, {1366, 768}, {800, 600}, {0, 0}}) {
      for (const bool integer : {false, true}) {
        // Sin los dos, la de siempre, con bandas, aunque la escena se extienda.
        EXPECT_TRUE(SameView(FitInterfaceView(base, size, integer, true, false), FitDesignView(base, size, integer)));
        EXPECT_TRUE(SameView(FitInterfaceView(base, size, integer, false, true), FitDesignView(base, size, integer)));
        EXPECT_TRUE(SameView(FitInterfaceView(base, size, integer, false, false), FitDesignView(base, size, integer)));
        // Con los dos, la de la escena: la ventana entera, el mismo diseño y nunca menos que el de base, donde caben los diálogos.
        const sf::View interface = FitInterfaceView(base, size, integer, true, true);
        EXPECT_TRUE(SameView(interface, FitDesignView(base, size, integer, true)) && interface.getViewport() == sf::FloatRect({0.f, 0.f}, {1.f, 1.f}));
        EXPECT_TRUE(interface.getSize().x >= base.x - 0.01f && interface.getSize().y >= base.y - 0.01f);
      }
    }
    // Un píxel cae en el mismo punto de la interfaz que de la escena: el ratón de TGUI y el cursor del motor hablan del mismo sitio (21:9).
    const sf::View interface = FitInterfaceView(base, {2560, 1080}, false, true, true);
    EXPECT_TRUE((ToDesign(interface, {2560, 1080}, {1280.f, 540.f}) - sf::Vector2f{1066.667f, 450.f}).length() < 0.01f);
    EXPECT_TRUE((ToDesign(interface, {2560, 1080}, {2560.f, 0.f}) - sf::Vector2f{2133.333f, 0.f}).length() < 0.01f);
    EXPECT_TRUE(ToDesign(interface, {2560, 1080}, {0.f, 1080.f}) == ToDesign(FitDesignView(base, {2560, 1080}, false, true), {2560, 1080}, {0.f, 1080.f}));
  }

  return TestSupport::Result();
}
