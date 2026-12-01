#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/ResourceManager.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/RenderTexture.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

// Prueba gráfica del compositor (5A.3): dibuja de verdad en una textura de render, sin ventana, sobre un fondo contrastado.
namespace {
  namespace fs = std::filesystem;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES;
  const CharacterCatalogReference A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};
  const CharacterCatalogReference A101{"fixture-a", "1.0.1", "Characters/FixtureA/1.0.1/catalog.json"};
  const CharacterCatalogReference B{"fixture-b", "1.0.0", "Characters/FixtureB/1.0.0/catalog.json"};
  const sf::Color BACKGROUND(255, 0, 255); // magenta: ningún dibujo de los catálogos de prueba lo usa
  constexpr AnimationGroup GROUP = 3;

  void Print(const CharacterProblems &problems) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "  %s\n", DescribeCharacterProblem(problem).c_str());
    }
  }

  // Dibuja el actor en una textura de render del tamaño pedido; con AE_TEST_CAPTURE_DIR guarda la imagen con una diana en la mano derecha.
  sf::Image Render(const CharacterSprite2D &sprite, const std::string &name, sf::Vector2u size = {120, 120}) {
    sf::RenderTexture target(size);
    target.clear(BACKGROUND);
    target.draw(sprite);
    target.display();
    sf::Image image = target.getTexture().copyToImage();
    if (const char *folder = std::getenv("AE_TEST_CAPTURE_DIR")) {
      sf::Image marked = image;
      if (const std::optional<sf::Vector2f> grip = sprite.Socket("hand.right")) {
        const int x = static_cast<int>(grip->x);
        const int y = static_cast<int>(grip->y);
        for (int d = -3; d <= 3; ++d) {
          if (x + d >= 0 && x + d < static_cast<int>(size.x) && y >= 0 && y < static_cast<int>(size.y)) {
            marked.setPixel({static_cast<unsigned>(x + d), static_cast<unsigned>(y)}, sf::Color::Cyan);
          }
          if (y + d >= 0 && y + d < static_cast<int>(size.y) && x >= 0 && x < static_cast<int>(size.x)) {
            marked.setPixel({static_cast<unsigned>(x), static_cast<unsigned>(y + d)}, sf::Color::Cyan);
          }
        }
      }
      fs::create_directories(folder);
      (void)marked.saveToFile(fs::path(folder) / (name + ".png"));
    }
    return image;
  }

  sf::Color At(const sf::Image &image, int x, int y) { return image.getPixel({static_cast<unsigned>(x), static_cast<unsigned>(y)}); }

  bool Close(sf::Color a, sf::Color b, int tolerance = 2) {
    return std::abs(a.r - b.r) <= tolerance && std::abs(a.g - b.g) <= tolerance && std::abs(a.b - b.b) <= tolerance && std::abs(a.a - b.a) <= tolerance;
  }

  void Report(const char *what, sf::Color color) { std::fprintf(stderr, "  %s: (%d, %d, %d, %d)\n", what, color.r, color.g, color.b, color.a); }

  // La fila más baja con dibujo en una columna: el apoyo del personaje.
  int Bottom(const sf::Image &image, int column) {
    for (int y = static_cast<int>(image.getSize().y) - 1; y >= 0; --y) {
      if (At(image, column, y) != BACKGROUND) {
        return y;
      }
    }
    return -1;
  }

  struct Scene {
    TestSupport::TempWorkspace workspace{"ae_characters_render"};
    ResourceManager resources; // lee Content/Textures/ del directorio de trabajo, que es el del espacio de pruebas
    AnimationManager animations;

    Scene() {
      for (const char *root : {"A", "B", "Common"}) {
        fs::copy(FIXTURES / root, workspace.Content(), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
      }
    }

    std::shared_ptr<const CharacterAtlas2D> Atlas(const CharacterCatalogReference &reference) {
      CharacterProblems problems;
      const auto catalog = CharacterCatalog2D::Load(workspace.Content(), reference, problems);
      const auto atlas = CharacterAtlas2D::Load(catalog, resources, problems);
      Print(problems);
      return atlas;
    }
  };

  void TestDrawing() {
    Scene scene;
    const auto atlas = scene.Atlas(A);
    if (!atlas) {
      EXPECT_TRUE(false);
      return;
    }
    CharacterProblems problems;
    const std::shared_ptr<const CharacterCatalog2D> catalog(atlas, &atlas->Catalog());
    CharacterSprite2D sprite(catalog, "settler", scene.animations, GROUP, atlas);
    CharacterAppearance appearance = sprite.Appearance();
    appearance.slots["torso"].colors["cloth"] = CharacterColor{0x33, 0x66, 0xCC, 0xFF};
    appearance.slots["tool.right"] = {"lantern01", "standard", {}, true};
    appearance.slots["face"] = {"face01", "standard", {}, true};
    EXPECT_TRUE(sprite.ApplyAppearance(appearance, problems) && sprite.SetAction("walk"));
    sprite.SetFeet({60.f, 100.f});
    scene.animations.AdvanceGroup(GROUP, 0.25f);

    // E, cuadro 2: la linterna con su esquina en pies + (7,-21) - (3,2) = (64,77), delante del torso (04 §4).
    sprite.SetView(CharacterView::E);
    const sf::Image east = Render(sprite, "01-este");
    const sf::Color edge(120, 80, 0);
    const sf::Color fill(250, 200, 40);
    EXPECT_TRUE(Close(At(east, 64, 77), edge) && Close(At(east, 69, 85), fill));
    // El torso se tinta por multiplicación: gris 220 por el azul de la ropa; su marca blanca de frente queda del color exacto.
    // La marca ocupa las columnas 65 y 66; el rostro, delante del torso en E, tapa la 65.
    const sf::Color tinted(220 * 0x33 / 255, 220 * 0x66 / 255, 220 * 0xCC / 255);
    EXPECT_TRUE(Close(At(east, 58, 75), tinted, 3));
    EXPECT_TRUE(Close(At(east, 66, 66), sf::Color(0x33, 0x66, 0xCC)) && Close(At(east, 65, 66), sf::Color(120, 70, 50)));
    // Transparencia: fuera del personaje se ve el fondo.
    EXPECT_TRUE(At(east, 0, 0) == BACKGROUND && At(east, 30, 100) == BACKGROUND);

    // W es el reflejo de E: la marca del torso pasa al otro lado y la linterna, con su propio dibujo, queda detrás del torso.
    sprite.SetView(CharacterView::W);
    const sf::Image west = Render(sprite, "02-oeste");
    EXPECT_TRUE(Close(At(west, 53, 66), sf::Color(0x33, 0x66, 0xCC)) && Close(At(west, 65, 66), tinted, 3));
    EXPECT_TRUE(Close(At(west, 50, 77), edge) && Close(At(west, 55, 80), tinted, 3));
    if (!Close(At(west, 55, 80), tinted, 3)) {
      Report("oeste (55,80)", At(west, 55, 80));
    }

    // De espaldas no hay rostro; de frente, sí: (57,64) es el rostro en S.
    const sf::Color skin(230, 180, 150);
    sprite.SetView(CharacterView::S);
    const sf::Image south = Render(sprite, "03-sur");
    sprite.SetView(CharacterView::N);
    const sf::Image north = Render(sprite, "04-norte");
    EXPECT_TRUE(Close(At(south, 57, 64), skin) && !Close(At(north, 57, 64), skin));

    // A escala 2 el dibujo crece desde los pies: la linterna empieza en pies + 2·(7,-21) - 2·(3,2).
    sprite.SetView(CharacterView::E);
    sprite.SetFeet({60.f, 140.f});
    sprite.SetScale(2.f);
    const sf::Image doubled = Render(sprite, "05-este-x2", {200, 200});
    EXPECT_TRUE(Close(At(doubled, 68, 94), edge) && Close(At(doubled, 69, 95), edge) && Close(At(doubled, 72, 102), fill));
    Print(problems);
  }

  void TestFeetAndRevisions() {
    Scene scene;
    const auto atlasA = scene.Atlas(A);
    const auto atlasB = scene.Atlas(B);
    const auto atlasPatch = scene.Atlas(A101);
    if (!atlasA || !atlasB || !atlasPatch) {
      EXPECT_TRUE(false);
      return;
    }
    const auto draw = [&scene](const std::shared_ptr<const CharacterAtlas2D> &atlas, CharacterView view, const std::string &name) {
      const std::shared_ptr<const CharacterCatalog2D> catalog(atlas, &atlas->Catalog());
      CharacterSprite2D sprite(catalog, "settler", scene.animations, GROUP, atlas);
      sprite.SetAction("idle");
      sprite.SetView(view);
      sprite.SetFeet({60.f, 100.f});
      return Render(sprite, name);
    };
    // El apoyo se mantiene a un píxel en las cuatro vistas: la última fila del torso, en la columna de los pies.
    for (const CharacterView view : {CharacterView::S, CharacterView::E, CharacterView::N, CharacterView::W}) {
      const sf::Image image = draw(atlasA, view, "06-apoyo-" + std::string(CharacterViewName(view)));
      EXPECT_TRUE(std::abs(Bottom(image, 60) - 87) <= 1);
    }
    // La misma pieza «linen01» en A y en B: cada juego dibuja la suya.
    const sf::Image a = draw(atlasA, CharacterView::S, "07-a");
    const sf::Image b = draw(atlasB, CharacterView::S, "08-b");
    EXPECT_TRUE(Close(At(a, 58, 75), sf::Color(220, 220, 220)) && Close(At(b, 58, 75), sf::Color(150, 150, 150)));
    // La revisión 1.0.1 recoloca las regiones en otras páginas y se dibuja igual, píxel a píxel (REP-01).
    for (const CharacterView view : {CharacterView::S, CharacterView::E, CharacterView::W}) {
      const sf::Image before = draw(atlasA, view, "09-1.0.0-" + std::string(CharacterViewName(view)));
      const sf::Image after = draw(atlasPatch, view, "10-1.0.1-" + std::string(CharacterViewName(view)));
      bool same = before.getSize() == after.getSize();
      for (unsigned y = 0; same && y < before.getSize().y; ++y) {
        for (unsigned x = 0; same && x < before.getSize().x; ++x) {
          same = before.getPixel({x, y}) == after.getPixel({x, y});
        }
      }
      EXPECT_TRUE(same);
    }
  }

  void TestMissingPage() {
    Scene scene;
    CharacterProblems problems;
    const auto catalog = CharacterCatalog2D::Load(scene.workspace.Content(), A, problems);
    EXPECT_TRUE(catalog != nullptr);
    // Sin la página, el atlas no se carga; al devolverla, el mismo proceso la lee (ResourceManager no guarda los fallos, 04 §7).
    const fs::path page = scene.workspace.Content() / "Textures/FixtureA/1.0.0/props.png";
    const fs::path aside = scene.workspace.Root() / "props.png";
    fs::rename(page, aside);
    EXPECT_TRUE(!CharacterAtlas2D::Load(catalog, scene.resources, problems) && !problems.empty() && problems.back().code == "missing-texture");
    fs::rename(aside, page);
    problems.clear();
    EXPECT_TRUE(CharacterAtlas2D::Load(catalog, scene.resources, problems) != nullptr && problems.empty());
    // Un actor sin atlas muestrea pero no dibuja nada.
    CharacterSprite2D blind(catalog, "settler", scene.animations, GROUP);
    blind.SetAction("idle");
    blind.SetFeet({60.f, 100.f});
    const sf::Image image = Render(blind, "11-sin-atlas");
    EXPECT_TRUE(!blind.Fragments().empty() && At(image, 60, 80) == BACKGROUND);
  }
} // namespace

int main() {
  TestDrawing();
  TestFeetAndRevisions();
  TestMissingPage();
  return TestSupport::Result();
}
