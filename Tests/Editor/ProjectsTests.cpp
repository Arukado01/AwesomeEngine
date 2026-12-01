// Gestor de proyectos con ventana (ED-03, 4C.2), manejado con mensajes publicados en las ventanas del editor (EditorSession.h).
// Arranca como AwesomeEditor: solo con el gestor. Se añaden raíces existentes, se crea un juego con el asistente y se abre.
#include "EditorSession.h"
#include "ProjectGenerator/Cli.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <chrono>
#include <cstdlib>
#include <sstream>

namespace {
  using namespace EditorTest;
  const fs::path CATALOG = AeProject::Text::PathFromUtf8(AE_TEST_CATALOG_DIR);

  int Cli(std::vector<std::string> arguments) {
    std::ostringstream out, err;
    arguments.insert(arguments.begin() + 1, {"--catalog", AeProject::Text::PathToUtf8(CATALOG)});
    return AeProject::RunCli(arguments, AeProject::CliDefaults{CATALOG, {"AE_ENABLE_LAN=OFF"}}, out, err);
  }

  std::map<std::string, std::string> Tree(const fs::path &root) {
    std::map<std::string, std::string> files;
    if (fs::exists(root)) {
      for (const fs::directory_entry &entry : fs::recursive_directory_iterator(root)) {
        if (entry.is_regular_file()) {
          files[AeProject::Text::PathToUtf8(entry.path().lexically_relative(root))] = ReadBytes(entry.path());
        }
      }
    }
    return files;
  }

  std::wstring Wide(const fs::path &path) { return path.wstring(); }

