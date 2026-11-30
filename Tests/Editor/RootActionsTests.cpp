// Limpiar, eliminar, quitar y retirar con ventana.
#include "EditorSession.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/RootPanels.h"
#include "ProjectGenerator/Trash.h"
#include "RecycleBin.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <cstdlib>

namespace {
  using namespace EditorTest;

  // Posición de la raíz en la lista del gestor.
  std::string RowOf(AeEditor::EditorApp &app, const fs::path &root) {
    const std::vector<AeEditor::ManagedRoot> &roots = app.Projects()->Roots();
    for (std::size_t index = 0; index < roots.size(); ++index) {
      if (AeEditor::SameRoot(roots[index].entry.path, root)) {
        return "projects.root." + std::to_string(index);
      }
    }
    return "projects.root.none";
  }

  // Archivos fuera de Build, que Limpiar no toca.
  std::map<std::string, std::string> Sources(const fs::path &root) {
    auto files = RootFixture::Snapshot(root);
    std::erase_if(files, [](const auto &entry) { return entry.first.rfind("Build", 0) == 0; });
    return files;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // un fallo interno termina sin diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_root_actions");
  const fs::path home = workspace.Root() / "editor-home";
  const fs::path projects = workspace.Root() / "Proyectos";
  RootFixture::Write(home / "preferences.json", "{\"schemaVersion\": 1, \"projectsFolder\": \"" + AeProject::Text::PathToUtf8(projects) + "\"}");
  const fs::path archipelago = projects / "Archipielago";
  const fs::path other = projects / "Otra";
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(archipelago), "--id", "Isla", "--profile", "minimal@1", "--part", "Rules"}) == 0);
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(archipelago), "--id", "Faro", "--profile", "minimal@1"}) == 0);
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(other), "--id", "Otra", "--profile", "minimal@1"}) == 0);
  // Restos de compilación y archivos del jugador.
  RootFixture::Write(archipelago / "Build" / "CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=Archipielago\n");
  RootFixture::Write(archipelago / "Build" / "Content" / "Save.json", "{\"puntos\": 7}\n");
  RootFixture::Write(archipelago / "Build" / "Content" / "Slots" / "partida-1.json", "{\"nivel\": 2}\n");
  RootFixture::Write(archipelago / "Build" / "Content" / "Screenshots" / "captura.png", "png");

  const char *captureFolder = std::getenv("AE_EDITOR_TEST_CAPTURES");
  SessionOptions options;
  options.home = home;
  options.captures = captureFolder != nullptr ? fs::path(captureFolder) : fs::path();
  options.showProjects = true;
  options.panels = [](AeEditor::EditorApp &app) {
    app.AddPanel(std::make_unique<AeEditor::ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<AeEditor::ExplorerPanel>(app));
    app.AddPanel(std::make_unique<AeEditor::ContentPanel>(app));
    app.AddPanel(std::make_unique<AeEditor::DetailsPanel>(app));
  };
  const bool own = AeEditor::Viewports::Supported(); // con varias ventanas, el gestor es una ventana propia

  Session session(options);
  EXPECT_TRUE(session.Start());
  AeEditor::EditorApp &app = session.App();
  EXPECT_TRUE(app.Projects()->AddExisting(archipelago).Listed() && app.Projects()->AddExisting(other).Listed());
  session.Frames(3);
  const auto manager = [&] { return own ? session.WindowOf(session.Projects()) : session.Window(); };
  const auto shot = [&](const std::string &name) { // el gestor y sus confirmaciones están en su propia ventana
    if (own) {
      session.CapturePanel(session.Projects(), name);
    } else {
      session.Capture(name);
    }
  };

  // Limpiar borra Build y conserva lo del jugador.
  const auto sources = Sources(archipelago);
  EXPECT_TRUE(session.Click(RowOf(app, archipelago)) && session.Click("projects.clean"));
  EXPECT_TRUE(app.Probe().Find("clean.confirm").has_value());
  shot("01-limpiar-la-compilacion");
  EXPECT_TRUE(session.Click("clean.confirm"));
  EXPECT_FALSE(fs::exists(archipelago / "Build" / "CMakeCache.txt"));
  EXPECT_TRUE(RootFixture::Read(archipelago / "Build" / "Content" / "Save.json") == "{\"puntos\": 7}\n");
  EXPECT_TRUE(RootFixture::Read(archipelago / "Build" / "Content" / "Slots" / "partida-1.json") == "{\"nivel\": 2}\n");
  EXPECT_TRUE(RootFixture::Read(archipelago / "Build" / "Content" / "Screenshots" / "captura.png") == "png");
  EXPECT_TRUE(Sources(archipelago) == sources);

  // Con la raíz abierta no se elimina.
  app.OpenRoot(other);
  session.Frames(4);
  EXPECT_TRUE(session.Click("menu.file") && session.Click("menu.file.projects") && app.ProjectsOpen());
  const auto otherBefore = RootFixture::Snapshot(other);
  EXPECT_TRUE(session.Click(RowOf(app, other)) && session.Click("projects.delete"));
  EXPECT_TRUE(app.Probe().Find("delete.problem").has_value() && !app.Probe().Find("delete.confirm").has_value());
  shot("02-eliminar-rechazado");
  EXPECT_TRUE(session.Click("delete.cancel"));
  EXPECT_TRUE(RootFixture::Snapshot(other) == otherBefore);

  // Eliminar pide escribir el nombre exacto.
  EXPECT_TRUE(session.Click("projects.open_empty") && !app.CurrentRoot().has_value());
  EXPECT_TRUE(session.Click("menu.file") && session.Click("menu.file.projects"));
  EXPECT_TRUE(session.Click(RowOf(app, other)) && session.Click("projects.delete"));
  EXPECT_TRUE(app.Probe().Find("delete.name").has_value() && !app.Probe().Find("delete.problem").has_value());
  EXPECT_TRUE(session.Click("delete.confirm")); // desactivado sin el nombre
  EXPECT_TRUE(fs::exists(other) && app.Probe().Find("delete.name").has_value());
  EXPECT_TRUE(session.Click("delete.name"));
  session.Type(L"otra", manager());
  EXPECT_TRUE(session.Click("delete.confirm") && fs::exists(other)); // la capitalización también cuenta
  shot("03-eliminar-escribiendo-el-nombre");
  const char *recycle = std::getenv("AE_TEST_RECYCLE_BIN");
  if (recycle != nullptr && std::string(recycle) == "1") {
    // Con el nombre exacto va a la papelera y se restaura.
    EXPECT_TRUE(session.Click("delete.cancel") && session.Click("projects.delete") && session.Click("delete.name"));
    session.Type(L"Otra", manager()); // al abrirse otra vez, el campo empieza vacío
    EXPECT_TRUE(session.Click("delete.confirm"));
    EXPECT_TRUE(!fs::exists(other) && app.Projects()->Find(other) == nullptr);
    EXPECT_TRUE(RecycleBin::Restore(other));
    EXPECT_TRUE(RootFixture::Snapshot(other) == otherBefore);
  } else {
    std::printf("sin AE_TEST_RECYCLE_BIN=1: no se usa la papelera de Windows\n");
    EXPECT_TRUE(session.Click("delete.cancel"));
  }

  // Quitar de la lista no toca la carpeta.
  const auto archipelagoBefore = RootFixture::Snapshot(archipelago);
  EXPECT_TRUE(session.Click(RowOf(app, archipelago)) && session.Click("projects.remove"));
  shot("04-quitar-de-la-lista");
  EXPECT_TRUE(session.Click("remove.confirm"));
  EXPECT_TRUE(app.Projects()->Find(archipelago) == nullptr && RootFixture::Snapshot(archipelago) == archipelagoBefore);
  EXPECT_TRUE(RootFixture::Read(home / "projects.json").find("Archipielago") == std::string::npos);

  // Retirar Faro lo manda entero a .ae-trash.
  EXPECT_TRUE(app.Projects()->AddExisting(archipelago).Listed());
  app.OpenRoot(archipelago);
  session.Frames(4);
  AeEditor::ProjectView &view = app.View();
  EXPECT_TRUE(view.SelectGame("Faro"));
  session.Frames(2);
  EXPECT_TRUE(session.Click("details.remove"));
  EXPECT_TRUE(app.Probe().Find("remove_game.confirm").has_value());
  session.Capture("05-retirar-un-juego");
  EXPECT_TRUE(session.Click("remove_game.confirm"));
  session.Frames(2);
  EXPECT_FALSE(fs::exists(archipelago / "Games" / "Projects" / "Faro.json") || fs::exists(archipelago / "Games" / "Source" / "Faro.cpp"));
  EXPECT_TRUE(view.Games().size() == 1 && view.Game("Isla") != nullptr && view.Trash().size() == 1);
  const std::string removed = view.Trash().empty() ? std::string() : view.Trash().front().name;
  EXPECT_TRUE(fs::exists(AeProject::TrashFolder(archipelago) / removed / "Games" / "Source" / "Faro.cpp"));

  // Restaurar devuelve Faro con sus bytes.
  EXPECT_TRUE(session.Click("explorer.trash." + removed + ".restore"));
  session.Frames(2);
  EXPECT_TRUE(view.Games().size() == 2 && view.Trash().empty() && RootFixture::Snapshot(archipelago) == archipelagoBefore);

  // Una retirada cortada se ve y se termina.
  try {
    AeProject::Remove(archipelago, "Faro", [](int step, std::string_view) {
      if (step == 2) {
        throw std::runtime_error("corte de prueba"); // tras mover el descriptor y la primera fuente
      }
    });
  } catch (const std::runtime_error &) {
  }
  session.Frames(130); // el editor mira la raíz cada dos segundos
  EXPECT_TRUE(view.Trash().size() == 1 && view.Trash().front().interrupted && view.Games().size() == 1);
  const std::string cut = view.Trash().empty() ? std::string() : view.Trash().front().name;
  EXPECT_TRUE(app.Probe().Find("explorer.trash." + cut + ".finish").has_value());
  session.Capture("06-retirada-cortada");
  EXPECT_TRUE(session.Click("explorer.trash." + cut + ".finish"));
  session.Frames(2);
  EXPECT_TRUE(view.Trash().size() == 1 && !view.Trash().front().interrupted && !fs::exists(archipelago / "Games" / "Projects" / ".ae-journal"));
  EXPECT_TRUE(session.Click("explorer.trash." + cut + ".restore"));
  session.Frames(2);
  EXPECT_TRUE(view.Games().size() == 2 && RootFixture::Snapshot(archipelago) == archipelagoBefore);
  EXPECT_TRUE(session.Close());
  return TestSupport::Result();
}
