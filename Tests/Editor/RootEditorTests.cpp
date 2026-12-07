// Editor de una raíz (ED-08, 4C.7): su archivo junto a <proyecto>_editor, su sesión aparte y el arranque sin el gestor.
#include "Editor/BuildRunner.h"
#include "Editor/RootActions.h"
#include "Editor/RootEditor.h"
#include "EditorSession.h"
#include "Platform.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <algorithm>
#include <cstdlib>

namespace {
  using namespace EditorTest;

  bool HasLine(const std::vector<std::string> &lines, const std::string &part) {
    return std::ranges::any_of(lines, [&part](const std::string &line) { return line.find(part) != std::string::npos; });
  }

  std::wstring Title(HWND window) {
    wchar_t text[256] = {};
    GetWindowTextW(window, text, 256);
    return text;
  }

  // Lee el archivo de modo raíz y devuelve el problema, para comprobar los casos malos de una vez.
  std::string Problem(const fs::path &file) {
    std::string problem;
    EXPECT_FALSE(AeEditor::ReadRootEditorInfo(file, problem).has_value());
    return problem;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_root_editor");
  const fs::path home = workspace.Root() / "editor-home";

  // 1. Sin archivo, el ejecutable es el gestor: ni raíz ni problema.
  {
    std::string problem = "previo";
    EXPECT_FALSE(AeEditor::ReadRootEditorInfo(workspace.Root() / "no-existe" / "project.json", problem).has_value());
    EXPECT_TRUE(problem.empty());
  }

  // 2. Un archivo bueno da la raíz y el proyecto.
  {
    const fs::path file = workspace.Root() / "bueno" / "project.json";
    WriteBytes(file, "{\"schemaVersion\": 1, \"root\": \"C:/Proyectos/Isla Ñandú\", \"project\": \"isla\"}");
    std::string problem;
    const auto info = AeEditor::ReadRootEditorInfo(file, problem);
    EXPECT_TRUE(info && problem.empty());
    EXPECT_TRUE(info && info->project == "isla");
    EXPECT_TRUE(info && info->root == AeProject::Text::PathFromUtf8("C:/Proyectos/Isla Ñandú"));
  }

  // 3. Los que no sirven dicen el archivo y la causa: dañado, de un editor más nuevo, ruta relativa y sin proyecto.
  {
    const fs::path folder = workspace.Root() / "malos";
    WriteBytes(folder / "danado.json", "{ esto no es JSON");
    WriteBytes(folder / "futuro.json", "{\"schemaVersion\": 2, \"root\": \"C:/Raiz\", \"project\": \"raiz\"}");
    WriteBytes(folder / "relativa.json", "{\"schemaVersion\": 1, \"root\": \"Raiz\", \"project\": \"raiz\"}");
    WriteBytes(folder / "sin-proyecto.json", "{\"schemaVersion\": 1, \"root\": \"C:/Raiz\"}");
    EXPECT_TRUE(!Problem(folder / "danado.json").empty());
    EXPECT_TRUE(!Problem(folder / "futuro.json").empty());
    EXPECT_TRUE(Problem(folder / "relativa.json").find("'root'") != std::string::npos);
    EXPECT_TRUE(Problem(folder / "sin-proyecto.json").find("'project'") != std::string::npos);
  }

  // 4. La sesión de una raíz va en sessions/, con el mismo nombre para la misma carpeta escrita de otra forma.
  {
    const fs::path a = AeEditor::RootSessionFile(home, "C:/Proyectos/Isla");
    EXPECT_TRUE(a.parent_path() == home / "sessions" && a.extension() == ".json");
    EXPECT_TRUE(a.stem().string() == AeEditor::RootFileStem("C:/Proyectos/Isla"));
    EXPECT_TRUE(a == AeEditor::RootSessionFile(home, "c:\\proyectos\\isla\\"));
    EXPECT_FALSE(a == AeEditor::RootSessionFile(home, "C:/Proyectos/Faro"));
  }

  // 5. ae_add_project dejó junto a ae_game_root_editor su raíz, su Content/ y los recursos del editor.
  const fs::path editorExe = AeProject::Text::PathFromUtf8(AE_TEST_GAME_ROOT_EDITOR);
  const fs::path gameRoot = AeProject::Text::PathFromUtf8(AE_TEST_GAME_ROOT);
  {
    std::string problem;
    const auto info = AeEditor::ReadRootEditorInfo(editorExe.parent_path() / AeEditor::ROOT_EDITOR_FILE, problem);
    EXPECT_TRUE(info && problem.empty());
    EXPECT_TRUE(info && AeEditor::SameRoot(info->root, gameRoot));
    EXPECT_TRUE(info && info->project == "ae_game_root");
    EXPECT_TRUE(fs::is_regular_file(editorExe.parent_path() / "Content" / "Config.json")); // el de la raíz, sobre la base del motor
    EXPECT_TRUE(fs::is_regular_file(editorExe.parent_path() / "Content" / "Fonts" / "Relidux.otf"));
    // El cursor del motor va aparte del icono de la ventana: es su logo, lo traiga o no la raíz su propio icono.
    const fs::path cursor = editorExe.parent_path() / "Content" / "Textures" / "Cursor.png";
    EXPECT_TRUE(fs::is_regular_file(cursor) && ReadBytes(cursor) == ReadBytes(AeProject::Text::PathFromUtf8(AE_TEST_ENGINE_ICON)));
    EXPECT_TRUE(fs::is_directory(editorExe.parent_path() / "EditorAssets" / "Fonts"));
    EXPECT_FALSE(fs::exists(editorExe.parent_path() / "Content" / "Save.json")); // los archivos del jugador nunca se copian
  }

  // Una copia de la raíz de prueba: el editor solo lee la raíz, pero la del repositorio no se abre.
  const fs::path root = workspace.Root() / "Raiz de prueba";
  fs::copy(gameRoot, root, fs::copy_options::recursive);
  const fs::path rootSession = AeEditor::RootSessionFile(home, root);

  // 6. Arranca con la raíz abierta, sin el gestor y con los paneles de la raíz; su sesión se guarda aparte.
  {
    SessionOptions options;
    options.home = home;
    options.root = root;
    Session session(std::move(options));
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    EXPECT_TRUE(app.IsRootEditor());
    EXPECT_TRUE(app.CurrentRoot() && AeEditor::SameRoot(app.CurrentRoot()->path, root));
    EXPECT_FALSE(app.ProjectsOpen());
    EXPECT_TRUE(app.MainVisible());
    EXPECT_TRUE(Title(session.Window()).find(L"Raiz de prueba") != std::wstring::npos);
    EXPECT_TRUE(app.IsPanelOpen("explorer") && app.IsPanelOpen("content") && app.IsPanelOpen("details"));
    EXPECT_TRUE(app.View().IsOpen() && app.View().Games().size() == 1);
    session.Run([&app] { app.SetPanelOpen("content", false); }, 4);
  }
  EXPECT_TRUE(fs::is_regular_file(rootSession));
  EXPECT_FALSE(fs::exists(home / "session.json")); // la del gestor no se toca
  const std::string savedRoot = ReadBytes(rootSession);

  // 7. Al volver a abrirla recupera su distribución: Contenido sigue cerrado.
  {
    SessionOptions options;
    options.home = home;
    options.root = root;
    Session session(std::move(options));
    EXPECT_TRUE(session.Start());
    EXPECT_FALSE(session.App().IsPanelOpen("content"));
    EXPECT_TRUE(session.App().IsPanelOpen("explorer"));
  }

  // 8. El gestor (AwesomeEditor) guarda en session.json y no toca la sesión de la raíz.
  const std::string rootBeforeManager = ReadBytes(rootSession);
  {
    SessionOptions options;
    options.home = home;
    Session session(std::move(options));
    EXPECT_TRUE(session.Start());
    EXPECT_FALSE(session.App().IsRootEditor());
    EXPECT_FALSE(session.App().CurrentRoot().has_value());
    session.Frames(4);
  }
  EXPECT_TRUE(fs::is_regular_file(home / "session.json"));
  EXPECT_TRUE(ReadBytes(rootSession) == rootBeforeManager);
  EXPECT_FALSE(savedRoot.empty());

  // 9. «Compilar» desde el editor de una raíz solo compila el juego: su propio ejecutable está abierto y no se enlazaría.
  const fs::path child = AeProject::Text::PathFromUtf8(AE_TEST_CHILD_EXE);
  {
    SessionOptions options;
    options.home = home;
    options.root = root;
    options.project = "ae_game_root";
    options.adjustBuild = [&child](AeEditor::BuildSettings &settings) { settings.cmake = L"\"" + child.wstring() + L"\" cmake"; };
    Session session(std::move(options));
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    EXPECT_TRUE(app.StartBuild(AeEditor::BuildAction::Build, "Debug"));
    for (int wait = 0; wait < 600 && app.Build().Busy(); ++wait) {
      session.Frames(5);
    }
    EXPECT_TRUE(app.Build().State() == AeEditor::BuildState::Succeeded);
    EXPECT_TRUE(HasLine(app.Build().Output(), "simulator: targets: ae_game_root"));

    // 10. Sin un gestor que lo lanzara, «Compilar y reabrir» está apagado: nadie lo volvería a abrir.
    EXPECT_FALSE(app.CanReopen());
    EXPECT_TRUE(session.Click("menu.build") && session.Click("menu.build.reopen"));
    EXPECT_TRUE(session.Frames(4) && app.ExitCode() == 0);
  }

  // 11. Lanzado por un gestor vivo (aquí, la propia prueba), guarda la sesión y sale con el código acordado.
  {
    SessionOptions options;
    options.home = home;
    options.root = root;
    options.project = "ae_game_root";
    options.manager = AeEditor::Platform::CurrentProcessId();
    Session session(std::move(options));
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    EXPECT_TRUE(app.CanReopen());
    session.Run([&app] { app.SetPanelOpen("details", false); }, 4);
    EXPECT_TRUE(session.Click("menu.build") && session.Click("menu.build.reopen"));
    EXPECT_TRUE(app.ExitCode() == AeEditor::REOPEN_EXIT_CODE);
    EXPECT_FALSE(session.Frames(1)); // ya no corre: el gestor lo compilará y lo volverá a lanzar
  }

  // 12. Lo que se reabre recupera la distribución que tenía al salir: Detalles sigue cerrado.
  {
    SessionOptions options;
    options.home = home;
    options.root = root;
    Session session(std::move(options));
    EXPECT_TRUE(session.Start());
    EXPECT_FALSE(session.App().IsPanelOpen("details"));
  }

  return TestSupport::Result();
}
