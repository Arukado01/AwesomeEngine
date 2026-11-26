// Los once pasos de 04 §6.2 (5C.5, LAB-02 y FAB-12): dos proyectos minimal@1 con A, B y Common, y un juego sin CharacterLab que lo abre.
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

  const fs::path FIXTURES = AE_TEST_CHARACTER_FIXTURES; // Tests/Fixtures/Characters: A, B y Common, cada uno con la forma de Content/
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

  // Las filas de la tabla de catálogos que el registro regenerado compila en el juego, por proyecto.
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

  // Lo que se juega en la escena: la definición, su acción y la marca que se cuenta.
  struct Played {
    std::string definition;
    std::string action;
    std::string mark;
  };

  // La escena del juego en su propio proceso, lanzado desde la raíz como el juego, con la fila de su tabla; devuelve su informe.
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
      std::fprintf(stderr, "consumidor %s: %s\n", project.c_str(), output.c_str());
    }
    return report;
  }

  // El informe llegó y la escena no tuvo problemas.
  bool Clean(const nlohmann::json &report) { return report.is_object() && report.value("problems", nlohmann::json::array()).empty(); }

  // Todas las páginas que cargó el juego son de su catálogo o de lo que importa.
  bool OnlyFrom(const nlohmann::json &textures, const std::vector<std::string> &prefixes) {
    return textures.is_array() && !textures.empty() && std::ranges::all_of(textures, [&](const nlohmann::json &texture) {
             return std::ranges::any_of(prefixes, [&](const std::string &prefix) { return texture.get<std::string>().starts_with(prefix); });
           });
  }

  // Lo que dio el juego de una vista, dentro del propio informe: value() devolvería una copia que muere al salir.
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
  // Una raíz con dos juegos minimal@1: Alba con fixture-a y Bruma con fixture-b, los dos con Common importado.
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

  // Paso 1: el espacio de trabajo ve los proyectos de la raíz que declaran catálogo.
  Workbench bench;
  int revision = 1;
  bench.Sync(root, Games(generator, root), revision);
  EXPECT_TRUE(bench.Projects().size() == 2 && bench.Projects()[0].id == "Alba" && bench.Projects()[1].id == "Bruma");
  // Pasos 2 y 3: elegir proyecto deja su catálogo exacto, validado entero con sus importaciones.
  EXPECT_TRUE(bench.Select("Alba") && bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.0.0");
  const std::shared_ptr<const CharacterCatalog2D> albaCatalog = bench.Catalog().catalog;
  if (!albaCatalog) {
    return TestSupport::Result();
  }

  // Paso 4: la definición settler parte de la reserva de su slot obligatorio.
  CharacterProblems problems;
  std::optional<AppearanceDraft> hero = AppearanceDraft::Start(albaCatalog, "settler", problems);
  EXPECT_TRUE(hero && hero->Applied().slots.size() == 1 && hero->Applied().slots.at("torso").part == "linen01");
  if (!hero) {
    return TestSupport::Result();
  }
  // Paso 5: torso, cara, pelo y el sombrero de Common.
  hero->SetPart("face", "face01");
  hero->SetPart("hair", "short02");
  hero->SetPart("head", "common:hat01");
  EXPECT_TRUE(hero->Apply(problems));
  // Paso 6: la linterna, la ropa azul y el pelo castaño, y el sombrero oculto; ocultar la cara se rechaza con su slot y «Cancelar» vuelve.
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
  // Paso 7: las vistas del perfil de 4 direcciones (W, espejo de E) y las de 8 de scout (SW, W y NW, espejos).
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
  // Paso 9: la validación completa no deja nada sin cubrir, en ninguna acción ni vista.
  EXPECT_TRUE(coverageProblems.empty() && albaCatalog->Model().Covers("settler", "2d", problems) && albaCatalog->Model().Covers("scout", "2d", problems));
  Print(coverageProblems, "cobertura");
  // Paso 8: la acción con su reloj; cambiar el equipo a mitad conserva el cuadro.
  AnimationManager animations;
  CharacterSprite2D actor(albaCatalog, "settler", animations, 1);
  EXPECT_TRUE(actor.ApplyAppearance(hero->Applied(), problems) && actor.SetAction("walk"));
  animations.AdvanceGroup(1, 3.5f / 8.f);
  hero->SetPart("tool.right", "");
  EXPECT_TRUE(hero->Apply(problems) && actor.ApplyAppearance(hero->Applied(), problems) && actor.Frame() == 3);
  hero->SetPart("tool.right", "lantern01");
  EXPECT_TRUE(hero->Apply(problems) && actor.ApplyAppearance(hero->Applied(), problems) && actor.Frame() == 3);
  // Paso 10: guardarlas en slots de SaveManager de la raíz, por proyecto y nombre (R38).
  EXPECT_TRUE(bench.SaveAppearance("heroe", hero->Applied(), false).empty() && bench.SaveAppearance("explorador", scout->Applied(), false).empty());
  EXPECT_TRUE(fs::exists(content / "Slots" / "character-alba-heroe.json") && fs::exists(content / "Slots" / "character-alba-explorador.json"));

  // Una versión nueva (linen01 con la variante worn) mientras ae-project add-part cambia el mismo descriptor: los dos toman el mismo
  // bloqueo y cotejan su huella; CharacterLab, con la base vieja, no escribe nada, add-part conserva lo suyo, y al repetir sale bien.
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
    std::fprintf(stderr, "publicar otra vez: %s\n", again.message.c_str()); // el motivo, si vuelve a fallar (H-58)
  }
  const std::string published = RootFixture::Read(alba);
  EXPECT_TRUE(Contains(published, "Ruta") && Contains(published, "Characters/FixtureA/1.1.0/catalog.json"));
  // Un borrador preparado y cancelado no cambia nada: la última publicación sigue cargando.
  bench.Sync(root, Games(generator, root), ++revision);
  PartChange cancelled;
  cancelled.channels = {"trim"};
  planProblems.clear();
  EXPECT_TRUE(bench.PlanPartEdit("linen01", cancelled, planProblems).has_value() && RootFixture::Read(alba) == published);
  EXPECT_TRUE(bench.Catalog().catalog && bench.Catalog().catalog->Identity() == "fixture-a@1.1.0");
  // Las guardadas pasan a 1.1.0 por su paso, de forma explícita; los originales quedan aparte.
  for (const char *name : {"heroe", "explorador"}) {
    const SavedAppearance saved = bench.OpenAppearance(name);
    const std::optional<MigrationProposal> proposal = saved.appearance ? bench.ProposeMigration(*saved.appearance, problems) : std::nullopt;
    EXPECT_TRUE(proposal && bench.AcceptMigration(saved, proposal->after).empty());
    Print(problems, name);
  }

  // Bruma: cambiar de proyecto abre solo su catálogo y sus importaciones; su heroína se guarda en su propio slot.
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

  // El registro del siguiente build: la tabla lleva la versión nueva de Alba y la de siempre de Bruma.
  const fs::path out = root / "Build" / "registro";
  EXPECT_TRUE(RootFixture::Cli({"registry", "--root", AeProject::Text::PathToUtf8(root), "--out", AeProject::Text::PathToUtf8(out)}) == 0);
  std::map<std::string, Row> rows = RegistryRows(out);
  EXPECT_TRUE(rows.size() == 2 && rows["Alba"] == (Row{"fixture-a", "1.1.0", "Characters/FixtureA/1.1.0/catalog.json"}) &&
              rows["Bruma"] == (Row{"fixture-b", "1.0.0", "Characters/FixtureB/1.0.0/catalog.json"}));
  if (rows.size() != 2) {
    return TestSupport::Result();
  }

  // Paso 11, en cada juego y sin CharacterLab: su fila, su catálogo, la apariencia guardada, dos actores, el golpe con una sola marca
  // cada vez, dos dibujos que no avanzan nada, y el equipo y el color que vuelven igual tras guardar e ir al menú.
  const Played attack{"settler", "attack", "hit"};
  const fs::path picture = workspace.Root() / "alba-heroe.png";
  const nlohmann::json albaReport = Play(root, "Alba", rows["Alba"], "character-alba-heroe", "alba-progreso", attack, picture);
  EXPECT_TRUE(Clean(albaReport) && albaReport.value("source", "") == "characterlab");
  // Lo que dibuja el juego, para mirarlo a mano: los dos actores en S, E, N y W a escala 4, sobre el fondo y con algo dibujado.
  sf::Image image;
  const bool drawn = albaReport.value("picture", false) && image.loadFromFile(picture) && image.getSize() == sf::Vector2u(4 * 48 * 4, 2 * 64 * 4);
  int painted = 0; // píxeles que no son fondo en la celda del primer actor en E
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
  // La linterna es unilateral: en W, espejo de E, se dibuja con su propio arte y sin reflejar.
  const nlohmann::json *west = ViewOf(albaReport, "W");
  EXPECT_TRUE(west != nullptr && west->value("mirror", false) && west->value("from", "") == "E" && !west->value("unilateralFlipped", true));
  // El explorador de 8 direcciones anda: dos pasos por vuelta; SW, W y NW salen del espejo de SE, E y NE.
  const nlohmann::json scoutReport = Play(root, "Alba", rows["Alba"], "character-alba-explorador", "alba-explorador", Played{"scout", "walk", "step"});
  EXPECT_TRUE(Clean(scoutReport) && scoutReport.value("hits", 0) == 4 && scoutReport.value("views", nlohmann::json::array()).size() == 8);
  const auto mirrors = [&](const std::string &view, const std::string &from) {
    const nlohmann::json *mirrored = ViewOf(scoutReport, view);
    return mirrored != nullptr && mirrored->value("mirror", false) && mirrored->value("from", "") == from;
  };
  EXPECT_TRUE(mirrors("SW", "SE") && mirrors("W", "E") && mirrors("NW", "NE"));
  // Bruma carga solo lo suyo y lo de Common; su linen01 homónimo sale de su propia página, con otros píxeles.
  const nlohmann::json brumaReport = Play(root, "Bruma", rows["Bruma"], "character-bruma-heroe", "bruma-progreso", attack);
  EXPECT_TRUE(Clean(brumaReport) && brumaReport.value("hits", 0) == 2 && brumaReport.value("afterMenu", false));
  EXPECT_TRUE(OnlyFrom(brumaReport.value("textures", nlohmann::json()), {"FixtureB/1.0.0/", "Common/1.0.0/"}));
  const nlohmann::json albaLinen = albaReport.value("linen01", nlohmann::json());
  const nlohmann::json brumaLinen = brumaReport.value("linen01", nlohmann::json());
  EXPECT_TRUE(albaLinen.is_object() && brumaLinen.is_object() && albaLinen.value("page", "") == "FixtureA/1.1.0/body.png" &&
              brumaLinen.value("page", "") == "FixtureB/1.0.0/body.png" && albaLinen.value("sha256", "") != brumaLinen.value("sha256", ""));

  // LAB-02: con la guardada y el catálogo de su proyecto, la vista previa de CharacterLab da la misma pose de referencia que el juego.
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
