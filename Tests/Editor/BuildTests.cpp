// Compilar y ejecutar con ventana.
#include "EditorSession.h"
#include "Editor/BuildRunner.h"
#include "Editor/Panels/BuildPanel.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/RootPanels.h"
#include "Editor/RootActions.h"
#include "RootFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <string_view>
#include <thread>

namespace {
  using namespace EditorTest;
  using AeEditor::BuildRefusal;
  using AeEditor::BuildState;

  bool HasLine(const std::vector<std::string> &lines, const std::string &part) {
    return std::ranges::any_of(lines, [&part](const std::string &line) { return line.find(part) != std::string::npos; });
  }

  double slowestFrame = 0.0; // frame más lento durante la compilación, en ms
  long long buildFrames = 0;

  // Mide los frames mientras compila.
  bool WaitBuild(Session &session, int seconds) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (session.App().Build().Busy() && std::chrono::steady_clock::now() < limit) {
      const auto before = std::chrono::steady_clock::now();
      session.Frames(1);
      slowestFrame = std::max(slowestFrame, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count());
      ++buildFrames;
    }
    return !session.App().Build().Busy();
  }

  // Espera el final y muestra la salida si falla.
  bool Ends(Session &session, BuildState expected, int seconds) {
    const bool finished = WaitBuild(session, seconds);
    const AeEditor::BuildRunner &runner = session.App().Build();
    if (finished && runner.State() == expected) {
      return true;
    }
    const std::vector<std::string> &output = runner.Output();
    std::printf("la compilacion acabo en el estado %d con el codigo %d; sus ultimas lineas:\n", static_cast<int>(runner.State()), runner.ExitCode());
    for (std::size_t i = output.size() > 40 ? output.size() - 40 : 0; i < output.size(); ++i) {
      std::printf("  | %.300s\n", output[i].c_str());
    }
    return false;
  }

  // Copia fuentes saltando rutas de más de 260.
  std::size_t CopySources(const fs::path &from, const fs::path &to) {
    std::size_t skipped = 0;
    std::error_code ec;
    fs::create_directories(to, ec);
    fs::recursive_directory_iterator entry(from, fs::directory_options::skip_permission_denied, ec);
    for (; !ec && entry != fs::recursive_directory_iterator(); entry.increment(ec)) {
      const fs::path target = to / entry->path().lexically_relative(from);
      std::error_code copyError;
      if (entry->is_directory(copyError)) {
        fs::create_directories(target, copyError);
      } else {
        fs::copy_file(entry->path(), target, fs::copy_options::overwrite_existing, copyError);
      }
      skipped += copyError ? 1 : 0;
    }
    return skipped + (ec ? 1 : 0);
  }

  // La salida muestra sus últimas líneas.
  bool OutputAtBottom() {
    const ImGuiContext *context = ImGui::GetCurrentContext();
    if (context == nullptr) {
      return false;
    }
    for (const ImGuiWindow *window : context->Windows) {
      if (std::string_view(window->Name).find("/##output_") != std::string_view::npos && window->WasActive) {
        std::printf("salida: desplazada %.0f de %.0f\n", window->Scroll.y, window->ScrollMax.y);
        return window->ScrollMax.y <= 0.f || window->Scroll.y >= window->ScrollMax.y - 1.f;
      }
    }
    return false;
  }

  bool WaitFor(Session &session, const std::function<bool()> &done, int seconds) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!done() && std::chrono::steady_clock::now() < limit) {
      session.Frames(10);
    }
    return done();
  }

  // Espera el arranque y dice por qué no empezó.
  bool Began(Session &session, const std::function<bool()> &started) {
    if (WaitFor(session, started, 10)) {
      return true;
    }
    const AeEditor::BuildRunner &runner = session.App().Build();
    std::printf("la compilacion no empezo: estado %d, rechazo %d, %.300s\n", static_cast<int>(runner.State()), static_cast<int>(runner.Refusal()),
                runner.Detail().c_str());
    return false;
  }

  // Archivo y línea que se rompen en el recorrido.
  struct Walk {
    fs::path root;
    fs::path source; // Games/Source/<ID>.cpp
    int timeout = 60; // segundos por compilación
    bool simulated = true; // el juego es ae_test_child, que dice su carpeta de trabajo
  };

  // El recorrido sobre la raíz abierta, paso a paso.
  void Run(Session &session, const Walk &walk, std::vector<std::pair<fs::path, int>> &opened, bool &withoutNinja, const std::function<void()> &makeSlow,
           const std::function<void()> &makeFast, const std::string &prefix) {
    AeEditor::EditorApp &app = session.App();
    AeEditor::BuildRunner &runner = app.Build();

    // Compilar sin caché configura antes.
    EXPECT_TRUE(session.Click("build.build") && Began(session, [&runner] { return runner.State() != BuildState::Idle; }));
    EXPECT_TRUE(Ends(session, BuildState::Succeeded, walk.timeout));
    EXPECT_TRUE(HasLine(runner.Output(), "Configuring done") || HasLine(runner.Output(), "Build files have been written"));
    const fs::path executable = AeEditor::GameExecutable(walk.root);
    EXPECT_TRUE(!executable.empty() && fs::exists(executable));
    session.Capture(prefix + "01-compilado");

    // Jugar arranca el juego desde su carpeta.
    EXPECT_TRUE(session.Click("build.play") && runner.GameRunning());
    const auto launched = std::chrono::steady_clock::now();
    (void)WaitFor(session, [&launched] { return std::chrono::steady_clock::now() - launched > std::chrono::seconds(3); }, 10);
    EXPECT_TRUE(runner.GameRunning());
    std::printf("%sjuego: %.200s\n", prefix.c_str(), runner.GameOutput().c_str());
    if (walk.simulated) {
      EXPECT_TRUE(runner.GameOutput().find("game cwd=" + AeProject::Text::PathToUtf8((walk.root / "Build").generic_string())) != std::string::npos);
    }
    EXPECT_TRUE(session.Click("build.stop_game") && WaitFor(session, [&runner] { return !runner.GameRunning(); }, 10));

    // Las pruebas de la raíz.
    EXPECT_TRUE(session.Click("build.test") && Ends(session, BuildState::Succeeded, walk.timeout));

    // Un error abre su archivo y línea.
    const std::string good = RootFixture::Read(walk.source);
    std::string broken = good;
    if (!broken.empty() && broken.back() != '\n') {
      broken += '\n';
    }
    const int errorLine = static_cast<int>(std::ranges::count(broken, '\n')) + 1;
    RootFixture::Write(walk.source, broken + "#error falta el jugador\n");
    EXPECT_TRUE(session.Click("build.build") && Ends(session, BuildState::Failed, walk.timeout));
    const bool found = std::ranges::any_of(runner.Diagnostics(), [&](const AeEditor::BuildDiagnostic &diagnostic) {
      return AeEditor::SameRoot(diagnostic.file, walk.source) && diagnostic.line == errorLine && diagnostic.error;
    });
    EXPECT_TRUE(found);
    session.Capture(prefix + "02-error-con-archivo-y-linea");
    opened.clear();
    EXPECT_TRUE(session.Click("build.diagnostic.0"));
    EXPECT_TRUE(opened.size() == 1 && AeEditor::SameRoot(opened[0].first, walk.source) && opened[0].second == errorLine);
    RootFixture::Write(walk.source, good);

    // Una compilación larga no bloquea y se cancela limpia.
    makeSlow();
    EXPECT_TRUE(session.Click("build.build") && Began(session, [&runner] { return runner.Busy(); }));
    EXPECT_TRUE(WaitFor(session, [&runner] { return runner.Progress() && runner.Progress()->first >= 1; }, walk.timeout));
    // La salida sigue bajando con líneas largas.
    EXPECT_TRUE(WaitFor(session, [&runner] { return runner.Output().size() >= 15; }, walk.timeout));
    session.Frames(3);
    EXPECT_TRUE(OutputAtBottom());
    EXPECT_TRUE(session.Click("explorer.selector") && app.Probe().Find("explorer.selector." + app.View().CurrentGame()).has_value());
    EXPECT_TRUE(session.Click("explorer.selector." + app.View().CurrentGame()) && runner.Busy()); // la interfaz respondió en mitad
    EXPECT_FALSE(app.StartBuild(AeEditor::BuildAction::Build, "Debug"));
    EXPECT_TRUE(runner.Refusal() == BuildRefusal::Busy && runner.Busy());
    EXPECT_TRUE(session.Click("build.play") && !runner.GameRunning() && runner.Busy()); // apagado, si no impediría enlazar
    AeEditor::BuildRunner other; // otro editor sobre la misma raíz
    AeEditor::BuildSettings same;
    EXPECT_FALSE(other.Start(walk.root, AeEditor::BuildAction::Build, same));
    EXPECT_TRUE(other.Refusal() == BuildRefusal::Locked || other.Refusal() == BuildRefusal::MissingTools);
    EXPECT_TRUE(AeEditor::BuildInProgress(walk.root));
    session.Capture(prefix + "03-compilando");
    EXPECT_TRUE(session.Click("build.cancel"));
    EXPECT_TRUE(runner.State() == BuildState::Cancelled && runner.ActiveProcesses() == 0 && !AeEditor::BuildInProgress(walk.root));
    makeFast();
    EXPECT_TRUE(session.Click("build.build") && Ends(session, BuildState::Succeeded, walk.timeout * 3)); // vuelve a compilar

    // Sin Ninja no se lanza nada y se avisa.
    withoutNinja = true;
    EXPECT_TRUE(session.Click("build.build"));
    EXPECT_TRUE(runner.Refusal() == BuildRefusal::MissingTools && runner.Detail().find("ninja") != std::string::npos && !runner.Busy());
    session.Capture(prefix + "04-sin-ninja");
    withoutNinja = false;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // un fallo interno termina sin diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_build");
  const fs::path home = workspace.Root() / "editor-home";
  const fs::path projects = workspace.Root() / "Proyectos";
  RootFixture::Write(home / "preferences.json", "{\"schemaVersion\": 1, \"projectsFolder\": \"" + AeProject::Text::PathToUtf8(projects) + "\"}");
  const fs::path root = projects / "Archipielago";
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(root), "--id", "Isla", "--profile", "minimal@1"}) == 0);
  // Herramientas con cmake y compilador, sin ninja.
  const fs::path tools = workspace.Root() / "sin-ninja";
  RootFixture::Write(tools / "cmake.cmd", "@echo off\n");
  RootFixture::Write(tools / "c++.cmd", "@echo off\n");

  const fs::path child = AeProject::Text::PathFromUtf8(AE_TEST_CHILD_EXE);
  const char *captureFolder = std::getenv("AE_EDITOR_TEST_CAPTURES");
  std::vector<std::pair<fs::path, int>> opened;
  bool withoutNinja = false;
  bool real = false;
  std::vector<std::string> depsArguments;
  SessionOptions options;
  options.home = home;
  options.captures = captureFolder != nullptr ? fs::path(captureFolder) : fs::path();
  options.showProjects = true;
  options.openFile = [&opened](const fs::path &file, int line) {
    opened.emplace_back(file, line);
    return true;
  };
  options.adjustBuild = [&](AeEditor::BuildSettings &settings) {
    if (!real) {
      settings.cmake = L"\"" + child.wstring() + L"\" cmake";
      settings.ctest = L"\"" + child.wstring() + L"\" ctest";
    } else {
      settings.configureArguments = depsArguments; // las dependencias, sin red
    }
    if (withoutNinja) {
      settings.path = tools.wstring();
    }
  };
  options.panels = [](AeEditor::EditorApp &app) {
    app.AddPanel(std::make_unique<AeEditor::ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<AeEditor::ExplorerPanel>(app));
    app.AddPanel(std::make_unique<AeEditor::ContentPanel>(app));
    app.AddPanel(std::make_unique<AeEditor::DetailsPanel>(app));
    app.AddPanel(std::make_unique<AeEditor::BuildPanel>(app));
  };

  Session session(options);
  EXPECT_TRUE(session.Start());
  AeEditor::EditorApp &app = session.App();
  EXPECT_TRUE(app.MissingToolsAtStart().empty()); // este equipo tiene cmake, ninja y g++ en PATH
  EXPECT_TRUE(app.Projects()->AddExisting(root).Listed());
  session.Frames(3);

  // «Compilar» desde el gestor abre la raíz.
  EXPECT_TRUE(session.Click("projects.root.0") && session.Click("projects.build"));
  EXPECT_TRUE(app.CurrentRoot().has_value() && app.IsPanelOpen("build") && (app.Build().Busy() || app.Build().State() == BuildState::Succeeded));
  EXPECT_TRUE(WaitBuild(session, 60) && app.Build().State() == BuildState::Succeeded);
  fs::remove(root / "Build" / "CMakeCache.txt"); // el recorrido empieza otra vez sin configurar
  fs::remove(AeEditor::GameExecutable(root));

  const auto slowFlag = root / "Build" / "slow.flag";
  Run(session, Walk{root, root / "Games" / "Source" / "Isla.cpp", 60}, opened, withoutNinja, [&] { RootFixture::Write(slowFlag, ""); },
      [&] { fs::remove(slowFlag); }, "");
  std::printf("simulador: %lld frames mientras compilaba, el mas lento de %.1f ms\n", buildFrames, slowestFrame);
  const AeEditor::BuildRunner &runner = app.Build();

  // Compilar cierra antes el juego abierto.
  EXPECT_TRUE(session.Click("build.play") && WaitFor(session, [&runner] { return runner.GameRunning(); }, 30));
  EXPECT_TRUE(session.Click("build.build") && !runner.GameRunning());
  EXPECT_TRUE(Ends(session, BuildState::Succeeded, 60));

  // La configuración del panel vale para el menú.
  app.SetBuildConfiguration("Release");
  EXPECT_TRUE(session.Click("menu.build") && session.Click("menu.build.build") && Ends(session, BuildState::Succeeded, 60));
  EXPECT_TRUE(HasLine(runner.Output(), "Configuring done") &&
              RootFixture::Read(root / "Build" / "CMakeCache.txt").find("CMAKE_BUILD_TYPE:STRING=Release") != std::string::npos);
  app.SetBuildConfiguration("Debug");

  // Abrir otra raíz cancela lo que corría.
  const fs::path bay = projects / "Bahia";
  EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(bay), "--id", "Bahia", "--profile", "minimal@1"}) == 0);
  EXPECT_TRUE(app.Projects()->AddExisting(bay).Listed());
  EXPECT_TRUE(session.Click("build.play") && WaitFor(session, [&runner] { return runner.GameRunning(); }, 30));
  RootFixture::Write(slowFlag, "");
  EXPECT_TRUE(session.Click("build.test") && runner.Busy() && runner.GameRunning());
  session.Frames(10);
  EXPECT_TRUE(runner.Busy() && runner.GameRunning());
  app.OpenRoot(bay);
  session.Frames(3);
  EXPECT_TRUE(runner.State() == BuildState::Idle && runner.Output().empty() && runner.GameOutput().empty() && runner.Diagnostics().empty());
  EXPECT_TRUE(!runner.GameRunning() && runner.ActiveProcesses() == 0 && !AeEditor::BuildInProgress(root));
  fs::remove(slowFlag);
  EXPECT_TRUE(session.Click("build.play")); // la nueva aún no se compiló
  EXPECT_TRUE(runner.Refusal() == BuildRefusal::NothingToPlay && !runner.GameRunning());

  // Con AE_TEST_REAL_BUILD usa las herramientas reales.
  const char *realBuild = std::getenv("AE_TEST_REAL_BUILD");
  const char *deps = std::getenv("AE_TEST_DEPS_DIR");
  if (realBuild != nullptr && std::string(realBuild) == "1" && deps != nullptr) {
    real = true;
    const fs::path realRoot = projects / "Faro";
    EXPECT_TRUE(RootFixture::Cli({"create", "--root", AeProject::Text::PathToUtf8(realRoot), "--id", "Faro", "--profile", "minimal@1"}) == 0);
    // Dependencias en la ruta de FetchContent.
    const fs::path depsCopy = realRoot / "Build" / "_deps";
    const auto copyDeps = [&] {
      const bool first = depsArguments.empty();
      for (const fs::directory_entry &entry : fs::directory_iterator(AeProject::Text::PathFromUtf8(deps))) {
        const std::string name = AeProject::Text::PathToUtf8(entry.path().filename());
        if (entry.is_directory() && name.ends_with("-src") && !name.starts_with("imgui")) {
          if (const std::size_t skipped = CopySources(entry.path(), depsCopy / name); skipped > 0 && first) {
            std::printf("%s: %zu archivos sin copiar (rutas demasiado largas)\n", name.c_str(), skipped);
          }
          std::string upper = name.substr(0, name.size() - 4);
          std::ranges::transform(upper, upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
          if (first) {
            depsArguments.push_back("-DFETCHCONTENT_SOURCE_DIR_" + upper + "=" + AeProject::Text::PathToUtf8((depsCopy / name).generic_string()));
          }
        }
      }
    };
    copyDeps();
    EXPECT_TRUE(app.Projects()->AddExisting(realRoot).Listed());
    app.OpenRoot(realRoot);
    session.Frames(4);
    // Limpia la compilación y repone las dependencias.
    const auto makeSlow = [&] {
      AeEditor::CleanResult cleaned = AeEditor::CleanBuild(realRoot);
      if (cleaned.outcome != AeEditor::CleanOutcome::Cleaned) {
        std::printf("limpiar: resultado %d (%s)\n", static_cast<int>(cleaned.outcome), cleaned.detail.c_str());
        std::this_thread::sleep_for(std::chrono::seconds(3));
        cleaned = AeEditor::CleanBuild(realRoot);
        std::printf("limpiar, a los 3 s: resultado %d (%s)\n", static_cast<int>(cleaned.outcome), cleaned.detail.c_str());
      }
      EXPECT_TRUE(cleaned.outcome == AeEditor::CleanOutcome::Cleaned && !fs::exists(realRoot / "Build" / "CMakeCache.txt"));
      copyDeps();
    };
    const auto makeFast = [] {};
    const auto started = std::chrono::steady_clock::now();
    slowestFrame = 0.0;
    buildFrames = 0;
    Run(session, Walk{realRoot, realRoot / "Games" / "Source" / "Faro.cpp", 900, false}, opened, withoutNinja, makeSlow, makeFast, "real-");
    std::printf("compilacion real: %lld s en total; %lld frames mientras compilaba, el mas lento de %.1f ms\n",
                static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count()), buildFrames,
                slowestFrame);
  } else {
    std::printf("sin AE_TEST_REAL_BUILD=1 y AE_TEST_DEPS_DIR: solo el simulador\n");
  }
  EXPECT_TRUE(session.Close());
  return TestSupport::Result();
}
