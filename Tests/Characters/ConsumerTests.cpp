#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "Managers/ResourceManager.h"
#include "Managers/SaveManager.h"
#include "Scene/ProjectRegistry.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <array>
#include <cstdio>
#include <filesystem>
#include <span>
#include <string>

// Consumidor técnico de character-2d (5A.4): enlaza el motor como un juego y abre su catálogo por la tabla del registro generado.
namespace GeneratedProjects {
  namespace {
    // Las filas con la forma exacta que emite ae-project registry (tools.project_publish la comprueba), ordenadas por projectId.
    constexpr std::array<CatalogReference, 1> CATALOG_REFERENCES = {{
        {"FixtureA", "fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"},
    }};
  } // namespace

  std::span<const CatalogReference> CatalogReferences() { return CATALOG_REFERENCES; }
} // namespace GeneratedProjects

namespace {
  namespace fs = std::filesystem;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES;
  constexpr AnimationGroup GROUP = 5; // grupo de animación de la escena consumidora

  void Print(const CharacterProblems &problems) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "  %s\n", DescribeCharacterProblem(problem).c_str());
    }
  }

  // Lo que haría la escena de un juego en Start: su fila del registro, su catálogo y sus páginas, sin CharacterLab.
  void TestOpenFromRegistry() {
    TestSupport::TempWorkspace workspace("ae_characters_consumer");
    for (const char *root : {"A", "Common"}) {
      fs::copy(FIXTURES / root, workspace.Content(), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    }
    // Un proyecto sin catálogo no tiene fila y se ejecuta igual; el que lo declara recibe su referencia exacta.
    EXPECT_FALSE(GeneratedProjects::FindCatalog("Brujula").has_value());
    const std::optional<GeneratedProjects::CatalogReference> row = GeneratedProjects::FindCatalog("FixtureA");
    EXPECT_TRUE(row && row->catalogId == "fixture-a" && row->catalogVersion == "1.0.0");
    if (!row) {
      return;
    }
    const CharacterCatalogReference reference{std::string(row->catalogId), std::string(row->catalogVersion), std::string(row->manifest)};
    CharacterProblems problems;
    // Rutas relativas al directorio de trabajo, como el resto del motor: Content/ junto al ejecutable.
    const auto catalog = CharacterCatalog2D::Load("Content", reference, problems);
    ResourceManager resources;
    AnimationManager animations;
    const auto atlas = CharacterAtlas2D::Load(catalog, resources, problems);
    Print(problems);
    EXPECT_TRUE(catalog && atlas && problems.empty() && catalog->Identity() == "fixture-a@1.0.0");
    if (!catalog || !atlas) {
      return;
    }

    // La apariencia que guardó la herramienta, en un slot del juego; se valida contra el catálogo autorizado y se aplica.
    CharacterAppearance chosen = *catalog->Model().DefaultAppearance("settler", problems);
    chosen.slots["torso"].colors["cloth"] = CharacterColor{0x33, 0x66, 0xCC, 0xFF};
    chosen.slots["tool.right"] = {"lantern01", "standard", {}, true};
    chosen.slots["head"] = {"common:hat01", "standard", {}, true};
    {
      SaveManager save(workspace.Content());
      EXPECT_TRUE(save.WriteSlot("fixturea-hero", 1, chosen.ToJson()));
    }
    SaveManager save(workspace.Content());
    const SlotDocument document = save.ReadSlot("fixturea-hero", 1);
    const std::optional<CharacterAppearance> loaded = CharacterAppearance::FromJson(document.data, "fixturea-hero", problems);
    CharacterSprite2D hero(catalog, "settler", animations, GROUP, atlas);
    EXPECT_TRUE(loaded && hero.ApplyAppearance(*loaded, problems) && hero.Appearance() == *catalog->Model().Validate(chosen, problems));

    // La escena reproduce la acción y conserva el equipo; la herramienta no está en la ruta de carga.
    EXPECT_TRUE(hero.SetAction("walk"));
    hero.SetHeading(sf::Vector2f{1.f, 0.f});
    hero.SetFeet({200.f, 150.f});
    animations.AdvanceGroup(GROUP, 0.25f);
    const std::vector<CharacterDrawFragment> &fragments = hero.Fragments();
    bool lantern = false;
    bool hat = false;
    for (const CharacterDrawFragment &fragment : fragments) {
      lantern = lantern || (fragment.part == "lantern01" && fragment.position == sf::Vector2f(204.f, 127.f));
      hat = hat || fragment.part == "common:hat01";
    }
    EXPECT_TRUE(hero.RequestedView() == CharacterView::E && hero.Frame() == 2 && lantern && hat && !atlas->Catalog().Pages().empty());
    EXPECT_TRUE(atlas->Texture(0) != nullptr && resources.Loaded().textures.size() == atlas->Catalog().Pages().size());
    Print(problems);
  }
} // namespace

int main() {
  TestOpenFromRegistry();
  return TestSupport::Result();
}
