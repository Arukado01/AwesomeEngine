// Plantillas de rig y biblioteca de esqueletos (5D.4, 04 §12.2 y §12.3, FAB-06 y FAB-08): un rig humano pequeño hecho con las operaciones del
// panel se publica como plantilla y se aplica a dos definiciones; cada una resuelve su cobertura con su rig derivado, y editarlo no toca la plantilla.
#include "CharacterLab/Publish.h"
#include "CharacterLab/RigDocument.h"
#include "CharacterLab/RigFile.h"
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
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using Catalog = std::shared_ptr<const CharacterCatalog2D>;

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B, Common y Halves, cada uno con la forma de Content/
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

  // Dónde está un socket en un cuadro de un rig publicado.
  CharacterPoint At(const CharacterRig2D *rig, const char *action, CharacterView view, std::size_t frame, const char *socket) {
    const CharacterPoseFrames2D *frames = rig != nullptr ? rig->Pose(action, view) : nullptr;
    const std::optional<std::size_t> index = rig != nullptr ? rig->SocketIndex(socket) : std::nullopt;
    return frames != nullptr && index && frame < frames->size() ? (*frames)[frame][*index] : CharacterPoint{-9999, -9999};
  }

  // Un rig humano pequeño hecho con las operaciones del panel (04 §12.3): el cuerpo sobre los pies, la cabeza y las dos manos; las capas
  // de las piezas del settler; reposo, andar, atacar y morir de frente, de lado y de espaldas, y W por espejo de E.
  void BuildHuman(RigDocument &document, const CharacterCatalog2D &catalog) {
    std::string problem;
    EXPECT_TRUE(document.AddSocket("body", "root", problem) && document.AddSocket("head", "body", problem) && document.AddSocket("hand.right", "body", problem) &&
                document.AddSocket("hand.left", "body", problem));
    for (const char *layer : {"torso", "face", "hair", "head.top", "tool.right"}) {
      EXPECT_TRUE(document.AddLayer(layer, problem));
    }
    bool posed = false;
    for (const char *action : {"idle", "walk", "attack", "death"}) {
      const CharacterClip2D *clip = catalog.FindClip(action);
      EXPECT_TRUE(clip != nullptr && document.AddAction(action, action, problem));
      if (clip == nullptr) {
        continue;
      }
      for (const CharacterView view : {CharacterView::S, CharacterView::E, CharacterView::N}) {
        EXPECT_TRUE(document.AuthorView(action, view, clip->frames, std::nullopt, problem));
        if (!posed) {
          // La primera pose se coloca a mano y las demás nacen de ella: el cuerpo a la altura del cinturón, la cabeza encima y una mano a cada lado.
          for (std::size_t frame = 0; frame < static_cast<std::size_t>(clip->frames); ++frame) {
            EXPECT_TRUE(document.MoveSocket(action, view, frame, "body", CharacterPoint{24, 40}, false));
            EXPECT_TRUE(document.MoveSocket(action, view, frame, "head", CharacterPoint{24, 22}, false));
            EXPECT_TRUE(document.MoveSocket(action, view, frame, "hand.right", CharacterPoint{17, 40}, false));
            EXPECT_TRUE(document.MoveSocket(action, view, frame, "hand.left", CharacterPoint{31, 40}, false));
          }
          posed = true;
        }
      }
    }
    EXPECT_TRUE(document.SetFallback(CharacterView::W, CharacterView::E, true, problem));
    // De espaldas la cara no se dibuja y lo que lleva en la mano queda detrás del cuerpo: las piezas no necesitan esa cara.
    EXPECT_TRUE(document.SetOrder(CharacterView::N, std::vector<std::string>{"tool.right", "torso", "hair", "head.top"}, problem));
    if (!problem.empty()) {
      std::fprintf(stderr, "BuildHuman: %s\n", problem.c_str());
    }
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_rigtemplates");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Feria", "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  for (const char *part : {"A", "Common"}) {
    fs::copy(FIXTURES / part, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  const fs::path feria = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Feria"));
  RootFixture::Write(feria, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(feria), FIXTURE_A));

  Workbench bench;
  int revision = 1;
  bench.Sync(root, Games(generator, root), revision);
  EXPECT_TRUE(bench.Select("Feria") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.0");
  Catalog catalog = bench.Catalog().catalog;
  if (!catalog) {
    return TestSupport::Result();
  }
  const auto reopen = [&](const char *version) {
    bench.Sync(root, Games(generator, root), ++revision);
    catalog = bench.Catalog().catalog;
    const bool same = catalog && catalog->Identity() == std::string("fixture-a@") + version;
    EXPECT_TRUE(same);
    if (!same) {
      std::fprintf(stderr, "expected fixture-a@%s and the catalog is %s\n", version, catalog ? catalog->Identity().c_str() : "missing");
    }
    return same;
  };
  std::string problem;
  std::vector<std::string> problems;

  // 1. El rig, desde cero, con las operaciones del panel. Una plantilla se escribe como el rig, con templateId, y se lee igual; con sus
  // archivos de origen, también (R37).
  EXPECT_TRUE(bench.CreateRig("human.v1", {48, 64}, {24, 58}, 4, "topdown", problem) && bench.Rig() != nullptr);
  if (bench.Rig() == nullptr) {
    return TestSupport::Result();
  }
  BuildHuman(*bench.Rig(), *catalog);
  const RigDraft human = bench.Rig()->Rig();
  EXPECT_TRUE(human.sockets.size() == 5 && human.poses.size() == 4 && human.Pose("death", CharacterView::N) != nullptr && human.Pose("death", CharacterView::N)->size() == 3);
  {
    const nlohmann::ordered_json written = TemplateJson(human, "human.small");
    EXPECT_TRUE(written.begin().key() == "templateId" && written["templateId"] == "human.small" && !written.contains("rigId") && !written.contains("sources"));
    std::optional<RigDraft> read = ReadTemplate(written, problem);
    EXPECT_TRUE(read && read->id == "human.small" && read->templateId.empty());
    if (read) {
      read->id = human.id;
      EXPECT_TRUE(*read == human);
    }
    CharacterSource2D source;
    source.path = "Docs/Resources/pack/Idle.png";
    source.sha256 = std::string(64, 'a');
    const nlohmann::ordered_json sourced = TemplateJson(human, "human.small", {source});
    EXPECT_TRUE(sourced["sources"].size() == 1 && sourced["sources"][0]["path"] == "Docs/Resources/pack/Idle.png" && ReadTemplate(sourced, problem).has_value());
    nlohmann::ordered_json wrong = written;
    wrong["rigId"] = "human.v1";
    EXPECT_FALSE(ReadTemplate(wrong, problem).has_value() || !Contains(problem, "not a rigId"));
  }

  // 2. Guardarlo como plantilla es una MINOR que la cita en rigTemplates, detrás de rigs2d; el rig no se publica con ella.
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplatePublish("Human", problems).has_value());
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplatePublish("con.small", problems).has_value() || !AnyContains(problems, "reserved by Windows"));
  problems.clear();
  std::optional<PublishPlan> plan = bench.PlanTemplatePublish("human.small", problems);
  Print(problems, "plantilla");
  EXPECT_TRUE(plan && plan->rigTemplate == "human.small" && !plan->patch && plan->to.catalogVersion == "1.1.0" && plan->templateFile == "templates/human.small.json" &&
              plan->rig.empty() && plan->definition.empty());
  EXPECT_TRUE(plan && std::ranges::find(plan->created, std::string("Characters/FixtureA/1.1.0/templates/human.small.json")) != plan->created.end());
  EXPECT_TRUE(plan && bench.PublishTemplate(generator, *plan).ok);
  if (!reopen("1.1.0")) {
    return TestSupport::Result();
  }
  const std::string templateBytes = RootFixture::Read(content / "Characters/FixtureA/1.1.0/templates/human.small.json");
  EXPECT_TRUE(templateBytes == TemplateBytes(human, "human.small") && catalog->FindRigTemplate("human.small") != nullptr && catalog->FindRig("human.v1") == nullptr &&
              catalog->RigTemplates().size() == 1 && catalog->FindRigTemplate("human.small")->rig.sockets.size() == 5);
  {
    const nlohmann::ordered_json manifest = nlohmann::ordered_json::parse(RootFixture::Read(content / "Characters/FixtureA/1.1.0/catalog.json"));
    std::vector<std::string> keys;
    for (const auto &item : manifest.items()) {
      keys.push_back(item.key());
    }
    const auto rigs = std::ranges::find(keys, std::string("rigs2d"));
    EXPECT_TRUE(manifest["rigTemplates"] == nlohmann::ordered_json::array({"templates/human.small.json"}) && rigs != keys.end() && rigs + 1 != keys.end() &&
                *(rigs + 1) == "rigTemplates");
  }
  // Una plantilla publicada no cambia: otra con su ID no se publica.
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplatePublish("human.small", problems).has_value() || !AnyContains(problems, "already publishes the rig template 'human.small'"));

  // 3. Aplicarla a dos definiciones compatibles (04 §12.3): cada una pasa a un rig derivado que nace con todo lo de la plantilla, y el
  // Character System valida su cobertura. El settler usaba small.v1, y el scout, small8.v1, de ocho direcciones: misma revisión y escala.
  problems.clear();
  plan = bench.PlanTemplateApply("human.small", "settler", "settler.human", problems);
  Print(problems, "settler");
  EXPECT_TRUE(plan && plan->appliedTemplate == "human.small" && plan->appliedRig == "settler.human" && plan->rig == "settler.human" && plan->definition == "settler" &&
              !plan->patch && plan->to.catalogVersion == "1.2.0" && plan->rigFile == "rigs/settler.human.json");
  EXPECT_TRUE(plan && bench.PublishTemplate(generator, *plan).ok);
  if (!reopen("1.2.0")) {
    return TestSupport::Result();
  }
  problems.clear();
  plan = bench.PlanTemplateApply("human.small", "scout", "scout.human", problems);
  Print(problems, "scout");
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.3.0" && bench.PublishTemplate(generator, *plan).ok);
  if (!reopen("1.3.0")) {
    return TestSupport::Result();
  }
  for (const char *definition : {"settler", "scout"}) {
    const CharacterRig2D *rig = catalog->RigOf(definition);
    CharacterProblems coverage;
    EXPECT_TRUE(rig != nullptr && rig->id == std::string(definition) + ".human" && rig->templateId == "human.small" && rig->sockets.size() == 5 &&
                At(rig, "idle", CharacterView::S, 0, "head") == (CharacterPoint{24, 22}) && catalog->Model().Covers(definition, "2d", coverage) && coverage.empty());
  }
  // Lo que no se aplica: una plantilla o una definición que no existen, el rig que ya usa, y un rig del catálogo que no deriva de ella.
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplateApply("nobody", "settler", "settler.x", problems).has_value() || !AnyContains(problems, "publishes no rig template 'nobody'"));
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplateApply("human.small", "nobody", "nobody.human", problems).has_value() || !AnyContains(problems, "has no definition 'nobody'"));
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplateApply("human.small", "settler", "settler.human", problems).has_value() || !AnyContains(problems, "already uses the rig 'settler.human'"));
  problems.clear();
  EXPECT_FALSE(bench.PlanTemplateApply("human.small", "scout", "small.v1", problems).has_value() || !AnyContains(problems, "does not derive from the template 'human.small'"));
  // Un rig que ya deriva de ella sirve a otra definición sin escribir otro.
  problems.clear();
  plan = bench.PlanTemplateApply("human.small", "scout", "settler.human", problems);
  Print(problems, "compartido");
  EXPECT_TRUE(plan && plan->rig.empty() && plan->appliedRig == "settler.human" && plan->definition == "scout" &&
              std::ranges::none_of(plan->created, [](const std::string &file) { return Contains(file, "/rigs/"); }));

  // 4. Editar un rig derivado no toca la plantilla ni al otro derivado: es un rig como los demás, salvo su árbol de sockets.
  EXPECT_TRUE(bench.EditRig("settler.human", problem) && bench.Rig() != nullptr && bench.Rig()->Rig().templateId == "human.small");
  if (bench.Rig() == nullptr) {
    return TestSupport::Result();
  }
  problem.clear();
  EXPECT_FALSE(bench.Rig()->AddSocket("tail", "body", problem) || !Contains(problem, "derives from the template 'human.small' and keeps its socket tree"));
  EXPECT_FALSE(bench.Rig()->RenameSocket("head", "skull", problem) || bench.Rig()->SetParent("head", "root", problem) || bench.Rig()->RemoveSocket("head", problem));
  EXPECT_TRUE(bench.Rig()->MoveSocket("idle", CharacterView::S, 0, "head", CharacterPoint{24, 20}, false) && bench.CheckRig());
  problems.clear();
  plan = bench.PlanRigPublish(problems);
  Print(problems, "derivado");
  EXPECT_TRUE(plan && plan->rigEdit && plan->patch && plan->to.catalogVersion == "1.3.1" && plan->users == (std::vector<std::string>{"settler"}));
  EXPECT_TRUE(plan && bench.PublishRig(generator, *plan).ok);
  if (!reopen("1.3.1")) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(RootFixture::Read(content / "Characters/FixtureA/1.3.1/templates/human.small.json") == templateBytes);
  EXPECT_TRUE(At(catalog->FindRig("settler.human"), "idle", CharacterView::S, 0, "head") == (CharacterPoint{24, 20}) &&
              At(catalog->FindRig("scout.human"), "idle", CharacterView::S, 0, "head") == (CharacterPoint{24, 22}) &&
              At(&catalog->FindRigTemplate("human.small")->rig, "idle", CharacterView::S, 0, "head") == (CharacterPoint{24, 22}));
  // Un derivado con otro árbol no pasa del Character System, aunque llegue sin el panel.
  {
    RigDraft broken = bench.Rig()->Rig();
    broken.sockets.push_back(RigSocket{"tail", "body"});
    for (auto &[action, views] : broken.poses) {
      for (RigFrames &frames : views) {
        for (std::vector<CharacterPoint> &frame : frames) {
          frame.push_back(CharacterPoint{24, 48});
        }
      }
    }
    problems.clear();
    EXPECT_FALSE(PlanRigPublish(root, "Feria", bench.Selected()->catalog, broken, problems).has_value());
    EXPECT_TRUE(AnyContains(problems, "incompatible-template") || AnyContains(problems, "MAJOR"));
  }

  // 5. Otra revisión no es compatible (04 §12.2): una plantilla de revisión 2 no se aplica a una definición cuyo rig es de revisión 1.
  {
    RigDraft second = human;
    second.revision = 2;
    problems.clear();
    plan = PlanTemplatePublish(root, "Feria", bench.Selected()->catalog, second, "human.r2", problems);
    Print(problems, "revisión 2");
    EXPECT_TRUE(plan && plan->to.catalogVersion == "1.4.0" && Publish(root, generator, *plan).ok);
    if (!reopen("1.4.0")) {
      return TestSupport::Result();
    }
    problems.clear();
    EXPECT_FALSE(bench.PlanTemplateApply("human.r2", "scout", "scout.r2", problems).has_value());
    EXPECT_TRUE(AnyContains(problems, "a template applies to definitions with the same rig revision and scale") && AnyContains(problems, "has revision 2, scale 1"));
  }

  // 6. La biblioteca: de una plantilla nace un borrador que la cita, con todo lo suyo, y se publica como un rig nuevo.
  problem.clear();
  EXPECT_FALSE(bench.DeriveRig("human.small", "small.v1", problem) || !Contains(problem, "already has a rig 'small.v1'"));
  EXPECT_FALSE(bench.DeriveRig("nobody", "walker.v1", problem) || !Contains(problem, "does not publish the rig template 'nobody'"));
  EXPECT_TRUE(bench.DeriveRig("human.small", "walker.v1", problem) && bench.Rig() != nullptr && bench.Rig()->Rig().id == "walker.v1" &&
              bench.Rig()->Rig().templateId == "human.small" && bench.Rig()->Rig().poses == human.poses && fs::exists(RigsFolder(root, "Feria") / "walker.v1.json"));
  EXPECT_TRUE(bench.CheckRig());
  problems.clear();
  plan = bench.PlanRigPublish(problems);
  Print(problems, "walker");
  EXPECT_TRUE(plan && !plan->rigEdit && !plan->patch && plan->to.catalogVersion == "1.5.0" && bench.PublishRig(generator, *plan).ok);
  if (reopen("1.5.0")) {
    EXPECT_TRUE(catalog->FindRig("walker.v1") != nullptr && catalog->FindRig("walker.v1")->templateId == "human.small" && catalog->RigTemplates().size() == 2);
  }
  return TestSupport::Result();
}
