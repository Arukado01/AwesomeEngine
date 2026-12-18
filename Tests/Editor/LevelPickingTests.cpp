// editor.level_picking: la vista de edición sin ventana, con su cámara, la selección, el recuadro, las asas y los manipuladores.
#include "Editor/Levels/LevelView.h"
#include "TestSupport.h"

#include <SFML/Graphics/RenderTarget.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace {
  using namespace AeEditor::Levels;

  // Destino sin OpenGL: SFML convierte entre píxeles y coordenadas solo con su tamaño, la misma cuenta que con una ventana.
  class SizedTarget final : public sf::RenderTarget {
  public:
    explicit SizedTarget(sf::Vector2u size) : size_(size) {}
    sf::Vector2u getSize() const override { return size_; }

  private:
    sf::Vector2u size_;
  };

  const std::map<std::string, sf::Vector2f> TEXTURES = {
      {"Fondo.png", {200, 100}}, {"Caja.png", {64, 64}}, {"Barra.png", {100, 20}}, {"Punto.png", {16, 16}}};

  std::optional<sf::Vector2f> SizeOf(const std::string &texture) {
    const auto found = TEXTURES.find(texture);
    return found == TEXTURES.end() ? std::nullopt : std::optional<sf::Vector2f>(found->second);
  }

  SceneDocument::Object Sprite(int id, const std::string &name, const std::string &layer, const std::string &texture, SceneDocument::Vector position,
                               SceneDocument::Vector origin, int order = 0) {
    SceneDocument::Object object;
    object.id = id;
    object.name = name;
    object.layer = layer;
    object.order = order;
    object.transform.position = position;
    SceneDocument::Sprite sprite;
    sprite.texture = texture;
    sprite.origin = origin;
    object.components.emplace_back(sprite);
    return object;
  }

  // Fondo debajo, Caja encima con un Hijo más alto, una Barra girada, una capa oculta y otra bloqueada, una marca y la cámara.
  SceneDocument Level() {
    SceneDocument document;
    document.name = "Prueba";
    document.layers = {{"fondo", 0, true, false}, {"mundo", 10, true, false}, {"oculta", 20, false, false}, {"bloqueada", 30, true, true}};
    SceneDocument::Object camera;
    camera.id = 8;
    camera.name = "Camara";
    camera.layer = "fondo";
    camera.transform.position = {400, 400};
    camera.components.emplace_back(SceneDocument::Camera{{800, 800}, true});
    document.objects.push_back(camera);
    document.objects.push_back(Sprite(1, "Fondo", "fondo", "Fondo.png", {400, 400}, {100, 50}));
    document.objects.push_back(Sprite(2, "Caja", "mundo", "Caja.png", {420, 400}, {32, 32}));
    SceneDocument::Object bar = Sprite(3, "Barra", "mundo", "Barra.png", {200, 200}, {50, 10});
    bar.transform.rotation = 45;
    document.objects.push_back(bar);
    document.objects.push_back(Sprite(4, "Oculto", "oculta", "Caja.png", {420, 400}, {32, 32}));
    document.objects.push_back(Sprite(5, "Bloqueado", "bloqueada", "Caja.png", {420, 400}, {32, 32}));
    SceneDocument::Object marker;
    marker.id = 6;
    marker.name = "Marca";
    marker.layer = "mundo";
    marker.transform.position = {600, 600};
    marker.components.emplace_back(SceneDocument::Marker{"spawn", std::nullopt});
    document.objects.push_back(marker);
    SceneDocument::Object child = Sprite(7, "Hijo", "mundo", "Punto.png", {10, 0}, {8, 8}, 5);
    child.parent = 2;
    document.objects.push_back(child);
    SceneDocument::Object behavior;
    behavior.id = 9;
    behavior.name = "Con comportamiento";
    behavior.layer = "mundo";
    behavior.transform.position = {700, 100};
    behavior.components.emplace_back(SceneDocument::Behavior{"NoRegistrado", {{"velocidad", 3.0}}});
    document.objects.push_back(behavior);
    document.nextId = 10;
    return document;
  }

  // La cámara libre hace la misma cuenta que SFML con su vista, en cualquier tamaño, y el zoom no mueve el punto bajo el ratón.
  void CameraMatchesSfml() {
    for (const sf::Vector2u size : {sf::Vector2u(640, 480), sf::Vector2u(1280, 720), sf::Vector2u(333, 777)}) {
      const sf::Vector2f extent(size);
      ViewCamera camera;
      camera.center = {123.5f, -40.f};
      camera.zoom = 1.75f;
      const SizedTarget target(size);
      for (const sf::Vector2i pixel : {sf::Vector2i(0, 0), sf::Vector2i(17, 301), sf::Vector2i(static_cast<int>(size.x) - 1, static_cast<int>(size.y) - 1)}) {
        const sf::Vector2f sfml = target.mapPixelToCoords(pixel, camera.View(extent));
        const sf::Vector2f ours = camera.ToWorld(sf::Vector2f(pixel), extent);
        EXPECT_NEAR(ours.x, sfml.x, 1e-3);
        EXPECT_NEAR(ours.y, sfml.y, 1e-3);
        const sf::Vector2f back = camera.ToScreen(ours, extent);
        EXPECT_NEAR(back.x, pixel.x, 1e-3);
        EXPECT_NEAR(back.y, pixel.y, 1e-3);
      }
      const sf::Vector2f anchor(extent.x * 0.25f, extent.y * 0.75f);
      const sf::Vector2f before = camera.ToWorld(anchor, extent);
      camera.ZoomAt(anchor, extent, 1.5f);
      const sf::Vector2f after = camera.ToWorld(anchor, extent);
      EXPECT_NEAR(after.x, before.x, 1e-3);
      EXPECT_NEAR(after.y, before.y, 1e-3);
      camera.ZoomAt(anchor, extent, 1e-6f);
      EXPECT_TRUE(camera.zoom == ViewCamera::MIN_ZOOM);
      const sf::Vector2f centered = camera.center;
      camera.Pan({30.f, -12.f}, extent);
      EXPECT_NEAR(camera.center.x, centered.x - 30.f / camera.zoom, 1e-3);
      EXPECT_NEAR(camera.center.y, centered.y + 12.f / camera.zoom, 1e-3);
    }
    // Encuadrar el nivel: lo que ve su cámara primaria cabe entero y centrado.
    const ViewCamera framed = FrameLevel(Level(), {640.f, 480.f}, {800.f, 800.f});
    EXPECT_NEAR(framed.zoom, 0.6, 1e-6);
    EXPECT_NEAR(framed.center.x, 400, 1e-6);
    EXPECT_NEAR(framed.center.y, 400, 1e-6);
  }

  // El objeto visible más alto con un píxel de tolerancia, en vistas de varios tamaños, como al acoplar el panel en otro sitio.
  void PickTopmost() {
    const SceneDocument document = Level();
    const auto still = StillWorld(document);
    EXPECT_TRUE(still->Instances().size() == document.objects.size()); // el comportamiento sin registrar no impide verlo
    for (const sf::Vector2f size : {sf::Vector2f(640, 480), sf::Vector2f(1280, 720), sf::Vector2f(333, 777), sf::Vector2f(1000, 1000)}) {
      const ViewCamera camera = FrameLevel(document, size, {800, 800});
      const auto pick = [&](float x, float y, float dx = 0, float dy = 0) {
        return Pick(*still, SizeOf, camera, size, camera.ToScreen({x, y}, size) + sf::Vector2f(dx, dy));
      };
      const int hijo = pick(430, 400);
      const int caja = pick(395, 400);
      const int fondo = pick(310, 360);
      if (hijo != 7 || caja != 2 || fondo != 1) {
        std::fprintf(stderr, "vista %gx%g: hijo %d, caja %d, fondo %d\n", size.x, size.y, hijo, caja, fondo);
      }
      EXPECT_TRUE(hijo == 7); // encima de Caja; la capa bloqueada y la oculta no cuentan
      EXPECT_TRUE(caja == 2);
      EXPECT_TRUE(fondo == 1);
      EXPECT_TRUE(pick(500, 440, 0.9f, 0) == 1); // a menos de un píxel del borde derecho del fondo
      EXPECT_TRUE(pick(500, 440, 2.5f, 0) == 0);
      EXPECT_TRUE(pick(300, 350, -0.9f, -0.9f) == 1); // la esquina, por los dos ejes
      EXPECT_TRUE(pick(234, 234) == 3); // sobre la barra girada 45 grados
      EXPECT_TRUE(pick(235, 165) == 0); // dentro de su caja sin girar, pero fuera de la barra
      EXPECT_TRUE(pick(600, 600, 4, -4) == 6); // el asa de la marca
      EXPECT_TRUE(pick(600, 600, 12, 0) == 0);
      EXPECT_TRUE(pick(700, 100) == 9);
    }
    // Sin el tamaño de una textura, la imagen no se puede medir: el objeto se elige por su asa.
    const ViewCamera camera = FrameLevel(document, {800, 800}, {800, 800});
    EXPECT_TRUE(Pick(*still, {}, camera, {800, 800}, camera.ToScreen({310, 360}, {800, 800})) == 0);
    EXPECT_TRUE(Pick(*still, {}, camera, {800, 800}, camera.ToScreen({400, 400}, {800, 800})) == 1);
  }

  // El recuadro elige lo que toca, del más bajo al más alto, sin capas ocultas ni bloqueadas.
  void PickWithBox() {
    const SceneDocument document = Level();
    const auto still = StillWorld(document);
    const sf::Vector2f size(800, 800);
    const ViewCamera camera = FrameLevel(document, size, {800, 800});
    const sf::Vector2f from = camera.ToScreen({380, 360}, size);
    const sf::Vector2f to = camera.ToScreen({460, 440}, size);
    EXPECT_TRUE(PickBox(*still, SizeOf, camera, size, sf::FloatRect(from, to - from)) == (std::vector<int>{8, 1, 2, 7}));
    EXPECT_TRUE(PickBox(*still, SizeOf, camera, size, sf::FloatRect(to, from - to)) == (std::vector<int>{8, 1, 2, 7})); // arrastrado al revés
    const sf::Vector2f marker = camera.ToScreen({600, 600}, size);
    EXPECT_TRUE(PickBox(*still, SizeOf, camera, size, sf::FloatRect(marker - sf::Vector2f(2, 2), {4, 4})) == std::vector<int>{6});
  }

  // Las capas mandan: ordenarlas cambia el objeto de encima, una capa que se vuelve a ver se elige y una desbloqueada también.
  void LayersDecidePicking() {
    SceneDocument document = Level();
    const sf::Vector2f size(800, 800);
    const ViewCamera camera = FrameLevel(document, size, {800, 800});
    const auto pickCaja = [&](const SceneDocument &level) {
      const auto still = StillWorld(level);
      return Pick(*still, SizeOf, camera, size, camera.ToScreen({395, 400}, size));
    };
    EXPECT_TRUE(pickCaja(document) == 2);
    document.layers[1].order = -10; // «mundo» pasa detrás de «fondo»
    EXPECT_TRUE(pickCaja(document) == 1);
    document.layers[2].visible = true; // «oculta» se ve: su caja queda encima
    EXPECT_TRUE(pickCaja(document) == 4);
    document.layers[3].locked = false; // «bloqueada», la de delante, ya se puede elegir
    EXPECT_TRUE(pickCaja(document) == 5);
    // Lo que se dibuja sigue el mismo orden: el motor no incluye las capas ocultas.
    document.layers[2].visible = false;
    const auto still = StillWorld(document);
    std::vector<int> order;
    for (const DocumentWorld::Instance *instance : still->DrawOrder()) {
      order.push_back(instance->Id());
    }
    EXPECT_TRUE(order == (std::vector<int>{2, 3, 6, 9, 7, 8, 1, 5}));
  }

  // La cámara primaria: su rectángulo, sus esquinas en pantalla y el tamaño al arrastrar una, en proporción y en la rejilla.
  void CameraHandles() {
    const SceneDocument document = Level();
    const auto still = StillWorld(document);
    const DocumentWorld::Instance *primary = still->PrimaryCamera();
    EXPECT_TRUE(primary && primary->Id() == 8);
    const std::optional<sf::FloatRect> rect = CameraRect(*primary);
    EXPECT_TRUE(rect && rect->position == sf::Vector2f(0, 0) && rect->size == sf::Vector2f(800, 800));
    EXPECT_TRUE(!CameraRect(*still->Find(1))); // un objeto sin cámara no tiene rectángulo
    const sf::Vector2f size(640, 480);
    const ViewCamera camera = FrameLevel(document, size, {800, 800});
    EXPECT_TRUE(CameraCornerAt(*rect, camera, size, camera.ToScreen({0, 0}, size) + sf::Vector2f(3, -3), 6.f) == 0);
    EXPECT_TRUE(CameraCornerAt(*rect, camera, size, camera.ToScreen({800, 0}, size), 6.f) == 1);
    EXPECT_TRUE(CameraCornerAt(*rect, camera, size, camera.ToScreen({800, 800}, size) + sf::Vector2f(-5, 5), 6.f) == 2);
    EXPECT_TRUE(CameraCornerAt(*rect, camera, size, camera.ToScreen({0, 800}, size), 6.f) == 3);
    EXPECT_TRUE(CameraCornerAt(*rect, camera, size, camera.ToScreen({400, 0}, size), 6.f) == -1);
    // Crece por los dos lados desde el centro y conserva la proporción; con la rejilla, el ancho en pasos de dos celdas.
    EXPECT_TRUE(CameraSizeAt(*rect, {900, 900}, false, {16, 16}) == (SceneDocument::Vector{1000, 1000}));
    EXPECT_TRUE(CameraSizeAt(*rect, {900, 900}, true, {16, 16}) == (SceneDocument::Vector{992, 992}));
    const sf::FloatRect wide({100, 100}, {800, 600});
    EXPECT_TRUE(CameraSizeAt(wide, {1000, 700}, false, {16, 16}) == (SceneDocument::Vector{1000, 750}));
    EXPECT_TRUE(CameraSizeAt(wide, {500, 400}, false, {16, 16}) == (SceneDocument::Vector{MIN_CAMERA_SIZE, MIN_CAMERA_SIZE * 600 / 800}));
  }

  // Lo que la vista dibuja encima de cada objeto: la caja sólida y la disparadora por separado, los marcadores con su tipo y las cámaras.
  void Outlines() {
    SceneDocument document;
    document.name = "Contornos";
    document.layers = {{"mundo", 0, true, false}};
    const auto object = [&document](int id, SceneDocument::Vector position, SceneDocument::Component component) {
      SceneDocument::Object made;
      made.id = id;
      made.name = "O" + std::to_string(id);
      made.layer = "mundo";
      made.transform.position = position;
      made.components.push_back(std::move(component));
      document.objects.push_back(std::move(made));
    };
    object(1, {100, 100}, SceneDocument::Collider{{-10, -10, 20, 20}, false});
    object(2, {200, 100}, SceneDocument::Collider{{0, 0, 40, 10}, true});
    object(3, {300, 100}, SceneDocument::Marker{"spawn", std::nullopt});
    object(4, {400, 100}, SceneDocument::Marker{"zona", SceneDocument::Rect{-5, -5, 10, 10}});
    object(5, {500, 100}, SceneDocument::Camera{{100, 80}, true});
    object(6, {600, 100}, SceneDocument::Camera{{100, 80}, false});
    document.nextId = 7;
    const auto still = StillWorld(document);
    using Kind = Outline::Kind;
    const auto kinds = [&still](int id) {
      std::vector<Kind> found;
      for (const Outline &outline : OutlinesOf(*still->Find(id))) {
        found.push_back(outline.kind);
      }
      return found;
    };
    EXPECT_TRUE(kinds(1) == std::vector<Kind>{Kind::Solid} && kinds(2) == std::vector<Kind>{Kind::Trigger});
    EXPECT_TRUE(kinds(3) == std::vector<Kind>{Kind::MarkerPoint} && kinds(4) == std::vector<Kind>{Kind::MarkerBox});
    EXPECT_TRUE(kinds(5) == std::vector<Kind>{Kind::PrimaryCamera} && kinds(6) == std::vector<Kind>{Kind::Camera});
    const Outline trigger = OutlinesOf(*still->Find(2)).front();
    EXPECT_TRUE(trigger.corners[0] == sf::Vector2f(200, 100) && trigger.corners[2] == sf::Vector2f(240, 110));
    const Outline point = OutlinesOf(*still->Find(3)).front();
    EXPECT_TRUE(point.label == "spawn" && point.corners[0] == sf::Vector2f(300, 100) && point.corners[3] == sf::Vector2f(300, 100));
    EXPECT_TRUE(OutlinesOf(*still->Find(4)).front().label == "zona" && OutlinesOf(*still->Find(5)).front().corners[0] == sf::Vector2f(450, 60));
  }

  void Handles() {
    const Gizmo gizmo{{100.f, 100.f}, 0.f, 70.f};
    EXPECT_TRUE(HandleAt(Tool::Move, gizmo, {100, 100}) == Handle::Free);
    EXPECT_TRUE(HandleAt(Tool::Move, gizmo, {150, 101}) == Handle::AxisX);
    EXPECT_TRUE(HandleAt(Tool::Move, gizmo, {101, 150}) == Handle::AxisY);
    EXPECT_TRUE(HandleAt(Tool::Move, gizmo, {150, 150}) == Handle::None);
    EXPECT_TRUE(HandleAt(Tool::Rotate, gizmo, {170, 100}) == Handle::Ring);
    EXPECT_TRUE(HandleAt(Tool::Rotate, gizmo, {149.5f, 149.5f}) == Handle::Ring);
    EXPECT_TRUE(HandleAt(Tool::Rotate, gizmo, {100, 100}) == Handle::None);
    EXPECT_TRUE(HandleAt(Tool::Scale, gizmo, {100, 100}) == Handle::Uniform);
    EXPECT_TRUE(HandleAt(Tool::Scale, gizmo, {170, 100}) == Handle::AxisX);
    EXPECT_TRUE(HandleAt(Tool::Scale, gizmo, {100, 170}) == Handle::AxisY);
    EXPECT_TRUE(HandleAt(Tool::Scale, {{100.f, 100.f}, 90.f, 70.f}, {100, 170}) == Handle::AxisX); // los ejes del objeto girado
    EXPECT_TRUE(HandleAt(Tool::Select, gizmo, {100, 100}) == Handle::None);
  }

  SceneDocument::Transform TransformOf(const std::vector<std::pair<int, SceneDocument::Transform>> &result, int id) {
    for (const auto &[at, transform] : result) {
      if (at == id) {
        return transform;
      }
    }
    return {};
  }

  // Mover, girar y escalar desde el documento de partida, con la rejilla y los pasos o sin ellos, uno o varios a la vez.
  void Manipulators() {
    SceneDocument document;
    document.name = "Manos";
    document.layers = {{"mundo", 0, true, false}};
    document.objects.push_back(Sprite(1, "A", "mundo", "Caja.png", {100, 100}, {32, 32}));
    document.objects.push_back(Sprite(2, "B", "mundo", "Caja.png", {300, 100}, {32, 32}));
    SceneDocument::Object child = Sprite(3, "C", "mundo", "Punto.png", {10, 0}, {8, 8});
    child.parent = 1;
    document.objects.push_back(child);
    document.nextId = 4;
    const sf::Vector2f size(800, 800);
    const ViewCamera camera; // centro (400, 400) y zoom 1: un píxel es una unidad
    const sf::Vector2f a = camera.ToScreen({100, 100}, size);

    const Manipulation loose(document, {1}, 1, Tool::Move, Handle::Free, camera, size, a);
    EXPECT_TRUE(!loose.Dragged(a + sf::Vector2f(1, 1)) && loose.Dragged(a + sf::Vector2f(4, 0)));
    EXPECT_TRUE(TransformOf(loose.At(a + sf::Vector2f(37, 9), false), 1).position == (SceneDocument::Vector{137, 109}));
    EXPECT_TRUE(TransformOf(loose.At(a + sf::Vector2f(37, 9), true), 1).position == (SceneDocument::Vector{144, 112})); // rejilla de 16
    EXPECT_TRUE(TransformOf(loose.At(a, true), 1).position == (SceneDocument::Vector{96, 96}));

    const Manipulation axis(document, {1}, 1, Tool::Move, Handle::AxisX, camera, size, a);
    EXPECT_TRUE(TransformOf(axis.At(a + sf::Vector2f(37, 50), false), 1).position == (SceneDocument::Vector{137, 100}));

    const Manipulation both(document, {1, 2}, 1, Tool::Move, Handle::Free, camera, size, a);
    const auto pair = both.At(a + sf::Vector2f(37, 9), true);
    EXPECT_TRUE(TransformOf(pair, 1).position == (SceneDocument::Vector{144, 112}));
    EXPECT_TRUE(TransformOf(pair, 2).position == (SceneDocument::Vector{344, 112})); // la misma distancia entre los dos

    const Manipulation ring(document, {1, 2}, 1, Tool::Rotate, Handle::Ring, camera, size, a + sf::Vector2f(70, 0));
    const auto quarter = ring.At(a + sf::Vector2f(0, 70), false);
    EXPECT_NEAR(TransformOf(quarter, 1).rotation, 90, 1e-6);
    EXPECT_NEAR(TransformOf(quarter, 2).rotation, 90, 1e-6);
    EXPECT_TRUE(TransformOf(quarter, 1).position == (SceneDocument::Vector{100, 100})); // el centro no se mueve
    EXPECT_TRUE(TransformOf(quarter, 2).position == (SceneDocument::Vector{100, 300})); // gira alrededor del principal
    EXPECT_NEAR(TransformOf(ring.At(a + sf::Vector2f(60, 40), true), 1).rotation, 30, 1e-9); // 33,7 grados ajustados a 30
    EXPECT_NEAR(TransformOf(ring.At(a + sf::Vector2f(60, 40), false), 1).rotation, 33.690068, 1e-6);

    const Manipulation uniform(document, {1}, 1, Tool::Scale, Handle::Uniform, camera, size, a + sf::Vector2f(5, 0));
    EXPECT_TRUE(TransformOf(uniform.At(a + sf::Vector2f(15, 0), false), 1).scale == (SceneDocument::Vector{3, 3}));
    EXPECT_TRUE(TransformOf(uniform.At(a + sf::Vector2f(5.4f, 0), true), 1).scale == (SceneDocument::Vector{1.1, 1.1}));
    EXPECT_TRUE(TransformOf(uniform.At(a + sf::Vector2f(5, 0), true), 1).scale == (SceneDocument::Vector{1, 1}));

    const Manipulation stretch(document, {1, 2}, 1, Tool::Scale, Handle::AxisX, camera, size, a + sf::Vector2f(70, 0));
    const auto wide = stretch.At(a + sf::Vector2f(140, 0), false);
    EXPECT_TRUE(TransformOf(wide, 1).scale == (SceneDocument::Vector{2, 1}));
    EXPECT_TRUE(TransformOf(wide, 2).position == (SceneDocument::Vector{500, 100})); // el doble de lejos del centro

    // Un hijo de un padre girado se mueve en el mundo como el ratón: su posición local se calcula con la inversa del padre.
    document.objects[0].transform.rotation = 90;
    const sf::Vector2f c = camera.ToScreen({100, 110}, size);
    const Manipulation inner(document, {3}, 3, Tool::Move, Handle::Free, camera, size, c);
    const SceneDocument::Transform moved = TransformOf(inner.At(c + sf::Vector2f(20, 0), false), 3);
    EXPECT_NEAR(moved.position[0], 10, 1e-9);
    EXPECT_NEAR(moved.position[1], -20, 1e-9);
    const Pose world = WorldPose(document, 1);
    EXPECT_NEAR(world.rotation, 90, 1e-9);
  }
} // namespace

int main() {
  CameraMatchesSfml();
  PickTopmost();
  PickWithBox();
  LayersDecidePicking();
  CameraHandles();
  Outlines();
  Handles();
  Manipulators();
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  return TestSupport::Result();
}