  // Frames del editor hasta que se cumpla, con un límite: el editor de la raíz se compila y se lanza a su ritmo.
  bool WaitFor(Session &session, const std::function<bool()> &done, int seconds) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!done() && std::chrono::steady_clock::now() < limit) {
      session.Frames(5);
    }
    return done();
  }

  std::wstring Title(HWND window) {
    wchar_t text[256] = {};
    GetWindowTextW(window, text, 256);
    return text;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_projects");
  const fs::path home = workspace.Root() / "editor-home";
  const fs::path projectsFolder = workspace.Root() / "Proyectos";
  // La carpeta de proyectos ya elegida: la prueba nunca escribe en los Documentos del usuario.
  WriteBytes(home / "preferences.json", "{\"schemaVersion\": 1, \"projectsFolder\": \"" + AeProject::Text::PathToUtf8(projectsFolder) + "\"}");

  // Dos raíces que ya existían: una válida y otra con un descriptor inválido.
  const fs::path port = workspace.Root() / "externas" / "Puerto";
  const fs::path broken = workspace.Root() / "externas" / "Rota";
  EXPECT_TRUE(Cli({"create", "--root", AeProject::Text::PathToUtf8(port), "--id", "Puerto", "--profile", "minimal@1"}) == 0);
  EXPECT_TRUE(Cli({"create", "--root", AeProject::Text::PathToUtf8(broken), "--id", "Rota", "--profile", "minimal@1"}) == 0);
  {
    std::string text = ReadBytes(broken / "Games" / "Projects" / "Rota.json");
    const std::size_t at = text.find("\"visible\": true");
    if (at != std::string::npos) {
      text.replace(at, std::string("\"visible\": true").size(), "\"visible\": 3");
    }
    WriteBytes(broken / "Games" / "Projects" / "Rota.json", text);
  }
  const std::map<std::string, std::string> portBefore = Tree(port), brokenBefore = Tree(broken);

  const char *captureFolder = std::getenv("AE_EDITOR_TEST_CAPTURES");
  SessionOptions options;
  options.home = home;
  options.captures = captureFolder != nullptr ? fs::path(captureFolder) : fs::path();
  options.showProjects = true;
  // El simulador hace de CMake y del editor de la raíz: «Abrir» no compila nada de verdad.
  const fs::path child = AeProject::Text::PathFromUtf8(AE_TEST_CHILD_EXE);
  options.adjustBuild = [&child](AeEditor::BuildSettings &settings) { settings.cmake = L"\"" + child.wstring() + L"\" cmake"; };
  const bool own = AeEditor::Viewports::Supported(); // con varias ventanas, el gestor es una ventana propia
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    EXPECT_TRUE(app.ProjectsOpen() && app.Projects() != nullptr && app.Projects()->Ready() && app.Projects()->Roots().empty());
    const HWND main = session.Window();
    HWND manager = main;
    if (own) {
      // Solo se ve el gestor, en su propia ventana del sistema: con marco y título, icono en la barra de tareas y sin dueña.
      EXPECT_TRUE(!app.MainVisible() && IsWindowVisible(main) == 0);
      const Placement window = session.Projects();
      manager = session.WindowOf(window);
      EXPECT_TRUE(!window.inMainViewport && manager != main && IsWindowVisible(manager) != 0);
      const LONG_PTR style = GetWindowLongPtrW(manager, GWL_STYLE), exStyle = GetWindowLongPtrW(manager, GWL_EXSTYLE);
      EXPECT_TRUE((style & WS_CAPTION) == WS_CAPTION && (exStyle & WS_EX_APPWINDOW) != 0 && (exStyle & WS_EX_TOOLWINDOW) == 0);
      EXPECT_TRUE(GetWindow(manager, GW_OWNER) == nullptr);
      EXPECT_TRUE(Title(manager) == L"Awesome Engine · Proyectos");
      EXPECT_TRUE(AeEditor::Viewports::GetStats().activationChanges == 0);
      session.CapturePanel(window, "01-gestor-vacio");
    } else {
      EXPECT_TRUE(app.MainVisible() && session.Projects().inMainViewport); // sin varias ventanas, dentro de la principal
    }

    // 1. Añadir las dos raíces existentes desde la ventana: la válida se lista con su estado y la inválida con su diagnóstico.
    EXPECT_TRUE(session.Click("projects.add.path"));
    session.Type(Wide(port), manager);
    EXPECT_TRUE(session.Click("projects.add"));
    const AeEditor::ManagedRoot *listed = app.Projects()->Find(port);
    EXPECT_TRUE(listed != nullptr && listed->report.state == AeEditor::RootState::NotBuilt);
    EXPECT_TRUE(session.Click("projects.add.path"));
    session.Type(Wide(broken), manager);
    EXPECT_TRUE(session.Click("projects.add"));
    const AeEditor::ManagedRoot *failed = app.Projects()->Find(broken);
    EXPECT_TRUE(failed != nullptr && failed->report.state == AeEditor::RootState::Errors && failed->report.diagnostic.find("menu.visible") != std::string::npos);
    EXPECT_TRUE(app.Projects()->Roots().size() == 2 && Tree(port) == portBefore && Tree(broken) == brokenBefore);
    // La inválida no se abre: su botón está desactivado.
    const std::vector<AeEditor::ManagedRoot> &roots = app.Projects()->Roots();
    const int brokenRow = AeEditor::SameRoot(roots[0].entry.path, broken) ? 0 : 1;
    EXPECT_TRUE(session.Click("projects.root." + std::to_string(brokenRow)));
    EXPECT_TRUE(session.Click("projects.open"));
    EXPECT_TRUE(app.ProjectsOpen() && !app.CurrentRoot().has_value());
    if (own) {
      session.CapturePanel(session.Projects(), "02-recientes-con-una-raiz-invalida");
    }

    // 2. Nuevo proyecto con el asistente, todo con el ratón y el teclado: raíz nueva, minimal@1, save-json, título y el par Rules.
    EXPECT_TRUE(session.Click("projects.tab.new"));
    EXPECT_TRUE(session.Click("wizard.root_name"));
    session.Type(L"Archipielago", manager);
    EXPECT_TRUE(session.Click("wizard.id"));
    session.Type(L"Isla", manager);
    EXPECT_TRUE(session.Click("wizard.next"));
    AeEditor::CreateWizard *wizard = app.Projects()->Wizard();
    EXPECT_TRUE(wizard != nullptr && wizard->Step() == AeEditor::WizardStep::Profile);
    EXPECT_TRUE(session.Click("wizard.next"));
    EXPECT_TRUE(session.Click("wizard.capability.save-json"));
    EXPECT_TRUE(wizard != nullptr && wizard->Input().request.enable == std::vector<std::string>{"save-json"});
    EXPECT_TRUE(session.Click("wizard.next"));
    EXPECT_TRUE(session.Click("wizard.title"));
    session.Type(L"Isla del tesoro", manager);
    EXPECT_TRUE(session.Click("wizard.next"));
    EXPECT_TRUE(session.Click("wizard.part_name"));
    session.Type(L"Rules", manager);
    EXPECT_TRUE(session.Click("wizard.part_add"));
    EXPECT_TRUE(wizard != nullptr && wizard->Input().request.parts == std::vector<std::string>{"Rules"});
    EXPECT_TRUE(session.Click("wizard.next"));
    EXPECT_TRUE(wizard != nullptr && wizard->Step() == AeEditor::WizardStep::Plan && wizard->CanCreate());
    if (own) {
      session.CapturePanel(session.Projects(), "03-plan-del-asistente");
    }
    EXPECT_TRUE(session.Click("wizard.create"));
    const fs::path created = projectsFolder / "Archipielago";
    // Lo creado desde la ventana es idéntico a lo que crea ae-project create con la misma petición.
    const fs::path cli = workspace.Root() / "cli" / "Archipielago";
    EXPECT_TRUE(Cli({"create", "--root", AeProject::Text::PathToUtf8(cli), "--id", "Isla", "--profile", "minimal@1", "--enable", "save-json", "--part", "Rules",
                     "--title", "Isla del tesoro"}) == 0);
    EXPECT_TRUE(!Tree(created).empty() && Tree(created) == Tree(cli));
    EXPECT_TRUE(app.Projects()->Find(created) != nullptr && app.Projects()->Roots().size() == 3);

    // 3. Abrir la raíz creada: el gestor compila su editor (aquí, el simulador) y lo abre en su propio proceso (Docs 12 §8).
    EXPECT_TRUE(session.Click("wizard.open_created"));
    EXPECT_TRUE(WaitFor(session, [&app] { return app.Editors().State() != AeEditor::LaunchState::Building; }, 60));
    EXPECT_TRUE(app.Editors().State() == AeEditor::LaunchState::Launched && app.Editors().IsOpen(created));
    EXPECT_TRUE(app.ProjectsOpen() && !app.CurrentRoot().has_value()); // el gestor no la abre en su propia ventana
    EXPECT_TRUE(AeEditor::SameRoot(app.Projects()->Roots().front().entry.path, created)); // ya es la primera de Recientes
    const fs::path editorFolder = created / "Build" / "Editor";
    EXPECT_TRUE(WaitFor(session, [&editorFolder] { return ReadBytes(editorFolder / "launches.txt").find("--manager") != std::string::npos; }, 30));
    if (own) {
      session.CapturePanel(session.Projects(), "04-gestor-con-el-editor-abierto");
    }
    WriteBytes(editorFolder / "quit.flag", ""); // el editor simulado se cierra como lo haría el usuario
    EXPECT_TRUE(WaitFor(session, [&app] { return !app.Editors().AnyOpen(); }, 30));

    // 4. El editor sin proyecto muestra la principal; Archivo → Proyectos vuelve al gestor, con la raíz la primera de Recientes.
    EXPECT_TRUE(session.Click("projects.open_empty"));
    session.Frames(4);
    EXPECT_TRUE(app.MainVisible() && IsWindowVisible(main) != 0 && !app.ProjectsOpen());
    EXPECT_TRUE(session.Click("menu.file") && session.Click("menu.file.projects"));
    EXPECT_TRUE(app.ProjectsOpen() && AeEditor::SameRoot(app.Projects()->Roots().front().entry.path, created));
    // Herramientas → Catálogo abre el panel con los perfiles y las capacidades del generador.
    if (own) {
      PostMessageW(session.WindowOf(session.Projects()), WM_CLOSE, 0, 0); // como su botón de cerrar
      session.Frames(4);
      EXPECT_TRUE(!app.ProjectsOpen() && app.MainVisible()); // con el editor a la vista, cerrar el gestor no es salir
    }
    EXPECT_TRUE(session.Click("menu.tools") && session.Click("menu.tools.catalog"));
    session.Frames(3);
    EXPECT_TRUE(app.IsPanelOpen("catalog") && app.Probe().Find("catalog.profile.minimal@1").has_value() &&
                app.Probe().Find("catalog.module.save-json").has_value());
    session.Capture("05-panel-catalogo");

    // 4b. Una raíz abierta en la ventana del gestor, como con su «Compilar», no tiene su juego (4C.9, recorrido de ED-10).
    // El centro dice dónde se juega, y su botón enseña el gestor y abre el editor de la raíz, como «Abrir».
    if (!own) {
      EXPECT_TRUE(session.Click("projects.open_empty")); // sin varias ventanas, el gestor está dentro de la principal y tapa su centro
    }
    app.OpenRoot(created);
    session.Frames(4);
    const std::optional<AeEditor::UiRect> offer = app.Probe().Find("center.open_root_editor");
    EXPECT_TRUE(app.CurrentRoot().has_value() && !app.ProjectsOpen() && offer.has_value());
    session.Capture("06-raiz-en-la-ventana-general");
    // Mientras se arrastra un panel, el aviso no tapa la casilla central de acoplamiento: la Consola se acopla en el centro.
    if (offer) {
      const ImVec2 middle = offer->Center();
      bool hiddenWhileDragging = true;
      session.Drag(Handle(session.Where("console")), [middle] { return middle; },
                   [&app, &hiddenWhileDragging](ImVec2) { hiddenWhileDragging = hiddenWhileDragging && !app.Probe().Find("center.open_root_editor").has_value(); });
      session.Frames(4);
      EXPECT_TRUE(hiddenWhileDragging && session.Where("console").docked && !app.Probe().Find("center.open_root_editor").has_value());
    }
    session.Run([&app] { app.ResetLayout(); }, 8); // la Consola vuelve abajo y el centro queda vacío otra vez
    fs::remove(editorFolder / "quit.flag"); // el editor simulado anterior se cerró con ella: si siguiera, el nuevo se cerraría al abrir
    fs::remove(editorFolder / "launches.txt");
    EXPECT_TRUE(session.Click("center.open_root_editor"));
    EXPECT_TRUE(app.ProjectsOpen());
    EXPECT_TRUE(own || !app.Probe().Find("center.open_root_editor").has_value()); // con el gestor dentro de la principal, el aviso no se pinta encima
    EXPECT_TRUE(WaitFor(session, [&app] { return app.Editors().State() != AeEditor::LaunchState::Building; }, 60));
    EXPECT_TRUE(app.Editors().State() == AeEditor::LaunchState::Launched && app.Editors().IsOpen(created));
    EXPECT_TRUE(WaitFor(session, [&editorFolder] { return ReadBytes(editorFolder / "launches.txt").find("--manager") != std::string::npos; }, 30));
    WriteBytes(editorFolder / "quit.flag", "");
    EXPECT_TRUE(WaitFor(session, [&app] { return !app.Editors().AnyOpen(); }, 30));
    EXPECT_TRUE(session.Close());
  }

  // 5. La lista se guardó; al volver a abrir, el gestor aparece de nuevo y cerrarlo sin abrir nada es salir.
  {
    const nlohmann::json saved = nlohmann::json::parse(ReadBytes(home / "projects.json"), nullptr, false);
    EXPECT_TRUE(saved.is_object() && saved["roots"].size() == 3);
    Session session(options);
    EXPECT_TRUE(session.Start());
    EXPECT_TRUE(session.App().ProjectsOpen() && session.App().Projects()->Roots().size() == 3);
    if (own) {
      PostMessageW(session.WindowOf(session.Projects()), WM_CLOSE, 0, 0);
      EXPECT_FALSE(session.Frames(6)); // el editor sale de su bucle
    }
  }
  return TestSupport::Result();
}
