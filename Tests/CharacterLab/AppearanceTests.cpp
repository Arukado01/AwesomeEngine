// Ensamblaje de personajes (5C.1, FAB-05): apariencia, rechazos, dos actores, cuadro al equipar, cobertura y piezas aceptadas en una definición.
#include "CharacterLab/Appearance.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/Workbench.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Templates.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B y Common, cada uno con la forma de Content/
  const AeProject::CharacterCatalogRef FIXTURE_A{"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"};

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  bool AnyContains(const std::vector<std::string> &lines, const std::string &part) {
    return std::ranges::any_of(lines, [&](const std::string &line) { return Contains(line, part); });
  }

  void Print(const std::vector<std::string> &problems, const char *where) {
    for (const std::string &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, problem.c_str());
    }
  }

  void Print(const CharacterProblems &problems, const char *where) {
    for (const CharacterProblem &problem : problems) {
      std::fprintf(stderr, "%s: %s\n", where, DescribeCharacterProblem(problem).c_str());
    }
  }

  std::vector<AeProject::Descriptor> Games(const AeProject::Catalog &catalog, const fs::path &root) {
    std::vector<AeProject::Problem> problems;
    std::vector<AeProject::Descriptor> games;
    for (const AeProject::LoadedProject &project : AeProject::LoadProjects(catalog, root, {}, AeProject::ResolveMode::Plan, problems).projects) {
      games.push_back(project.descriptor);
    }
    for (const AeProject::Problem &problem : problems) {
      std::fprintf(stderr, "validate: %s\n", AeProject::Format(problem).c_str());
    }
    return games;
  }

  // Una pieza de dos variantes para el rig small.v1 de fixture-a: un fragmento en el socket body con la misma región en cada vista dibujada.
  std::string PartJson(const std::string &id, const std::string &slot, const std::string &family, const std::string &layer,
                       const std::vector<std::string> &views, bool mirror) {
    const std::map<std::string, int> frames{{"idle", 2}, {"walk", 8}, {"attack", 4}, {"death", 3}};
    OrderedJson poses = OrderedJson::object();
    for (const auto &[action, count] : frames) {
      OrderedJson byView = OrderedJson::object();
      for (const std::string &view : views) {
        byView[view] = OrderedJson(std::vector<std::string>(static_cast<std::size_t>(count), id + ".r"));
      }
      poses[action] = byView;
    }
    const OrderedJson fragment{{"fragmentId", "main"}, {"layer", layer}, {"socket", "body"}, {"poses", poses}};
    OrderedJson regions = OrderedJson::object();
    regions[id + ".r"] = OrderedJson{{"page", "body"}, {"rect", OrderedJson::array({0, 0, 16, 24})}, {"pivot", OrderedJson::array({8, 18})}};
    OrderedJson art{{"mirror", mirror}, {"hides", OrderedJson::array()}, {"regions", regions}, {"fragments", OrderedJson::array({fragment})}};
    OrderedJson part{{"partId", id},
                     {"slot", slot},
                     {"families", OrderedJson::array({family})},
                     {"variants", OrderedJson::array({"standard", "worn"})},
                     {"channels", OrderedJson::array()},
                     {"visibilityEditable", true}};
    part["representations"] = OrderedJson{{"2d", art}};
    return part.dump(2) + "\n";
  }

  // Un cambio de un slot, sin listas anidadas: GCC avisa de un puntero colgante con ellas.
  std::vector<SlotChange> Change(const std::string &slot, const std::vector<std::string> &accepts, const std::string &fallback) {
    std::vector<SlotChange> changes(1);
    changes[0].slot = slot;
    changes[0].accepts = accepts;
    changes[0].fallback = fallback;
    return changes;
  }

  const CoverageCell *CellOf(const CoverageRow &row, CharacterView view) {
    const auto found = std::ranges::find_if(row.cells, [&](const CoverageCell &cell) { return cell.view == view; });
    return found != row.cells.end() ? &*found : nullptr;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  // Un juego con fixture-a@1.0.0 y cuatro torsos que settler no admite: linen02 encaja, patch03 solo dibuja S, alien04 y tail05 no encajan.
  const TestSupport::TempWorkspace workspace("ae_characterlab_appearance");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Feria", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  const fs::path folder = content / "Characters" / "FixtureA" / "1.0.0";
  RootFixture::Write(folder / "parts" / "linen02.json", PartJson("linen02", "torso", "human.small", "torso", {"S", "E", "N"}, true));
  RootFixture::Write(folder / "parts" / "patch03.json", PartJson("patch03", "torso", "human.small", "torso", {"S"}, false));
  RootFixture::Write(folder / "parts" / "alien04.json", PartJson("alien04", "torso", "aliens", "torso", {"S", "E", "N"}, true));
  RootFixture::Write(folder / "parts" / "tail05.json", PartJson("tail05", "torso", "human.small", "tail", {"S", "E", "N"}, true));
  OrderedJson manifest = OrderedJson::parse(RootFixture::Read(folder / "catalog.json"), nullptr, false);
  EXPECT_TRUE(manifest.is_object());
  for (const char *part : {"parts/linen02.json", "parts/patch03.json", "parts/alien04.json", "parts/tail05.json"}) {
    manifest["parts"].push_back(part);
  }
  RootFixture::Write(folder / "catalog.json", manifest.dump(2) + "\n");
  const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Feria"));
  RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor), FIXTURE_A));

  Workbench bench;
  bench.Sync(root, Games(generator, root), 1);
  EXPECT_TRUE(bench.Select("Feria") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.0");
  Print(bench.Catalog().problems, "catalog");
  const std::shared_ptr<const CharacterCatalog2D> catalog = bench.Catalog().catalog;
  if (!catalog) {
    return TestSupport::Result();
  }
  const CharacterDefinition *settler = catalog->Model().FindDefinition("settler");
  EXPECT_TRUE(settler != nullptr);
  if (settler == nullptr) {
    return TestSupport::Result();
  }

  // 1. Lo que puede ir en cada slot: mismo slot, la familia de la definición y dibujada para su rig; también lo ya admitido.
  EXPECT_TRUE(CompatibleParts(*catalog, *settler, "torso") == (std::vector<std::string>{"linen01", "linen02", "patch03"}));
  EXPECT_TRUE(CompatibleParts(*catalog, *settler, "head") == (std::vector<std::string>{"common:hat01"}));
  EXPECT_TRUE(CompatibleParts(*catalog, *settler, "tool.right") == (std::vector<std::string>{"lantern01"}));
  EXPECT_TRUE(CompatibleParts(*catalog, *settler, "tail").empty());

  // 2. La apariencia inicial (paso 4): la reserva del único slot obligatorio, su primera variante y su canal en blanco.
  CharacterProblems problems;
  std::optional<AppearanceDraft> first = AppearanceDraft::Start(catalog, "settler", problems);
  EXPECT_TRUE(first.has_value() && problems.empty());
  if (!first) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(!first->Dirty() && first->Definition() == settler && first->Applied().slots.size() == 1);
  EXPECT_TRUE(first->Applied().slots.at("torso").part == "linen01" && first->Applied().slots.at("torso").variant == "standard" &&
              first->Applied().slots.at("torso").colors.at("cloth") == CharacterColor{});
  EXPECT_FALSE(AppearanceDraft::Start(catalog, "nadie", problems).has_value());
  EXPECT_TRUE(!problems.empty() && problems.back().code == "unknown-definition");
  problems.clear();

  // 3. Cambios en la que se edita; la aplicada no cambia hasta «Aplicar», que la valida y la normaliza (pasos 5 y 6).
  constexpr CharacterColor RED{200, 30, 30, 255};
  first->SetPart("face", "face01");
  first->SetPart("tool.right", "lantern01");
  first->SetColor("torso", "cloth", RED);
  EXPECT_TRUE(first->Dirty() && first->Applied().slots.size() == 1);
  EXPECT_TRUE(first->Apply(problems) && problems.empty() && !first->Dirty());
  Print(problems, "apply");
  EXPECT_TRUE(first->Applied().slots.size() == 3 && first->Applied().slots.at("torso").colors.at("cloth") == RED &&
              first->Applied().slots.at("tool.right").part == "lantern01");

  // 4. Un rechazo dice el slot y la regla, y la aplicada se queda como estaba; «Cancelar» vuelve a ella.
  first->SetVisible("face", false);
  EXPECT_FALSE(first->Apply(problems));
  EXPECT_TRUE(first->Dirty() && first->Applied().slots.at("face").visible);
  EXPECT_TRUE(problems.size() == 1 && problems[0].code == "visibility-locked" && SlotOf(*settler, problems[0]) == "face");
  problems.clear();
  first->Cancel();
  EXPECT_TRUE(!first->Dirty() && first->Editing() == first->Applied());
  first->SetPart("torso", "linen02"); // existe, pero el slot no la admite
  EXPECT_FALSE(first->Apply(problems));
  EXPECT_TRUE(problems.size() == 1 && problems[0].code == "incompatible-part" && SlotOf(*settler, problems[0]) == "torso");
  problems.clear();
  first->Cancel();
  // Un ID de slot con punto: «slots.tool.right.visible» es de tool.right; un campo que no es de un slot no nombra ninguno.
  EXPECT_TRUE(SlotOf(*settler, CharacterProblem{"visibility-locked", "", "", "slots.tool.right.visible", "", ""}) == "tool.right");
  EXPECT_TRUE(SlotOf(*settler, CharacterProblem{"excluded-parts", "", "", "slots.torso", "", ""}) == "torso");
  EXPECT_TRUE(SlotOf(*settler, CharacterProblem{"unknown-slot", "", "", "slots.toolbox.partId", "", ""}).empty());
  EXPECT_TRUE(SlotOf(*settler, CharacterProblem{"unknown-definition", "", "", "definitionId", "", ""}).empty());
  // Un slot opcional se puede vaciar; uno obligatorio vacío recupera su reserva al validar: nunca queda vacío.
  first->SetPart("tool.right", "");
  EXPECT_TRUE(first->Apply(problems) && !first->Applied().slots.contains("tool.right"));
  first->SetPart("tool.right", "lantern01");
  EXPECT_TRUE(first->Apply(problems) && first->Applied().slots.contains("tool.right"));
  std::optional<AppearanceDraft> required = AppearanceDraft::Start(catalog, "settler", problems);
  EXPECT_TRUE(required.has_value());
  if (required) {
    required->SetPart("torso", "");
    EXPECT_TRUE(required->Apply(problems) && required->Applied().slots.at("torso").part == "linen01");
  }
  Print(problems, "apply");
  problems.clear();

  // 5. Dos actores sobre el mismo catálogo, cada uno con su apariencia: aplicar a uno no cambia el otro (FAB-05).
  std::optional<AppearanceDraft> second = AppearanceDraft::Start(catalog, "settler", problems);
  EXPECT_TRUE(second.has_value());
  if (!second) {
    return TestSupport::Result();
  }
  AnimationManager animations;
  CharacterSprite2D one(catalog, "settler", animations, 1);
  CharacterSprite2D two(catalog, "settler", animations, 2);
  one.SetView(CharacterView::S);
  two.SetView(CharacterView::S);
  EXPECT_TRUE(one.SetAction("walk") && two.SetAction("walk"));
  EXPECT_TRUE(one.ApplyAppearance(first->Applied(), problems) && two.ApplyAppearance(second->Applied(), problems));
  const std::vector<CharacterDrawFragment> oneBefore = one.Fragments();
  const std::size_t twoBefore = two.Fragments().size();
  second->SetPart("hair", "short02");
  EXPECT_TRUE(second->Apply(problems) && two.ApplyAppearance(second->Applied(), problems));
  EXPECT_TRUE(one.Appearance() == first->Applied() && two.Appearance() == second->Applied() && one.Appearance() != two.Appearance());
  EXPECT_TRUE(two.Fragments().size() == twoBefore + 1 && one.Fragments() == oneBefore);

  // 6. Equipar a mitad de una acción conserva su cuadro (paso 8): el reloj del actor no se toca.
  animations.AdvanceGroup(2, 3.5f / 8.f); // walk va a 8 cuadros por segundo
  EXPECT_TRUE(two.Frame() == 3 && one.Frame() == 0);
  second->SetColor("hair", "hair", RED);
  EXPECT_TRUE(second->Apply(problems) && two.ApplyAppearance(second->Applied(), problems) && two.Frame() == 3);
  Print(problems, "actores");
  problems.clear();

  // 7. La cobertura (pasos 7 y 9): S, E y N propias y W con el espejo de E, también con la linterna, que no se refleja pero dibuja su W.
  std::vector<std::string> coverageProblems;
  const std::vector<CoverageRow> rows = Coverage(*catalog, first->Applied(), coverageProblems);
  Print(coverageProblems, "coverage");
  EXPECT_TRUE(coverageProblems.empty() && rows.size() == 4);
  const auto walk = std::ranges::find_if(rows, [](const CoverageRow &row) { return row.action == "walk"; });
  EXPECT_TRUE(walk != rows.end());
  if (walk != rows.end()) {
    EXPECT_TRUE(walk->clip == "walk" && walk->frames == 8 && walk->cells.size() == 4);
    const CoverageCell *south = CellOf(*walk, CharacterView::S);
    const CoverageCell *north = CellOf(*walk, CharacterView::N);
    const CoverageCell *west = CellOf(*walk, CharacterView::W);
    EXPECT_TRUE(south != nullptr && south->source && south->source->Authored());
    EXPECT_TRUE(north != nullptr && north->source && north->source->Authored());
    EXPECT_TRUE(west != nullptr && west->source && west->source->mirror && west->source->from == CharacterView::E);
  }

  // 8. Aceptar piezas en la definición (04 §6.3): el plan se valida entero antes de confirmar y solo amplía; nada llega a Content/.
  const std::map<std::string, std::string> before = RootFixture::Snapshot(content);
  const std::string descriptorBefore = RootFixture::Read(descriptor);
  std::vector<std::string> planProblems;
  const auto refused = [&](const std::vector<SlotChange> &slots, const std::string &expected, std::string_view definition = "settler") {
    planProblems.clear();
    const bool none = !bench.PlanDefinitionPublish(definition, slots, planProblems).has_value();
    if (!none || !AnyContains(planProblems, expected)) {
      std::fprintf(stderr, "se esperaba un rechazo con «%s»\n", expected.c_str());
      Print(planProblems, "plan");
    }
    return none && AnyContains(planProblems, expected);
  };
  EXPECT_TRUE(refused(Change("torso", {"linen01"}, "linen01"), "nothing changes"));
  EXPECT_TRUE(refused(Change("torso", {"linen02"}, "linen02"), "already accepts 'linen01'"));
  EXPECT_TRUE(refused(Change("torso", {"linen01"}, "linen02"), "must be one of its accepted parts"));
  EXPECT_TRUE(refused(Change("torso", {"linen01", "linen01"}, "linen01"), "twice"));
  EXPECT_TRUE(refused(Change("torso", {"linen01", "linen09"}, "linen01"), "has no part 'linen09'"));
  EXPECT_TRUE(refused(Change("cape", {"linen01"}, ""), "has no slot 'cape'"));
  EXPECT_TRUE(refused(Change("torso", {"linen01", "linen02"}, "linen01"), "has no definition 'nadie'", "nadie"));
  // Con patch03 hay combinaciones sin arte en E, N y W: el Character System rechaza la versión con la cobertura de cada una.
  EXPECT_TRUE(refused(Change("torso", {"linen01", "patch03"}, "linen01"), "does not validate with these slots"));
  EXPECT_TRUE(AnyContains(planProblems, "missing-coverage") && AnyContains(planProblems, "patch03"));
  EXPECT_TRUE(refused(Change("torso", {"linen01", "alien04"}, "linen01"), "incompatible-part"));
  EXPECT_TRUE(RootFixture::Snapshot(content) == before && RootFixture::Read(descriptor) == descriptorBefore && !fs::exists(PublishFolder(root, "Feria")));

  planProblems.clear();
  std::optional<PublishPlan> plan = bench.PlanDefinitionPublish("settler", Change("torso", {"linen01", "linen02"}, "linen02"), planProblems);
  Print(planProblems, "plan");
  EXPECT_TRUE(plan.has_value() && planProblems.empty());
  if (!plan) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(plan->project == "Feria" && plan->definition == "settler" && plan->definitionFile == "definitions/settler.json" && plan->part.empty());
  EXPECT_TRUE(plan->to.catalogVersion == "1.1.0" && plan->to.manifest == "Characters/FixtureA/1.1.0/catalog.json" && !plan->resumed && plan->skipped.empty());
  EXPECT_TRUE(plan->created == (std::vector<std::string>{"Characters/FixtureA/1.1.0/catalog.json", "Characters/FixtureA/1.1.0/definitions/settler.json",
                                                         "Characters/FixtureA/1.1.0/migrations/1.0.0-1.1.0.json"}));
  const auto copied = [&](const std::string &file) { return std::ranges::find(plan->copied, file) != plan->copied.end(); };
  EXPECT_TRUE(!copied("Characters/FixtureA/1.1.0/definitions/settler.json") && copied("Characters/FixtureA/1.1.0/definitions/scout.json") &&
              copied("Characters/FixtureA/1.1.0/parts/linen02.json") && copied("Textures/FixtureA/1.1.0/body.png"));
  // El registro nuevo cambia el torso y nada más; el manifiesto sigue citando la definición en el mismo archivo.
  const std::string oldRecordBytes = RootFixture::Read(folder / "definitions" / "settler.json");
  const OrderedJson oldRecord = OrderedJson::parse(oldRecordBytes);
  OrderedJson expected = oldRecord;
  expected["slots"][0]["accepts"] = OrderedJson::array({"linen01", "linen02"});
  expected["slots"][0]["fallback"] = "linen02";
  EXPECT_TRUE(OrderedJson::parse(plan->definitionBytes) == expected);
  const OrderedJson newManifest = OrderedJson::parse(plan->manifestBytes);
  EXPECT_TRUE(newManifest["catalogVersion"] == "1.1.0" && newManifest["definitions"] == manifest["definitions"] && newManifest["parts"] == manifest["parts"] &&
              newManifest["pages"][0]["texture"] == "FixtureA/1.1.0/body.png" && newManifest["migrations"] == OrderedJson::array({"migrations/1.0.0-1.1.0.json"}));
  EXPECT_TRUE(RootFixture::Snapshot(content) == before && !fs::exists(PublishFolder(root, "Feria"))); // preparar no deja nada

  // Otro escritor cambia el descriptor entre el plan y la confirmación: no se escribe nada y se pide repetir.
  RootFixture::Write(descriptor, descriptorBefore + "\n");
  const PublishResult conflict = bench.PublishDefinition(generator, *plan);
  EXPECT_TRUE(!conflict.ok && conflict.retry && !conflict.installed && RootFixture::Snapshot(content) == before);
  RootFixture::Write(descriptor, descriptorBefore);
  // Un plan de pieza no se publica como definición.
  PublishPlan partPlan = *plan;
  partPlan.definition.clear();
  EXPECT_TRUE(!bench.PublishDefinition(generator, partPlan).ok);

  const PublishResult published = bench.PublishDefinition(generator, *plan);
  if (!published.ok) {
    std::fprintf(stderr, "publish: %s\n", published.message.c_str());
  }
  EXPECT_TRUE(published.ok && published.installed);
  EXPECT_TRUE(Contains(RootFixture::Read(descriptor), "Characters/FixtureA/1.1.0/catalog.json"));
  EXPECT_TRUE(RootFixture::Read(folder / "definitions" / "settler.json") == oldRecordBytes); // la versión anterior no cambia
  bench.Sync(root, Games(generator, root), 2);
  const std::shared_ptr<const CharacterCatalog2D> next = bench.Catalog().catalog;
  EXPECT_TRUE(next && next->Identity() == "fixture-a@1.1.0");
  if (!next) {
    return TestSupport::Result();
  }
  const CharacterDefinition *widened = next->Model().FindDefinition("settler");
  EXPECT_TRUE(widened != nullptr && widened->FindSlot("torso")->accepts == (std::vector<std::string>{"linen01", "linen02"}) &&
              widened->FindSlot("torso")->fallback == "linen02");

  // 9. Los actores pasan a la versión nueva conservando lo suyo, y ya pueden llevar la pieza aceptada con su variante.
  EXPECT_TRUE(first->Rebase(next, problems) && first->Applied().catalogVersion == "1.1.0" && first->Applied().slots.at("torso").part == "linen01" &&
              first->Applied().slots.size() == 3 && !first->Dirty());
  first->SetPart("torso", "linen02");
  EXPECT_TRUE(first->Apply(problems) && first->Applied().slots.at("torso").variant == "standard");
  first->SetVariant("torso", "worn");
  EXPECT_TRUE(first->Apply(problems) && first->Applied().slots.at("torso").variant == "worn");
  std::optional<AppearanceDraft> fresh = AppearanceDraft::Start(next, "settler", problems);
  EXPECT_TRUE(fresh && fresh->Applied().slots.at("torso").part == "linen02"); // la reserva nueva
  // De vuelta a la versión anterior, linen02 no vale: vuelve a la apariencia inicial de esa versión.
  EXPECT_FALSE(first->Rebase(catalog, problems));
  EXPECT_TRUE(first->Applied().catalogVersion == "1.0.0" && first->Applied().slots.size() == 1 && first->Applied().slots.at("torso").part == "linen01");
  // Una apariencia guardada con la versión anterior migra por el paso identidad que publica la nueva.
  CharacterMigrationReport report;
  const std::optional<CharacterAppearance> migrated = MigrateCharacterAppearance(second->Applied(), next->Migrations(), next->Model(), report, problems);
  Print(problems, "migrate");
  EXPECT_TRUE(migrated && migrated->catalogVersion == "1.1.0" && migrated->slots == second->Applied().slots);

  // 10. Sin proyecto elegido no hay nada que publicar.
  Workbench idle;
  planProblems.clear();
  EXPECT_TRUE(!idle.PlanDefinitionPublish("settler", Change("torso", {"linen01", "linen02"}, "linen01"), planProblems) && AnyContains(planProblems, "choose a project"));
  return TestSupport::Result();
}
