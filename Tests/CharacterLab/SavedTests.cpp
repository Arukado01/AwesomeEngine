// Apariencias guardadas (5C.2, R38, FAB-04): slot de SaveManager por proyecto y nombre, reabrir con los mismos bytes y migración explícita.
#include "CharacterLab/Appearance.h"
#include "CharacterLab/SavedAppearance.h"
#include "CharacterLab/Workbench.h"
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

  bool AnyCode(const CharacterProblems &problems, const std::string &code) {
    return std::ranges::any_of(problems, [&](const CharacterProblem &problem) { return problem.code == code; });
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

  // Un slot escrito a mano con el sobre de SaveManager, para documentos que CharacterLab no escribiría.
  void WriteSlot(const fs::path &root, const std::string &slot, const nlohmann::json &data) {
    RootFixture::Write(AppearanceFile(root, slot), nlohmann::json{{"schemaVersion", 1}, {"data", data}}.dump(4));
  }

  std::vector<SlotChange> Change(const std::string &slot, const std::vector<std::string> &accepts, const std::string &fallback) {
    std::vector<SlotChange> changes(1);
    changes[0].slot = slot;
    changes[0].accepts = accepts;
    changes[0].fallback = fallback;
    return changes;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  // Un juego, Feria, con fixture-a@1.0.0 y un torso más, linen02, copiado de linen01 para que encaje y cubra lo mismo.
  const TestSupport::TempWorkspace workspace("ae_characterlab_saved");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Feria", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  const fs::path v100 = content / "Characters" / "FixtureA" / "1.0.0";
  OrderedJson linen = OrderedJson::parse(RootFixture::Read(v100 / "parts" / "linen01.json"));
  linen["partId"] = "linen02";
  linen["variants"] = OrderedJson::array({"standard", "worn"});
  RootFixture::Write(v100 / "parts" / "linen02.json", linen.dump(2) + "\n");
  OrderedJson manifest = OrderedJson::parse(RootFixture::Read(v100 / "catalog.json"));
  manifest["parts"].push_back("parts/linen02.json");
  RootFixture::Write(v100 / "catalog.json", manifest.dump(2) + "\n");
  const fs::path descriptor = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Feria"));
  RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor), FIXTURE_A));

  Workbench bench;
  bench.Sync(root, Games(generator, root), 1);
  EXPECT_TRUE(bench.Select("Feria") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.0");
  Print(bench.Catalog().problems, "catalog");
  const std::shared_ptr<const CharacterCatalog2D> first = bench.Catalog().catalog;
  if (!first) {
    return TestSupport::Result();
  }

  // 1. La clave (R38): character-<proyecto en minúsculas>-<nombre>, con las reglas de nombre de SaveManager y su largo máximo.
  std::string problem;
  EXPECT_TRUE(AppearanceSlot("Feria", "heroe", problem) == "character-feria-heroe" && AppearanceSlot("Feria", "mi_heroe-2", problem) == "character-feria-mi_heroe-2");
  EXPECT_TRUE(AppearanceSlot("Feria", "Heroe", problem).empty() && Contains(problem, "lowercase"));
  EXPECT_TRUE(AppearanceSlot("Feria", "-heroe", problem).empty() && AppearanceSlot("Feria", "", problem).empty() && AppearanceSlot("Feria", "a.b", problem).empty());
  EXPECT_TRUE(AppearanceSlot("Fe-ria", "heroe", problem).empty() && Contains(problem, "project ID"));
  EXPECT_TRUE(!AppearanceSlot("Feria", std::string(48, 'a'), problem).empty() && AppearanceSlot("Feria", std::string(49, 'a'), problem).empty() &&
              Contains(problem, "at most 48"));
  EXPECT_TRUE(AppearanceFile(root, "character-feria-heroe") == content / "Slots" / "character-feria-heroe.json");

  // 2. Guardar lo aplicado (paso 10): un slot de SaveManager con solo IDs lógicos; sin sustituir, un nombre usado se rechaza.
  CharacterProblems problems;
  std::optional<AppearanceDraft> draft = AppearanceDraft::Start(first, "settler", problems);
  EXPECT_TRUE(draft.has_value());
  if (!draft) {
    return TestSupport::Result();
  }
  draft->SetPart("face", "face01");
  draft->SetPart("tool.right", "lantern01");
  draft->SetColor("torso", "cloth", CharacterColor{30, 60, 200, 255});
  EXPECT_TRUE(draft->Apply(problems));
  const CharacterAppearance heroe = draft->Applied();
  EXPECT_TRUE(bench.SavedAppearances().empty());
  EXPECT_TRUE(bench.SaveAppearance("heroe", heroe, false).empty());
  const fs::path heroeFile = content / "Slots" / "character-feria-heroe.json";
  const std::string heroeBytes = RootFixture::Read(heroeFile);
  const nlohmann::json envelope = nlohmann::json::parse(heroeBytes, nullptr, false);
  EXPECT_TRUE(envelope.is_object() && envelope["schemaVersion"] == 1 && envelope["data"] == heroe.ToJson());
  EXPECT_TRUE(envelope["data"]["catalogVersion"] == "1.0.0" && !Contains(heroeBytes, "rect") && !Contains(heroeBytes, "page"));
  EXPECT_TRUE(Contains(bench.SaveAppearance("heroe", heroe, false), "already"));
  EXPECT_TRUE(bench.SaveAppearance("aldeana", AppearanceDraft::Start(first, "settler", problems)->Applied(), false).empty());
  EXPECT_TRUE(bench.SavedAppearances() == (std::vector<std::string>{"aldeana", "heroe"}) && SavedAppearances(root, "Granja").empty());
  EXPECT_TRUE(Contains(bench.SaveAppearance("Mala", heroe, false), "lowercase"));

  // 3. Reabrirla en otra sesión de autoría (FAB-04): el mismo documento y, guardada otra vez, los mismos bytes.
  {
    Workbench other;
    other.Sync(root, Games(generator, root), 1);
    EXPECT_TRUE(other.Select("Feria"));
    const SavedAppearance reopened = other.OpenAppearance("heroe");
    Print(reopened.problems, "reabrir");
    EXPECT_TRUE(reopened.appearance && *reopened.appearance == heroe && reopened.bytes == heroeBytes && reopened.slot == "character-feria-heroe");
    EXPECT_TRUE(reopened.appearance && first->Model().Validate(*reopened.appearance, problems) == heroe);
    EXPECT_TRUE(other.SaveAppearance("heroe", *reopened.appearance, true).empty() && RootFixture::Read(heroeFile) == heroeBytes);
  }

  // 4. Lo que no se puede abrir: un nombre sin guardar, un archivo dañado y un documento con un campo que el formato no tiene.
  EXPECT_TRUE(!bench.OpenAppearance("nadie").appearance && AnyContains(bench.OpenAppearance("nadie").problems, "no saved appearance 'nadie'"));
  RootFixture::Write(content / "Slots" / "character-feria-rota.json", "{");
  EXPECT_TRUE(!bench.OpenAppearance("rota").appearance && !bench.OpenAppearance("rota").problems.empty());
  nlohmann::json extra = heroe.ToJson();
  extra["skin"] = "#FFFFFFFF";
  WriteSlot(root, "character-feria-extra", extra);
  EXPECT_TRUE(!bench.OpenAppearance("extra").appearance && !bench.OpenAppearance("extra").problems.empty());
  // Una de otro catálogo no se migra aunque sus IDs existan en este (04 §6.2).
  nlohmann::json foreign = heroe.ToJson();
  foreign["catalogId"] = "fixture-b";
  WriteSlot(root, "character-feria-ajena", foreign);
  const SavedAppearance ajena = bench.OpenAppearance("ajena");
  EXPECT_TRUE(ajena.appearance.has_value());
  if (ajena.appearance) {
    EXPECT_TRUE(!bench.ProposeMigration(*ajena.appearance, problems) && AnyCode(problems, "foreign-catalog"));
    problems.clear();
  }

  // 5. Versiones nuevas: 1.1.0 acepta linen02 (publicada con CharacterLab) y 1.2.0, hecha a mano, la renombra a linen03 con su paso.
  std::vector<std::string> planProblems;
  const std::optional<PublishPlan> widened = bench.PlanDefinitionPublish("settler", Change("torso", {"linen01", "linen02"}, "linen01"), planProblems);
  Print(planProblems, "plan");
  EXPECT_TRUE(widened && bench.PublishDefinition(generator, *widened).ok);
  bench.Sync(root, Games(generator, root), 2);
  const std::shared_ptr<const CharacterCatalog2D> second = bench.Catalog().catalog;
  EXPECT_TRUE(second && second->Identity() == "fixture-a@1.1.0");
  if (!second) {
    return TestSupport::Result();
  }
  // Con 1.1.0, la obrera lleva linen02 gastada.
  std::optional<AppearanceDraft> worker = AppearanceDraft::Start(second, "settler", problems);
  EXPECT_TRUE(worker.has_value());
  if (!worker) {
    return TestSupport::Result();
  }
  worker->SetPart("torso", "linen02");
  worker->SetVariant("torso", "worn");
  EXPECT_TRUE(worker->Apply(problems) && bench.SaveAppearance("obrera", worker->Applied(), false).empty());
  Print(problems, "obrera");
  const fs::path v110 = content / "Characters" / "FixtureA" / "1.1.0";
  const fs::path v120 = content / "Characters" / "FixtureA" / "1.2.0";
  fs::copy(v110, v120, fs::copy_options::recursive);
  fs::copy(content / "Textures" / "FixtureA" / "1.1.0", content / "Textures" / "FixtureA" / "1.2.0", fs::copy_options::recursive);
  OrderedJson next = OrderedJson::parse(RootFixture::Read(v120 / "catalog.json"));
  next["catalogVersion"] = "1.2.0";
  for (OrderedJson &page : next["pages"]) {
    std::string texture = page["texture"].get<std::string>();
    page["texture"] = texture.replace(texture.find("1.1.0"), 5, "1.2.0");
  }
  for (OrderedJson &part : next["parts"]) {
    if (part == "parts/linen02.json") {
      part = "parts/linen03.json";
    }
  }
  next["migrations"] = OrderedJson::array({"migrations/1.1.0-1.2.0.json"});
  RootFixture::Write(v120 / "catalog.json", next.dump(2) + "\n");
  fs::remove(v120 / "migrations" / "1.0.0-1.1.0.json");
  OrderedJson renamed = OrderedJson::parse(RootFixture::Read(v120 / "parts" / "linen02.json"));
  renamed["partId"] = "linen03";
  RootFixture::Write(v120 / "parts" / "linen03.json", renamed.dump(2) + "\n");
  fs::remove(v120 / "parts" / "linen02.json");
  OrderedJson settler = OrderedJson::parse(RootFixture::Read(v120 / "definitions" / "settler.json"));
  settler["slots"][0]["accepts"] = OrderedJson::array({"linen01", "linen03"});
  RootFixture::Write(v120 / "definitions" / "settler.json", settler.dump(2) + "\n");
  RootFixture::Write(v120 / "migrations" / "1.1.0-1.2.0.json", R"({"schemaVersion": 1, "catalogId": "fixture-a", "from": "1.1.0", "to": "1.2.0",
  "parts": {"linen02": "linen03"}, "reasons": {"linen02": "renamed for the test"}}
)");
  RootFixture::Write(descriptor, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(descriptor),
                                                                             AeProject::CharacterCatalogRef{"fixture-a", "1.2.0", "Characters/FixtureA/1.2.0/catalog.json"}));
  bench.Sync(root, Games(generator, root), 3);
  const std::shared_ptr<const CharacterCatalog2D> third = bench.Catalog().catalog;
  Print(bench.Catalog().problems, "1.2.0");
  EXPECT_TRUE(third && third->Identity() == "fixture-a@1.2.0");
  if (!third) {
    return TestSupport::Result();
  }
  // Los pasos salen de cada versión: 1.1.0 publica 1.0.0->1.1.0 y 1.2.0 publica 1.1.0->1.2.0.
  const std::vector<CharacterMigrationStep> steps = CatalogMigrations(content, *third, problems);
  const auto has = [&](const std::string &from, const std::string &to) {
    return std::ranges::any_of(steps, [&](const CharacterMigrationStep &step) { return step.from == from && step.to == to; });
  };
  EXPECT_TRUE(has("1.0.0", "1.0.1") && has("1.0.0", "1.1.0") && has("1.1.0", "1.2.0") && problems.empty());

  // 6. La heroína de 1.0.0 migra por dos pasos sobre una copia: los IDs no cambian, solo la versión; nada se escribe hasta aceptar.
  const SavedAppearance opened = bench.OpenAppearance("heroe");
  EXPECT_TRUE(opened.appearance && opened.appearance->catalogVersion == "1.0.0");
  if (!opened.appearance) {
    return TestSupport::Result();
  }
  std::optional<MigrationProposal> proposal = bench.ProposeMigration(*opened.appearance, problems);
  Print(problems, "migrar heroe");
  EXPECT_TRUE(proposal.has_value());
  if (!proposal) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(proposal->report.steps == (std::vector<std::string>{"1.0.0->1.1.0", "1.1.0->1.2.0"}) && proposal->before == heroe);
  EXPECT_TRUE(proposal->after.catalogVersion == "1.2.0" && proposal->after.slots == heroe.slots);
  EXPECT_TRUE(std::ranges::all_of(proposal->report.changes, [](const CharacterMigrationChange &change) { return change.kind == "version"; }));
  EXPECT_TRUE(RootFixture::Read(heroeFile) == heroeBytes); // proponer no escribe
  EXPECT_TRUE(bench.AcceptMigration(opened, proposal->after).empty());
  const fs::path originals = AppearanceOriginals(root, "Feria");
  EXPECT_TRUE(RootFixture::Read(originals / "heroe@1.0.0.json") == heroeBytes); // el original, tal cual, fuera de Content/
  const SavedAppearance migrated = bench.OpenAppearance("heroe");
  EXPECT_TRUE(migrated.appearance && *migrated.appearance == proposal->after && migrated.appearance->catalogVersion == "1.2.0");
  // Reabrir la copia migrada no repite el paso: ya es de la versión actual.
  if (migrated.appearance) {
    const std::optional<MigrationProposal> again = bench.ProposeMigration(*migrated.appearance, problems);
    EXPECT_TRUE(again && again->report.steps.empty() && again->after == *migrated.appearance);
  }

  // 7. La obrera de 1.1.0 migra por un paso que renombra su torso: el valor de antes, el propuesto y el motivo.
  const SavedAppearance obrera = bench.OpenAppearance("obrera");
  std::optional<MigrationProposal> rename = obrera.appearance ? bench.ProposeMigration(*obrera.appearance, problems) : std::nullopt;
  Print(problems, "migrar obrera");
  EXPECT_TRUE(rename && rename->report.steps == (std::vector<std::string>{"1.1.0->1.2.0"}));
  if (rename) {
    const auto torso = std::ranges::find_if(rename->report.changes, [](const CharacterMigrationChange &change) { return change.kind == "part"; });
    EXPECT_TRUE(torso != rename->report.changes.end() && torso->slot == "torso" && torso->before == "linen02" && torso->after == "linen03" &&
                torso->reason == "renamed for the test");
    EXPECT_TRUE(rename->after.slots.at("torso").part == "linen03" && rename->after.slots.at("torso").variant == "worn");
    // Si otro escritor cambió el slot desde que se abrió, no se acepta: ni el original ni la copia se escriben.
    nlohmann::json touched = nlohmann::json::parse(RootFixture::Read(content / "Slots" / "character-feria-obrera.json"));
    touched["data"]["slots"]["torso"]["variantId"] = "standard";
    RootFixture::Write(content / "Slots" / "character-feria-obrera.json", touched.dump(4));
    const std::string changedBytes = RootFixture::Read(content / "Slots" / "character-feria-obrera.json");
    EXPECT_TRUE(Contains(bench.AcceptMigration(obrera, rename->after), "changed since it was opened"));
    EXPECT_TRUE(RootFixture::Read(content / "Slots" / "character-feria-obrera.json") == changedBytes && !fs::exists(originals / "obrera@1.1.0.json"));
  }

  // 8. Sin una ruta de pasos, la migración falla y todo se queda como estaba.
  nlohmann::json orphan = heroe.ToJson();
  orphan["catalogVersion"] = "0.9.0";
  WriteSlot(root, "character-feria-huerfana", orphan);
  const std::string orphanBytes = RootFixture::Read(content / "Slots" / "character-feria-huerfana.json");
  const SavedAppearance huerfana = bench.OpenAppearance("huerfana");
  EXPECT_TRUE(huerfana.appearance && !bench.ProposeMigration(*huerfana.appearance, problems) && AnyCode(problems, "no-migration-path"));
  problems.clear();
  EXPECT_TRUE(RootFixture::Read(content / "Slots" / "character-feria-huerfana.json") == orphanBytes);

  // 9. Un original con otros bytes y el mismo nombre y versión no se pisa: la segunda copia lleva -2.
  for (int round = 0; round < 2; ++round) {
    nlohmann::json twice = heroe.ToJson();
    if (round == 1) {
      twice["slots"].erase("face");
    }
    WriteSlot(root, "character-feria-doble", twice);
    const SavedAppearance doble = bench.OpenAppearance("doble");
    const std::optional<MigrationProposal> moved = doble.appearance ? bench.ProposeMigration(*doble.appearance, problems) : std::nullopt;
    EXPECT_TRUE(moved && bench.AcceptMigration(doble, moved->after).empty());
    EXPECT_TRUE(RootFixture::Read(originals / (round == 0 ? "doble@1.0.0.json" : "doble@1.0.0-2.json")) == doble.bytes);
  }
  EXPECT_TRUE(Contains(RootFixture::Read(originals / "doble@1.0.0.json"), "face01") && !Contains(RootFixture::Read(originals / "doble@1.0.0-2.json"), "face01"));
  return TestSupport::Result();
}
