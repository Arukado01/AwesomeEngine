// Los once pasos de CharacterLab.
#include "CharacterLab/Appearance.h"
#include "CharacterLab/Publish.h"
#include "CharacterLab/SavedAppearance.h"
#include "CharacterLab/Workbench.h"
#include "Characters/JourneyPose.h"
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

#include <SFML/Graphics/Image.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <regex>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using Row = std::array<std::string, 3>; // catálogo, versión y manifiesto, como los compila el registro

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // fixtures A, B y Common con forma de Content/
  const fs::path CONSUMER = AE_TEST_JOURNEY_CONSUMER; // la escena del juego, que solo enlaza el motor

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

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

  // Filas de catálogo por proyecto.
  std::map<std::string, Row> RegistryRows(const fs::path &out) {
    std::map<std::string, Row> rows;
    for (const fs::path &file : {out / "Generated" / "ProjectRegistry.cpp", out / "ProjectRegistry.cpp"}) {
      if (!fs::exists(file)) {
        continue;
      }
      const std::string text = RootFixture::Read(file);
      const std::regex row(R"re(\{"([^"]+)", "([^"]+)", "([^"]+)", "(Characters/[^"]+/catalog\.json)"\})re");
      for (auto match = std::sregex_iterator(text.begin(), text.end(), row); match != std::sregex_iterator(); ++match) {
        rows[(*match)[1]] = Row{(*match)[2], (*match)[3], (*match)[4]};
      }
    }
    return rows;
  }

  // Lo que se juega en la escena.
  struct Played {
    std::string definition;
    std::string action;
    std::string mark;
  };

  // Lanza la escena del juego y devuelve su informe.
  nlohmann::json Play(const fs::path &root, const std::string &project, const Row &row, const std::string &slot, const std::string &save, const Played &scene,
                      const fs::path &picture = {}) {
    std::string command = "\"" + CONSUMER.string() + "\" --project " + project + " --catalog " + row[0] + " --version " + row[1] + " --manifest " + row[2] +
                          " --slot " + slot + " --save " + save + " --definition " + scene.definition + " --action " + scene.action + " --mark " + scene.mark;
    if (!picture.empty()) {
      command += " --png \"" + picture.string() + "\"";
    }
    const fs::path previous = fs::current_path();
    fs::current_path(root);
    std::string output;
    if (FILE *pipe = _popen(("\"" + command + "\"").c_str(), "r")) { // cmd /c quita las comillas de fuera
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
      std::fprintf(stderr, "consumidor %s: %s\n", project.c_str(), output.c_str());
    }
    return report;
  }

  // El informe llegó y la escena no tuvo problemas.
  bool Clean(const nlohmann::json &report) { return report.is_object() && report.value("problems", nlohmann::json::array()).empty(); }

  // El juego solo carga páginas de su catálogo.
  bool OnlyFrom(const nlohmann::json &textures, const std::vector<std::string> &prefixes) {
    return textures.is_array() && !textures.empty() && std::ranges::all_of(textures, [&](const nlohmann::json &texture) {
             return std::ranges::any_of(prefixes, [&](const std::string &prefix) { return texture.get<std::string>().starts_with(prefix); });
           });
  }

  // Vista dentro del informe, sin copias.
  const nlohmann::json *ViewOf(const nlohmann::json &report, const std::string &view) {
    const auto views = report.find("views");
    if (views == report.end() || !views->is_array()) {
      return nullptr;
    }
    for (const nlohmann::json &entry : *views) {
      if (entry.is_object() && entry.value("view", "") == view) {
        return &entry;
      }
    }
    return nullptr;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  // Una raíz con dos juegos.
  const TestSupport::TempWorkspace workspace("ae_characterlab_journey");
  const fs::path root = workspace.Root() / "Taller";
  const fs::path content = root / "Content";
  const AeProject::Catalog generator = AeProject::LoadCatalog(RootFixture::CATALOG);
  for (const char *game : {"Alba", "Bruma"}) {
    EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", game, "--profile", "minimal@1", "--enable", "character-2d"}) == 0);
  }
  for (const char *part : {"A", "B", "Common"}) {
    fs::copy(FIXTURES / part, content, fs::copy_options::recursive | fs::copy_options::overwrite_existing);
  }
  const fs::path alba = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Alba"));
  const fs::path bruma = root / AeProject::Text::PathFromUtf8(AeProject::DescriptorPath("Bruma"));
  RootFixture::Write(alba, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(alba), {"fixture-a", "1.0.0", "Characters/FixtureA/1.0.0/catalog.json"}));
  RootFixture::Write(bruma, AeProject::SetCharacterCatalogInDescriptor(RootFixture::Read(bruma), {"fixture-b", "1.0.0", "Characters/FixtureB/1.0.0/catalog.json"}));

  // Proyectos con catálogo.
  Workbench bench;
  int revision = 1;
  bench.Sync(root, Games(generator, root), revision);
  EXPECT_TRUE(bench.Projects().size() == 2 && bench.Projects()[0].id == "Alba" && bench.Projects()[1].id == "Bruma");
  // Elegir proyecto valida su catálogo.
  EXPECT_TRUE(bench.Select("Alba") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.0");
  const std::shared_ptr<const CharacterCatalog2D> albaCatalog = bench.Catalog().catalog;
  if (!albaCatalog) {
    return TestSupport::Result();
  }

  // La unidad settler parte de su reserva.
  CharacterProblems problems;
  std::optional<AppearanceDraft> hero = AppearanceDraft::Start(albaCatalog, "settler", problems);
  EXPECT_TRUE(hero && hero->Applied().slots.size() == 1 && hero->Applied().slots.at("torso").part == "linen01");
  if (!hero) {
    return TestSupport::Result();
  }
  // Torso, cara, pelo y sombrero.
  hero->SetPart("face", "face01");
  hero->SetPart("hair", "short02");
  hero->SetPart("head", "common:hat01");
  EXPECT_TRUE(hero->Apply(problems));
  // Equipo, colores y una ocultación rechazada.
  hero->SetPart("tool.right", "lantern01");
  hero->SetColor("torso", "cloth", CharacterColor{40, 70, 200, 255});
  hero->SetColor("hair", "hair", CharacterColor{110, 70, 40, 255});
  hero->SetVisible("head", false);
  EXPECT_TRUE(hero->Apply(problems) && !hero->Applied().slots.at("head").visible);
  hero->SetVisible("face", false);
  EXPECT_FALSE(hero->Apply(problems));
  EXPECT_TRUE(!problems.empty() && problems.back().code == "visibility-locked" && SlotOf(*albaCatalog->Model().FindDefinition("settler"), problems.back()) == "face");
  problems.clear();
  hero->Cancel();
  // Vistas de 4 y 8 direcciones.
  std::vector<std::string> coverageProblems;
  const std::vector<CoverageRow> fourWays = Coverage(*albaCatalog, hero->Applied(), coverageProblems);
  std::optional<AppearanceDraft> scout = AppearanceDraft::Start(albaCatalog, "scout", problems);
  EXPECT_TRUE(scout.has_value());
  if (!scout) {
    return TestSupport::Result();
  }
  scout->SetPart("hair", "short02");
  scout->SetColor("hair", "hair", CharacterColor{230, 200, 60, 255});
  EXPECT_TRUE(scout->Apply(problems));
  const std::vector<CoverageRow> eightWays = Coverage(*albaCatalog, scout->Applied(), coverageProblems);
  EXPECT_TRUE(!fourWays.empty() && fourWays.front().cells.size() == 4 && !eightWays.empty() && eightWays.front().cells.size() == 8);
  // Todo queda cubierto.
  EXPECT_TRUE(coverageProblems.empty() && albaCatalog->Model().Covers("settler", "2d", problems) && albaCatalog->Model().Covers("scout", "2d", problems));
  Print(coverageProblems, "cobertura");
  // Cambiar el equipo conserva el cuadro.
  AnimationManager animations;
  CharacterSprite2D actor(albaCatalog, "settler", animations, 1);
  EXPECT_TRUE(actor.ApplyAppearance(hero->Applied(), problems) && actor.SetAction("walk"));
  animations.AdvanceGroup(1, 3.5f / 8.f);
  hero->SetPart("tool.right", "");
  EXPECT_TRUE(hero->Apply(problems) && actor.ApplyAppearance(hero->Applied(), problems) && actor.Frame() == 3);
  hero->SetPart("tool.right", "lantern01");
  EXPECT_TRUE(hero->Apply(problems) && actor.ApplyAppearance(hero->Applied(), problems) && actor.Frame() == 3);
  // Guarda las apariencias por proyecto.
  EXPECT_TRUE(bench.SaveAppearance("heroe", hero->Applied(), false).empty() && bench.SaveAppearance("explorador", scout->Applied(), false).empty());
  EXPECT_TRUE(fs::exists(content / "Slots" / "character-alba-heroe.json") && fs::exists(content / "Slots" / "character-alba-explorador.json"));

  // CharacterLab y add-part no se pisan.
  PartChange worn;
  worn.variants = {"worn"};
  std::vector<std::string> planProblems;
  std::optional<PublishPlan> plan = bench.PlanPartEdit("linen01", worn, planProblems);
  Print(planProblems, "plan");
  EXPECT_TRUE(plan && plan->to.catalogVersion == "1.1.0");
  EXPECT_TRUE(RootFixture::Cli({"add-part", "--root", AeProject::Text::PathToUtf8(root), "--id", "Alba", "--part", "Ruta"}) == 0);
  const std::string withPart = RootFixture::Read(alba);
  EXPECT_TRUE(Contains(withPart, "Ruta"));
  if (plan) {
    const PublishResult stale = bench.PublishPartEdit(generator, *plan);
    EXPECT_TRUE(!stale.ok && stale.retry && RootFixture::Read(alba) == withPart);
  }
  bench.Sync(root, Games(generator, root), ++revision);
  planProblems.clear();
  plan = bench.PlanPartEdit("linen01", worn, planProblems);
  Print(planProblems, "plan otra vez");
  const PublishResult again = plan ? bench.PublishPartEdit(generator, *plan) : PublishResult{};
  EXPECT_TRUE(plan && again.ok);
  if (plan && !again.ok) {
    std::fprintf(stderr, "publicar otra vez: %s\n", again.message.c_str()); // el motivo, si vuelve a fallar
  }
  const std::string published = RootFixture::Read(alba);
  EXPECT_TRUE(Contains(published, "Ruta") && Contains(published, "Characters/FixtureA/1.1.0/catalog.json"));
  // Cancelar no cambia nada.
  bench.Sync(root, Games(generator, root), ++revision);
  PartChange cancelled;
  cancelled.channels = {"trim"};
  planProblems.clear();
  EXPECT_TRUE(bench.PlanPartEdit("linen01", cancelled, planProblems).has_value() && RootFixture::Read(alba) == published);
  EXPECT_TRUE(bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.1.0");
  // Migra las guardadas a 1.1.0.
  for (const char *name : {"heroe", "explorador"}) {
    const SavedAppearance saved = bench.OpenAppearance(name);
    const std::optional<MigrationProposal> proposal = saved.appearance ? bench.ProposeMigration(*saved.appearance, problems) : std::nullopt;
    EXPECT_TRUE(proposal && bench.AcceptMigration(saved, proposal->after).empty());
    Print(problems, name);
  }

  // Cada proyecto abre su catálogo y su slot.
  EXPECT_TRUE(bench.Select("Bruma") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-b@1.0.0");
  const std::shared_ptr<const CharacterCatalog2D> brumaCatalog = bench.Catalog().catalog;
  if (!brumaCatalog) {
    return TestSupport::Result();
  }
  EXPECT_TRUE(std::ranges::all_of(brumaCatalog->Pages(), [](const CharacterPage2D &page) {
    return page.texture.starts_with("FixtureB/1.0.0/") || page.texture.starts_with("Common/1.0.0/");
  }));
  std::optional<AppearanceDraft> brumaHero = AppearanceDraft::Start(brumaCatalog, "settler", problems);
  EXPECT_TRUE(brumaHero.has_value());
  if (brumaHero) {
    brumaHero->SetPart("hair", "short02");
    brumaHero->SetPart("tool.right", "lantern01");
    brumaHero->SetColor("torso", "cloth", CharacterColor{200, 160, 40, 255});
    EXPECT_TRUE(brumaHero->Apply(problems) && bench.SaveAppearance("heroe", brumaHero->Applied(), false).empty());
  }

  // Registro con la versión nueva de Alba.
  const fs::path out = root / "Build" / "registro";
  EXPECT_TRUE(RootFixture::Cli({"registry", "--root", AeProject::Text::PathToUtf8(root), "--out", AeProject::Text::PathToUtf8(out)}) == 0);
  std::map<std::string, Row> rows = RegistryRows(out);
  EXPECT_TRUE(rows.size() == 2 && rows["Alba"] == (Row{"fixture-a", "1.1.0", "Characters/FixtureA/1.1.0/catalog.json"}) &&
              rows["Bruma"] == (Row{"fixture-b", "1.0.0", "Characters/FixtureB/1.0.0/catalog.json"}));
  if (rows.size() != 2) {
    return TestSupport::Result();
  }

  // Cada juego carga su apariencia sin CharacterLab.
  const Played attack{"settler", "attack", "hit"};
  const fs::path picture = workspace.Root() / "alba-heroe.png";
  const nlohmann::json albaReport = Play(root, "Alba", rows["Alba"], "character-alba-heroe", "alba-progreso", attack, picture);
  EXPECT_TRUE(Clean(albaReport) && albaReport.value("source", "") == "characterlab");
  // Imagen de lo que dibuja el juego.
  sf::Image image;
  const bool drawn = albaReport.value("picture", false) && image.loadFromFile(picture) && image.getSize() == sf::Vector2u(4 * 48 * 4, 2 * 64 * 4);
  int painted = 0; // píxeles pintados del primer actor
  for (unsigned y = 0; drawn && y < 64 * 4; ++y) {
    for (unsigned x = 48 * 4; x < 2 * 48 * 4; ++x) {
      painted += image.getPixel({x, y}) != sf::Color(56, 56, 60) ? 1 : 0;
    }
  }
  EXPECT_TRUE(drawn && image.getPixel({0, 0}) == sf::Color(56, 56, 60) && painted > 0);
  const std::optional<SavedAppearance> albaSaved = bench.Select("Alba") ? std::optional<SavedAppearance>(bench.OpenAppearance("heroe")) : std::nullopt;
  EXPECT_TRUE(albaSaved && albaSaved->appearance && albaReport.value("appearance", nlohmann::json()) == albaSaved->appearance->ToJson());
  EXPECT_TRUE(albaReport.value("hits", 0) == 2 && albaReport.value("stable", false) && albaReport.value("independent", false));
  EXPECT_TRUE(albaReport.value("afterMenu", false) && albaReport.value("againSource", "") == "game");
  EXPECT_TRUE(OnlyFrom(albaReport.value("textures", nlohmann::json()), {"FixtureA/1.1.0/", "Common/1.0.0/"}));
  // La linterna no se refleja en W.
  const nlohmann::json *west = ViewOf(albaReport, "W");
  EXPECT_TRUE(west != nullptr && west->value("mirror", false) && west->value("from", "") == "E" && !west->value("unilateralFlipped", true));
  // El explorador de 8 direcciones anda.
  const nlohmann::json scoutReport = Play(root, "Alba", rows["Alba"], "character-alba-explorador", "alba-explorador", Played{"scout", "walk", "step"});
  EXPECT_TRUE(Clean(scoutReport) && scoutReport.value("hits", 0) == 4 && scoutReport.value("views", nlohmann::json::array()).size() == 8);
  const auto mirrors = [&](const std::string &view, const std::string &from) {
    const nlohmann::json *mirrored = ViewOf(scoutReport, view);
    return mirrored != nullptr && mirrored->value("mirror", false) && mirrored->value("from", "") == from;
  };
  EXPECT_TRUE(mirrors("SW", "SE") && mirrors("W", "E") && mirrors("NW", "NE"));
  // Bruma carga solo lo suyo y lo común.
  const nlohmann::json brumaReport = Play(root, "Bruma", rows["Bruma"], "character-bruma-heroe", "bruma-progreso", attack);
  EXPECT_TRUE(Clean(brumaReport) && brumaReport.value("hits", 0) == 2 && brumaReport.value("afterMenu", false));
  EXPECT_TRUE(OnlyFrom(brumaReport.value("textures", nlohmann::json()), {"FixtureB/1.0.0/", "Common/1.0.0/"}));
  const nlohmann::json albaLinen = albaReport.value("linen01", nlohmann::json());
  const nlohmann::json brumaLinen = brumaReport.value("linen01", nlohmann::json());
  EXPECT_TRUE(albaLinen.is_object() && brumaLinen.is_object() && albaLinen.value("page", "") == "FixtureA/1.1.0/body.png" &&
              brumaLinen.value("page", "") == "FixtureB/1.0.0/body.png" && albaLinen.value("sha256", "") != brumaLinen.value("sha256", ""));

  // La vista previa da la misma pose que el juego.
  const auto previewPose = [&](const std::string &project, const std::string &name, const std::string &definition, const std::string &action) {
    if (!bench.Select(project) || !bench.Catalog().catalog) {
      return nlohmann::json();
    }
    const SavedAppearance saved = bench.OpenAppearance(name);
    AnimationManager clock;
    CharacterSprite2D preview(bench.Catalog().catalog, definition, clock, 3);
    CharacterProblems previewProblems;
    if (!saved.appearance || !preview.ApplyAppearance(*saved.appearance, previewProblems)) {
      return nlohmann::json();
    }
    return ReferencePose(preview, clock, 3, action, CharacterView::E, 2);
  };
  const auto samePose = [](const nlohmann::json &report, const nlohmann::json &preview) {
    const nlohmann::json pose = report.value("pose", nlohmann::json());
    return pose.is_object() && !pose.value("fragments", nlohmann::json::array()).empty() && pose == preview;
  };
  EXPECT_TRUE(samePose(albaReport, previewPose("Alba", "heroe", "settler", "attack")));
  EXPECT_TRUE(samePose(scoutReport, previewPose("Alba", "explorador", "scout", "walk")));
  EXPECT_TRUE(samePose(brumaReport, previewPose("Bruma", "heroe", "settler", "attack")));
  return TestSupport::Result();
}
