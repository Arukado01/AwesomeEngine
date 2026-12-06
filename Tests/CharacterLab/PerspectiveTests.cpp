// Perfiles de perspectiva (5E.4, 04 §11; FAB-09, FAB-11 y las partes de 5E de FAB-10 y FAB-12): las variantes cenital, isométrica y lateral
// de una familia, hechas y publicadas con CharacterLab. Cada una tiene su rig, su definición, sus piezas y su clip de caminar; resuelve su
// cobertura; el arte de una no vale en otra; su equipo cae en su sitio en cada vista; y un juego que solo enlaza el motor las carga.
#include "CharacterLab/Appearance.h"
#include "CharacterLab/Inspection.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/SavedAppearance.h"
#include "CharacterLab/Workbench.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "PerspectiveFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <string>
#include <vector>

namespace {
  using namespace PerspectiveFixture;
  using Catalog = std::shared_ptr<const CharacterCatalog2D>;
  using Row = std::array<std::string, 3>; // catálogo, versión y manifiesto, como los compila el registro

  const fs::path CONSUMER = AE_TEST_JOURNEY_CONSUMER; // la escena del juego, que solo enlaza el motor

  void Print(const CharacterProblems &problems, const char *where) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, DescribeCharacterProblem(problem).c_str());
    }
  }

  bool Near(sf::Vector2f a, sf::Vector2f b, float tolerance = 1.f) { return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance; }

  // La fila del juego en el registro que ae-project acaba de regenerar.
  std::optional<Row> RegistryRow(const fs::path &out, const std::string &project) {
    for (const fs::path &file : {out / "Generated" / "ProjectRegistry.cpp", out / "ProjectRegistry.cpp"}) {
      if (!fs::exists(file)) {
        continue;
      }
      const std::string text = RootFixture::Read(file);
      const std::regex row(R"re(\{"([^"]+)", "([^"]+)", "([^"]+)", "(Characters/[^"]+/catalog\.json)"\})re");
      for (auto match = std::sregex_iterator(text.begin(), text.end(), row); match != std::sregex_iterator(); ++match) {
        if ((*match)[1] == project) {
          return Row{(*match)[2], (*match)[3], (*match)[4]};
        }
      }
    }
    return std::nullopt;
  }

  // La escena del juego en su propio proceso, lanzado desde la raíz como el juego, con la fila de su tabla; devuelve su informe.
  nlohmann::json Play(const fs::path &root, const Row &row, const std::string &slot, const std::string &save, const std::string &definition) {
    const std::string command = "\"" + CONSUMER.string() + "\" --project Pista --catalog " + row[0] + " --version " + row[1] + " --manifest " + row[2] + " --slot " + slot +
                                " --save " + save + " --definition " + definition + " --action walk --mark step.right";
    const fs::path previous = fs::current_path();
    fs::current_path(root);
    std::string output;
    if (FILE *pipe = _popen(("\"" + command + "\"").c_str(), "r")) { // cmd /c quita las comillas de fuera: el resto llega tal cual
      char buffer[4096];
      while (std::fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        output += buffer;
      }
      (void)_pclose(pipe);
    }
    fs::current_path(previous);
    const std::size_t start = output.rfind("\n{");
    const nlohmann::json report = nlohmann::json::parse(start == std::string::npos ? output : output.substr(start + 1), nullptr, false);
    if (report.is_discarded() || !report.value("problems", nlohmann::json::array()).empty()) {
      std::fprintf(stderr, "consumidor %s: %s\n", definition.c_str(), output.c_str());
    }
    return report;
  }

  // De dónde sale una vista en el informe del juego.
  const nlohmann::json *ViewOf(const nlohmann::json &report, const char *view) {
    const auto views = report.find("views");
    if (views == report.end() || !views->is_array()) {
      return nullptr;
    }
    const auto found = std::ranges::find_if(*views, [&](const nlohmann::json &item) { return item.value("view", std::string()) == view; });
    return found != views->end() ? &*found : nullptr;
  }

  // La apariencia de una variante con todo su equipo: sus tres piezas de reserva, la espada y el casco.
  std::optional<CharacterAppearance> Armed(const CharacterCatalog2D &catalog, const Variant &variant) {
    CharacterProblems problems;
    std::optional<CharacterAppearance> appearance = catalog.Model().DefaultAppearance(variant.definition, problems);
    if (appearance) {
      appearance->slots["tool.right"].part = "sword" + variant.suffix;
      appearance->slots["tool.right"].variant = "standard";
      appearance->slots["helmet"].part = "helmet" + variant.suffix;
      appearance->slots["helmet"].variant = "standard";
      appearance = catalog.Model().Validate(*appearance, problems);
    }
    Print(problems, variant.definition.c_str());
    return appearance;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_perspectives");
  const fs::path root = workspace.Root() / "Hecho";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  std::string problem;
  std::vector<std::string> problems;
  const bool seeded = SeedFamily(root, problem);
  EXPECT_TRUE(seeded);
  if (!seeded) {
    std::fprintf(stderr, "seed: %s\n", problem.c_str());
    return TestSupport::Result();
  }
  const std::vector<Variant> variants = Variants();
  const ActionSpec walk = Actions()[1];

  Workbench bench;
  int revision = 1;
  bench.Sync(root, Games(generator, root), revision);
  EXPECT_TRUE(bench.Select("Pista"));
  Catalog catalog = bench.Catalog().catalog;
  const auto reopen = [&](const char *version) {
    bench.Sync(root, Games(generator, root), ++revision);
    catalog = bench.Catalog().catalog;
    const bool same = catalog && catalog->Identity() == std::string("walker-test@") + version;
    EXPECT_TRUE(same);
    if (!same) {
      std::fprintf(stderr, "expected walker-test@%s and the catalog is %s\n", version, catalog ? catalog->Identity().c_str() : "missing");
      Print(bench.Catalog().problems, "catálogo");
    }
    return same;
  };
  if (!reopen("1.0.0")) {
    return TestSupport::Result();
  }
  // La partida: una definición, un rig cenital y las quince piezas, cinco por variante. Las de la isométrica y la lateral dicen su proyección.
  EXPECT_TRUE(catalog->Model().Definitions().size() == 1 && catalog->Rigs().size() == 1 && catalog->Model().Parts().size() == 15 &&
              catalog->FindArt("torso")->projection.empty() && catalog->FindArt("torso.iso")->projection == "isometric" &&
              catalog->FindArt("sword.side")->projection == "side-scroller" && catalog->FindRig("walker.v1")->SocketIndex("hand.right").has_value());

  // 1. La ficha de pieza dice para qué proyección está dibujada (04 §11.2): el torso de partida, para la cenital. Es PATCH.
  {
    PartChange drawn;
    drawn.projection = "frontal";
    problems.clear();
    EXPECT_FALSE(bench.PlanPartEdit("torso", drawn, problems).has_value() || !AnyWith(problems, {"topdown, isometric or side-scroller"}));
    drawn.projection = "topdown";
    problems.clear();
    const std::optional<PublishPlan> plan = bench.PlanPartEdit("torso", drawn, problems);
    Print(problems, "proyección del torso");
    EXPECT_TRUE(plan && plan->patch && plan->to.catalogVersion == "1.0.1" && bench.PublishPartEdit(generator, *plan).ok);
  }
  if (!reopen("1.0.1")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(catalog->FindArt("torso")->projection == "topdown" && catalog->FindArt("legs")->projection.empty());

  // 2. El rig de cada variante nueva, con su proyección, hecho con las operaciones del panel y publicado: una MINOR cada uno.
  const char *rigVersions[] = {"", "1.1.0", "1.2.0"};
  for (std::size_t v = 1; v < variants.size(); ++v) {
    const Variant &variant = variants[v];
    EXPECT_TRUE(bench.CreateRig(variant.rig, CANVAS, FEET, variant.directions, variant.projection, problem) && bench.Rig() != nullptr);
    if (bench.Rig() == nullptr) {
      std::fprintf(stderr, "%s: %s\n", variant.rig.c_str(), problem.c_str());
      return TestSupport::Result();
    }
    const bool built = BuildRig(*bench.Rig(), variant, problem);
    EXPECT_TRUE(built && bench.CheckRig());
    if (!built || !bench.RigChecked().catalog) {
      std::fprintf(stderr, "%s: %s\n", variant.rig.c_str(), problem.c_str());
      Print(bench.RigChecked().problems, variant.rig.c_str());
    }
    problems.clear();
    const std::optional<PublishPlan> plan = bench.PlanRigPublish(problems);
    Print(problems, variant.rig.c_str());
    EXPECT_TRUE(plan && !plan->patch && plan->to.catalogVersion == rigVersions[v] && bench.PublishRig(generator, *plan).ok);
    if (!reopen(rigVersions[v])) {
      return TestSupport::Result();
    }
    const CharacterRig2D *rig = catalog->FindRig(variant.rig);
    EXPECT_TRUE(rig != nullptr && rig->projection == variant.projection && rig->directions == variant.directions &&
                rig->Outputs().size() == static_cast<std::size_t>(variant.directions));
  }

  // 3. La definición de cada variante (FAB-09): la misma familia y los mismos slots que la de partida, con su rig y, en cada slot, las
  // piezas dibujadas para su proyección. Lo que no se puede: sin rig, con un ID ya usado, o sin arte de esa proyección para un slot obligatorio.
  problems.clear();
  EXPECT_FALSE(bench.PlanVariant("walker", "walker.iso", "nobody.v1", problems).has_value() || !AnyWith(problems, {"has no rig 'nobody.v1'"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanVariant("nobody", "walker.iso", "walker.iso.v1", problems).has_value() || !AnyWith(problems, {"has no definition 'nobody'"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanVariant("walker", "walker", "walker.iso.v1", problems).has_value() || !AnyWith(problems, {"already has a definition 'walker'"}));
  problems.clear();
  EXPECT_FALSE(bench.PlanVariant("walker", "Walker.Iso", "walker.iso.v1", problems).has_value() || !AnyWith(problems, {"a definition ID uses lowercase"}));
  // Las piernas y la cabeza de partida no dicen su proyección: no cuentan como arte cenital de otra variante.
  problems.clear();
  EXPECT_FALSE(bench.PlanVariant("walker", "walker.b", "walker.v1", problems).has_value() ||
               !AnyWith(problems, {"the slot 'legs' is required", "no part of the family 'walker' is drawn for the topdown projection"}));
  const char *definitionVersions[] = {"", "1.3.0", "1.4.0"};
  for (std::size_t v = 1; v < variants.size(); ++v) {
    const Variant &variant = variants[v];
    problems.clear();
    const std::optional<PublishPlan> plan = bench.PlanVariant("walker", variant.definition, variant.rig, problems);
    Print(problems, variant.definition.c_str());
    EXPECT_TRUE(plan && !plan->patch && plan->newDefinition == variant.definition && plan->to.catalogVersion == definitionVersions[v] && plan->slots.size() == 5 &&
                plan->listed.size() == 1 && plan->listed[0].list == "definitions" && plan->listed[0].file == "definitions/" + variant.definition + ".json");
    EXPECT_TRUE(plan && bench.PublishTemplate(generator, *plan).ok);
    if (!reopen(definitionVersions[v])) {
      return TestSupport::Result();
    }
    const CharacterDefinition *definition = catalog->Model().FindDefinition(variant.definition);
    EXPECT_TRUE(definition != nullptr && definition->family == "walker" && definition->slots.size() == 5 && catalog->RigOf(variant.definition) != nullptr &&
                catalog->RigOf(variant.definition)->id == variant.rig);
    if (definition != nullptr && definition->slots.size() == 5) {
      const CharacterSlot &legs = definition->slots[0];
      const CharacterSlot *tool = definition->FindSlot("tool.right");
      EXPECT_TRUE(legs.id == "legs" && legs.required && legs.fallback == "legs" + variant.suffix && legs.accepts == (std::vector<std::string>{"legs" + variant.suffix}) &&
                  tool != nullptr && !tool->required && tool->accepts == (std::vector<std::string>{"sword" + variant.suffix}));
    }
  }
  EXPECT_TRUE(catalog->Model().Definitions().size() == 3);

  // 4. La caminata de cada variante (FAB-11): la misma acción, walk, con un clip por perspectiva. Cada una se publica con sus piezas.
  const char *walkClips[] = {"walk", "walk.iso", "walk.side"};
  const char *walkVersions[] = {"1.5.0", "1.6.0", "1.7.0"};
  for (std::size_t v = 0; v < variants.size(); ++v) {
    const Variant &variant = variants[v];
    EXPECT_TRUE(bench.EditRig(variant.rig, problem) && bench.Rig() != nullptr && bench.Rig()->Rig().id == variant.rig);
    if (bench.Rig() == nullptr || bench.Rig()->Rig().id != variant.rig) {
      return TestSupport::Result();
    }
    const bool animated = AnimateWalk(*bench.Rig(), variant, walk, walkClips[v], problem);
    EXPECT_TRUE(animated && bench.CheckRig());
    if (!animated || !bench.RigChecked().catalog) {
      std::fprintf(stderr, "%s: %s\n", walkClips[v], problem.c_str());
      Print(bench.RigChecked().problems, walkClips[v]);
    }
    problems.clear();
    const std::optional<PublishPlan> plan = bench.PlanRigPublish(problems);
    Print(problems, walkClips[v]);
    EXPECT_TRUE(plan && !plan->patch && plan->to.catalogVersion == walkVersions[v] && plan->newClips == (std::vector<std::string>{std::string("clips/") + walkClips[v] + ".json"}) &&
                bench.PublishRig(generator, *plan).ok);
    if (!reopen(walkVersions[v])) {
      return TestSupport::Result();
    }
  }
  for (std::size_t v = 0; v < variants.size(); ++v) {
    const CharacterRig2D *rig = catalog->FindRig(variants[v].rig);
    const CharacterClip2D *clip = rig != nullptr ? catalog->ClipOf(*rig, "walk") : nullptr;
    EXPECT_TRUE(clip != nullptr && clip->id == walkClips[v] && clip->frames == 8 && clip->fps == 8.f);
  }
  // Editar la de una no toca las otras: la isométrica pasa a 12 cuadros por segundo, un PATCH, y los otros dos clips y sus rigs siguen
  // byte a byte.
  {
    EXPECT_TRUE(bench.EditRig("walker.iso.v1", problem) && bench.Rig() != nullptr && bench.Clip("walk.iso") != nullptr);
    if (bench.Rig() == nullptr || bench.Clip("walk.iso") == nullptr) {
      return TestSupport::Result();
    }
    CharacterClip2D faster = *bench.Clip("walk.iso");
    faster.fps = 12.f;
    EXPECT_TRUE(bench.Rig()->SetClip(faster, problem) && bench.CheckRig());
    problems.clear();
    const std::optional<PublishPlan> plan = bench.PlanRigPublish(problems);
    Print(problems, "caminata isométrica a 12");
    EXPECT_TRUE(plan && plan->patch && plan->to.catalogVersion == "1.7.1" && plan->files.size() == 1 && plan->files[0].path == "clips/walk.iso.json" &&
                bench.PublishRig(generator, *plan).ok);
    if (!reopen("1.7.1")) {
      return TestSupport::Result();
    }
    for (const char *file : {"clips/walk.json", "clips/walk.side.json", "rigs/walker.v1.json", "rigs/walker.side.v1.json", "rigs/walker.iso.v1.json", "parts/legs.json",
                             "parts/legs.side.json"}) {
      EXPECT_TRUE(RootFixture::Read(content / "Characters/Walker/1.7.1" / file) == RootFixture::Read(content / "Characters/Walker/1.7.0" / file));
    }
    EXPECT_TRUE(catalog->FindClip("walk.iso")->fps == 12.f && catalog->FindClip("walk")->fps == 8.f && catalog->FindClip("walk.side")->fps == 8.f);
  }

  // 5. Cada variante resuelve su cobertura (FAB-09): cada salida de su selector, en reposo y andando, con arte propio, con el espejo de la
  // lateral o con su vista de lado; y su equipo cae en su sitio en cada una (FAB-10): la espada, con su agarre en la mano a un píxel, y el
  // casco, que tapa la cabeza.
  for (const Variant &variant : variants) {
    CharacterProblems coverage;
    const CharacterRig2D *rig = catalog->RigOf(variant.definition);
    EXPECT_TRUE(rig != nullptr && catalog->Model().Covers(variant.definition, "2d", coverage) && coverage.empty());
    Print(coverage, variant.definition.c_str());
    const std::optional<CharacterAppearance> armed = Armed(*catalog, variant);
    EXPECT_TRUE(armed.has_value());
    if (rig == nullptr || !armed) {
      continue;
    }
    const CharacterPart2D *sword = catalog->FindArt("sword" + variant.suffix);
    EXPECT_TRUE(sword != nullptr && !sword->regions.empty());
    for (const char *action : {"idle", "walk"}) {
      AnimationManager animations;
      CharacterSprite2D plain(catalog, variant.definition, animations, 1);
      CharacterSprite2D geared(catalog, variant.definition, animations, 2);
      CharacterProblems applying;
      EXPECT_TRUE(plain.Valid() && geared.Valid() && geared.ApplyAppearance(*armed, applying) && plain.SetAction(action) && geared.SetAction(action));
      Print(applying, variant.definition.c_str());
      // Un cuadro adelante: en caminar, con la pose ya cambiada.
      animations.AdvanceGroup(1, 0.2f);
      animations.AdvanceGroup(2, 0.2f);
      for (const CharacterView view : rig->Outputs()) {
        plain.SetView(view);
        geared.SetView(view);
        const std::optional<CharacterViewSource> source = geared.ResolvedView();
        const bool authored = std::ranges::find(variant.views, view) != variant.views.end();
        EXPECT_TRUE(source.has_value() && plain.ResolvedView().has_value() && plain.Fragments().size() == 6 && geared.Fragments().size() == 7);
        if (!source) {
          std::fprintf(stderr, "%s %s %s: no view resolves\n", variant.definition.c_str(), action, ViewText(view).c_str());
          continue;
        }
        // De dónde sale: dibujada, o, en la lateral, la izquierda por espejo de la derecha y las de frente y de espaldas con la de lado.
        EXPECT_TRUE(authored ? source->Authored() : (source->from == CharacterView::E && source->mirror == (view == CharacterView::W)));
        const Inspection seen = Inspect(geared, *rig, sf::Vector2f(200.f, 150.f));
        const auto hand = std::ranges::find_if(seen.sockets, [](const SocketSpot &spot) { return spot.socket == "hand.right"; });
        const auto blade = std::ranges::find_if(seen.fragments, [&](const FragmentSpot &spot) { return spot.part == "sword" + variant.suffix; });
        const bool found = hand != seen.sockets.end() && blade != seen.fragments.end() && sword != nullptr && !sword->regions.empty();
        EXPECT_TRUE(found);
        if (found) {
          // El agarre es el pivote del dibujo: desde su esquina, a la derecha y abajo; reflejado, se cuenta desde el otro lado.
          const CharacterPoint pivot = sword->regions.front().pivot;
          const float across = blade->flipped ? static_cast<float>(blade->rect.width - 1 - pivot.x) : static_cast<float>(pivot.x);
          const bool gripped = Near(blade->corner + sf::Vector2f(across, static_cast<float>(pivot.y)), hand->position) && blade->flipped == source->mirror;
          EXPECT_TRUE(gripped);
          if (!gripped) {
            std::fprintf(stderr, "%s %s %s: the sword is at (%.1f, %.1f) and the hand at (%.1f, %.1f)\n", variant.definition.c_str(), action, ViewText(view).c_str(),
                         static_cast<double>(blade->corner.x), static_cast<double>(blade->corner.y), static_cast<double>(hand->position.x),
                         static_cast<double>(hand->position.y));
          }
        }
        // Las prioridades de ocultación: con el casco, la capa de la cabeza no se dibuja; sin él, sí. El casco va delante del torso.
        const auto layerOf = [](const std::vector<CharacterDrawFragment> &fragments, std::string_view layer) {
          return std::ranges::find_if(fragments, [&](const CharacterDrawFragment &fragment) { return fragment.layer == layer; });
        };
        const std::vector<CharacterDrawFragment> &worn = geared.Fragments();
        EXPECT_TRUE(layerOf(worn, "head") == worn.end() && layerOf(worn, "helmet") != worn.end() && layerOf(plain.Fragments(), "head") != plain.Fragments().end() &&
                    layerOf(worn, "helmet")->depth > layerOf(worn, "torso")->depth && layerOf(worn, "tool")->depth > layerOf(worn, "helmet")->depth);
      }
    }
  }

  // 6. Sin conversión entre familias (04 §11.2): el torso cenital no se admite en la variante isométrica, y el diagnóstico dice la pieza, su
  // proyección, la definición y su rig. Una apariencia de la isométrica tampoco lo puede llevar.
  {
    SlotChange foreign;
    foreign.slot = "torso";
    foreign.accepts = {"torso.iso", "torso"};
    problems.clear();
    EXPECT_FALSE(bench.PlanDefinitionPublish("walker.iso", std::vector<SlotChange>(1, foreign), problems).has_value() ||
                 !AnyWith(problems, {"foreign-projection", "the part 'torso' is drawn for the topdown projection", "walker.iso", "walker.iso.v1", "isometric"}));
    // El panel tampoco la ofrece: para el torso de la isométrica solo encaja el suyo.
    const CharacterDefinition *iso = catalog->Model().FindDefinition("walker.iso");
    EXPECT_TRUE(iso != nullptr && CompatibleParts(*catalog, *iso, "torso") == (std::vector<std::string>{"torso.iso"}));
    CharacterProblems refused;
    std::optional<CharacterAppearance> crossed = catalog->Model().DefaultAppearance("walker.iso", refused);
    EXPECT_TRUE(crossed.has_value());
    if (crossed) {
      crossed->slots["torso"].part = "torso.side";
      EXPECT_TRUE(!catalog->Model().Validate(*crossed, refused).has_value() && !refused.empty());
    }
  }

  // 7. Un juego sin CharacterLab (FAB-12): la apariencia de cada variante, guardada desde CharacterLab, la carga un proceso que solo enlaza
  // el motor, con la fila del registro regenerado. Reproduce la caminata con una marca por paso y conserva su equipo tras guardar y volver.
  const fs::path out = workspace.Root() / "registro";
  EXPECT_TRUE(RootFixture::Cli({"registry", "--root", AeProject::Text::PathToUtf8(root), "--out", AeProject::Text::PathToUtf8(out)}) == 0);
  const std::optional<Row> row = RegistryRow(out, "Pista");
  EXPECT_TRUE(row && *row == (Row{"walker-test", "1.7.1", "Characters/Walker/1.7.1/catalog.json"}));
  if (!row) {
    return TestSupport::Result();
  }
  const char *names[] = {"cenital", "isometrica", "lateral"};
  for (std::size_t v = 0; v < variants.size(); ++v) {
    const Variant &variant = variants[v];
    const std::optional<CharacterAppearance> armed = Armed(*catalog, variant);
    EXPECT_TRUE(armed && bench.SaveAppearance(names[v], *armed, false).empty());
    const std::string slot = std::string("character-pista-") + names[v];
    const nlohmann::json report = Play(root, *row, slot, std::string("pista-") + names[v], variant.definition);
    const bool clean = report.is_object() && report.value("problems", nlohmann::json::array()).empty();
    EXPECT_TRUE(clean);
    if (!clean) {
      continue;
    }
    EXPECT_TRUE(report.value("source", std::string()) == "characterlab" && report.value("hits", -1) == 2 && report.value("stable", false) &&
                report.value("afterMenu", false) && report.value("againSource", std::string()) == "game");
    const nlohmann::json &slots = report["appearance"]["slots"];
    EXPECT_TRUE(report["appearance"].value("definitionId", std::string()) == variant.definition && slots.contains("tool.right") &&
                slots["tool.right"].value("partId", std::string()) == "sword" + variant.suffix && slots["helmet"].value("partId", std::string()) == "helmet" + variant.suffix &&
                slots["legs"].value("partId", std::string()) == "legs" + variant.suffix);
    // Sus páginas son las de su catálogo, y sus vistas, las de su perfil.
    const nlohmann::json textures = report.value("textures", nlohmann::json::array());
    EXPECT_TRUE(!textures.empty() && std::ranges::all_of(textures, [](const nlohmann::json &texture) { return texture.get<std::string>().starts_with("Walker/1.7.1/"); }));
    EXPECT_TRUE(report.value("views", nlohmann::json::array()).size() == static_cast<std::size_t>(variant.directions));
    if (variant.projection == "side-scroller") {
      const nlohmann::json *west = ViewOf(report, "W");
      const nlohmann::json *north = ViewOf(report, "N");
      EXPECT_TRUE(west != nullptr && west->value("from", std::string()) == "E" && west->value("mirror", false) && north != nullptr &&
                  north->value("from", std::string()) == "E" && !north->value("mirror", true));
    }
  }
  return TestSupport::Result();
}
