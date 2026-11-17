// Muestras con ventana (ED-06, 4C.5): tarjeta, pestaña, descargar, compilar, jugar y quitar; con red, las demos de verdad.
#include "EditorSession.h"
#include "Editor/BuildRunner.h"
#include "Editor/Panels/BuildPanel.h"
#include "Editor/Panels/ConsolePanel.h"
#include "Editor/Panels/RootPanels.h"
#include "Editor/Samples.h"
#include "RecycleBin.h"
#include "SampleFixture.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <set>

namespace {
  using namespace EditorTest;
  using AeEditor::SampleState;

  bool WaitFor(Session &session, const std::function<bool()> &done, int seconds) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!done() && std::chrono::steady_clock::now() < limit) {
      session.Frames(10);
    }
    return done();
  }

  // Los archivos que hay bajo una carpeta, con su ruta relativa: las carpetas vacías no cuentan.
  std::set<std::string> Files(const fs::path &folder) {
    std::set<std::string> names;
    std::error_code ec;
    for (fs::recursive_directory_iterator entry(folder, ec); !ec && entry != fs::recursive_directory_iterator(); entry.increment(ec)) {
      if (entry->is_regular_file()) {
        names.insert(AeProject::Text::PathToUtf8(entry->path().lexically_relative(folder).generic_string()));
      }
    }
    return names;
  }

  // Las fuentes de las dependencias, donde FetchContent las pondría (H-01); devuelve las opciones de CMake que las usan.
  std::vector<std::string> CopyDeps(const fs::path &deps, const fs::path &buildDeps) {
    std::vector<std::string> arguments;
    std::error_code ec;
    for (const fs::directory_entry &entry : fs::directory_iterator(deps, ec)) {
      const std::string name = AeProject::Text::PathToUtf8(entry.path().filename());
      if (!entry.is_directory() || !name.ends_with("-src") || name.starts_with("imgui")) {
        continue;
      }
      for (fs::recursive_directory_iterator file(entry.path(), ec); !ec && file != fs::recursive_directory_iterator(); file.increment(ec)) {
        const fs::path target = buildDeps / name / file->path().lexically_relative(entry.path());
        std::error_code copy;
        if (file->is_directory(copy)) {
          fs::create_directories(target, copy);
        } else {
          fs::create_directories(target.parent_path(), copy);
          fs::copy_file(file->path(), target, fs::copy_options::overwrite_existing, copy); // lo que pase de 260 caracteres no se compila
        }
      }
      std::string upper = name.substr(0, name.size() - 4);
      std::ranges::transform(upper, upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
      arguments.push_back("-DFETCHCONTENT_SOURCE_DIR_" + upper + "=" + AeProject::Text::PathToUtf8((buildDeps / name).generic_string()));
    }
    return arguments;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // una comprobación interna fallida termina la prueba sin abrir un diálogo
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

  const TestSupport::TempWorkspace workspace("ae_editor_samples_ui");
  const fs::path base = workspace.Root();
  const fs::path home = base / "editor-home";
  const fs::path projects = base / "Proyectos";
  // La carpeta de proyectos ya está elegida: nada de lo que haga la prueba puede ir a los Documentos del usuario.
  RootFixture::Write(home / "preferences.json", "{\"schemaVersion\": 1, \"projectsFolder\": \"" + AeProject::Text::PathToUtf8(projects.generic_string()) + "\"}");
  const SampleFixture::Remote remote = SampleFixture::Publish(base / "remoto");
  EXPECT_TRUE(!remote.url.empty() && remote.commit.size() == 40);
  const fs::path manifest = base / "samples.json";
  RootFixture::Write(manifest, SampleFixture::Manifest("demos", SampleFixture::GitSource(remote.url, remote.commit)));

  const fs::path child = AeProject::Text::PathFromUtf8(AE_TEST_CHILD_EXE);
  const char *captureFolder = std::getenv("AE_EDITOR_TEST_CAPTURES");
  std::vector<std::string> depsArguments;
  bool real = false;
  SessionOptions options;
  options.home = home;
  options.captures = captureFolder != nullptr ? fs::path(captureFolder) : fs::path();
  options.showProjects = true;
  options.samplesManifest = manifest;
  options.openFile = [](const fs::path &, int) { return true; };
  options.adjustBuild = [&](AeEditor::BuildSettings &settings) {
    if (real) {
      settings.configureArguments = depsArguments; // las dependencias, sin red
    } else {
      settings.cmake = L"\"" + child.wstring() + L"\" cmake";
      settings.ctest = L"\"" + child.wstring() + L"\" ctest";
    }
  };
  options.panels = [](AeEditor::EditorApp &app) {
    app.AddPanel(std::make_unique<AeEditor::ConsolePanel>(app.Console()));
    app.AddPanel(std::make_unique<AeEditor::ExplorerPanel>(app));
    app.AddPanel(std::make_unique<AeEditor::ContentPanel>(app));
    app.AddPanel(std::make_unique<AeEditor::DetailsPanel>(app));
    app.AddPanel(std::make_unique<AeEditor::BuildPanel>(app));
  };
  const bool own = AeEditor::Viewports::Supported(); // con varias ventanas, el gestor es una ventana propia

  // 1. Primer arranque: la tarjeta de las demos. «Ahora no» no lanza nada, no abre nada y no escribe nada.
  const std::string preferences = RootFixture::Read(home / "preferences.json");
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    session.Frames(3);
    EXPECT_TRUE(app.Probe().Find("samples.offer").has_value() && app.Probe().Find("samples.offer.download").has_value());
    if (own) {
      session.CapturePanel(session.Projects(), "01-tarjeta-de-las-demos");
    } else {
      session.Capture("01-tarjeta-de-las-demos");
    }
    EXPECT_TRUE(session.Click("samples.offer.later"));
    session.Frames(3);
    EXPECT_TRUE(!app.Probe().Find("samples.offer").has_value() && app.Samples().Launches() == 0 && app.Samples().State() == SampleState::Idle);
    EXPECT_TRUE(RootFixture::Read(home / "preferences.json") == preferences && !fs::exists(projects));
    EXPECT_TRUE(session.Close());
  }
  // Al cerrar, el editor solo guardó su sesión: ni la preferencia cambió ni hay nada de las muestras.
  const std::set<std::string> left = Files(home);
  EXPECT_TRUE(left == (std::set<std::string>{"preferences.json", "session.json"}));
  for (const std::string &file : left) {
    std::printf("en la carpeta del editor tras «Ahora no»: %s\n", file.c_str());
  }
  EXPECT_TRUE(RootFixture::Read(home / "preferences.json") == preferences && !fs::exists(projects));

  // 2. Otra sesión: pregunta otra vez. Con «No volver a preguntar», la preferencia lo guarda.
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    session.Frames(3);
    EXPECT_TRUE(app.Probe().Find("samples.offer").has_value());
    EXPECT_TRUE(session.Click("samples.offer.never") && session.Click("samples.offer.later"));
    session.Frames(3);
    const nlohmann::json saved = nlohmann::json::parse(RootFixture::Read(home / "preferences.json"), nullptr, false);
    EXPECT_TRUE(saved.is_object() && saved.value("samplesPrompt", true) == false && app.Samples().Launches() == 0 && !fs::exists(projects));
    EXPECT_TRUE(session.Close());
  }

  // 3. Tercera: sin tarjeta. La pestaña Muestras sigue: se descarga, se comprueba y queda en Recientes como muestra.
  const fs::path destination = projects / "Samples" / "demos";
  {
    Session session(options);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    session.Frames(3);
    EXPECT_FALSE(app.Probe().Find("samples.offer").has_value());
    EXPECT_TRUE(session.Click("projects.tab.samples") && app.Probe().Find("samples.download.demos").has_value());
    EXPECT_TRUE(session.Click("samples.download.demos") && app.Samples().Busy());
    EXPECT_TRUE(WaitFor(session, [&app] { return !app.Samples().Busy(); }, 120));
    EXPECT_TRUE(app.Samples().State() == SampleState::Installed && fs::exists(destination / "Games" / "Projects" / "Isla.json"));
    const AeEditor::ManagedRoot *listed = app.Projects()->Find(destination);
    EXPECT_TRUE(listed != nullptr && listed->entry.sample);
    session.Frames(3);
    EXPECT_TRUE(app.Probe().Find("samples.open.demos").has_value() && app.Probe().Find("samples.status.demos").has_value());
    if (own) {
      session.CapturePanel(session.Projects(), "02-muestra-instalada");
    } else {
      session.Capture("02-muestra-instalada");
    }

    // 4. La muestra es una raíz como las demás: «Abrir» abre su editor aparte, y con «Compilar» del gestor se compila y se juega.
    EXPECT_TRUE(session.Click("samples.open.demos"));
    EXPECT_TRUE(WaitFor(session, [&app] { return app.Editors().State() != AeEditor::LaunchState::Building; }, 60));
    EXPECT_TRUE(app.Editors().State() == AeEditor::LaunchState::Launched && app.Editors().IsOpen(destination));
    RootFixture::Write(destination / "Build" / "Editor" / "quit.flag", ""); // el editor simulado se cierra como lo haría el usuario
    EXPECT_TRUE(WaitFor(session, [&app] { return !app.Editors().AnyOpen(); }, 30));
    EXPECT_TRUE(session.Click("projects.tab.recent") && session.Click("projects.root.0") && session.Click("projects.build"));
    EXPECT_TRUE(app.CurrentRoot() && AeEditor::SameRoot(app.CurrentRoot()->path, destination));
    EXPECT_TRUE(WaitFor(session, [&app] { return !app.Build().Busy(); }, 60) && app.Build().State() == AeEditor::BuildState::Succeeded);
    EXPECT_TRUE(session.Click("build.play"));
    const std::string cwd = "game cwd=" + AeProject::Text::PathToUtf8((destination / "Build").generic_string());
    EXPECT_TRUE(WaitFor(session, [&] { return app.Build().GameOutput().find(cwd) != std::string::npos; }, 30));
    EXPECT_TRUE(session.Click("build.stop_game"));

    // 5. Quitar la muestra es «Eliminar del disco»: con la raíz cerrada, las guardas la dejan y pide su nombre.
    EXPECT_TRUE(session.Click("menu.file") && session.Click("menu.file.projects") && session.Click("projects.open_empty"));
    EXPECT_FALSE(app.CurrentRoot().has_value());
    EXPECT_TRUE(session.Click("menu.file") && session.Click("menu.file.projects") && session.Click("projects.tab.samples"));
    EXPECT_TRUE(session.Click("samples.remove.demos"));
    session.Frames(6); // una ventana emergente de tamaño automático tarda un par de frames en verse
    EXPECT_TRUE(app.Probe().Find("delete.name").has_value() && !app.Probe().Find("delete.problem").has_value());
    if (own) {
      session.CapturePanel(AeEditor::DockLayout::Describe("###AeDeleteRoot"), "03-quitar-la-muestra"); // la confirmación tiene su ventana
    } else {
      session.Capture("03-quitar-la-muestra");
    }
    const char *recycle = std::getenv("AE_TEST_RECYCLE_BIN");
    if (recycle != nullptr && std::string(recycle) == "1") {
      // A la papelera de Windows entera, fuera de la lista; se devuelve desde la papelera para no dejar nada en ella.
      const auto before = RootFixture::Snapshot(destination);
      EXPECT_TRUE(session.Click("delete.name"));
      session.Type(L"demos", own ? session.WindowOf(session.Projects()) : session.Window());
      EXPECT_TRUE(session.Click("delete.confirm"));
      EXPECT_TRUE(!fs::exists(destination) && app.Projects()->Find(destination) == nullptr);
      EXPECT_TRUE(RecycleBin::Restore(destination) && RootFixture::Snapshot(destination) == before);
    } else {
      std::printf("sin AE_TEST_RECYCLE_BIN=1: no se usa la papelera de Windows\n");
      EXPECT_TRUE(session.Click("delete.cancel") && fs::exists(destination));
    }
    EXPECT_TRUE(session.Close());
  }

  // 6. Con AE_TEST_NETWORK=1, AE_TEST_REAL_BUILD=1 y AE_TEST_DEPS_DIR: las demos de verdad, desde la tarjeta hasta el menú.
  const char *network = std::getenv("AE_TEST_NETWORK");
  const char *realBuild = std::getenv("AE_TEST_REAL_BUILD");
  const char *deps = std::getenv("AE_TEST_DEPS_DIR");
  if (network != nullptr && std::string(network) == "1" && realBuild != nullptr && std::string(realBuild) == "1" && deps != nullptr) {
    real = true;
    const fs::path homeOnline = base / "editor-home-red";
    const fs::path online = base / "Proyectos-red";
    RootFixture::Write(homeOnline / "preferences.json", "{\"schemaVersion\": 1, \"projectsFolder\": \"" + AeProject::Text::PathToUtf8(online.generic_string()) + "\"}");
    SessionOptions onlineOptions = options;
    onlineOptions.home = homeOnline;
    onlineOptions.samplesManifest.clear(); // el manifiesto fijado del motor
    Session session(onlineOptions);
    EXPECT_TRUE(session.Start());
    AeEditor::EditorApp &app = session.App();
    session.Frames(3);
    const auto started = std::chrono::steady_clock::now();
    EXPECT_TRUE(session.Click("samples.offer.download") && app.Samples().Busy());
    EXPECT_TRUE(WaitFor(session, [&app] { return !app.Samples().Busy(); }, 900));
    const auto downloaded = std::chrono::steady_clock::now();
    const fs::path demos = online / "Samples" / "demos";
    EXPECT_TRUE(app.Samples().State() == SampleState::Installed);
    EXPECT_TRUE(RootFixture::Read(demos / ".git" / "HEAD").starts_with("e1371e5081fd950fe493603b5a2a8fb26296c05f"));
    session.Frames(3);
    depsArguments = CopyDeps(AeProject::Text::PathFromUtf8(deps), demos / "Build" / "_deps");
    // «Compilar» del gestor: la abre en su ventana y compila el juego; el editor de las demos se prueba en ED-08 con su copia QA.
    EXPECT_TRUE(session.Click("projects.tab.recent") && session.Click("projects.root.0") && session.Click("projects.build"));
    EXPECT_TRUE(app.CurrentRoot().has_value());
    EXPECT_TRUE(WaitFor(session, [&app] { return !app.Build().Busy(); }, 1800) && app.Build().State() == AeEditor::BuildState::Succeeded);
    const auto built = std::chrono::steady_clock::now();
    // El menú de las demos: diez escenas (Menu y nueve juegos) y ocho botones (Bounce no va en el menú).
    EXPECT_TRUE(session.Click("build.play"));
    EXPECT_TRUE(WaitFor(session, [&app] { return app.Build().GameOutput().find("menu entries:") != std::string::npos; }, 60));
    const std::string &game = app.Build().GameOutput();
    const std::size_t line = game.find("Scenes registered:");
    std::string registered = line == std::string::npos ? std::string() : game.substr(line, game.find('\n', line) - line);
    while (!registered.empty() && (registered.back() == '\r' || registered.back() == ' ')) {
      registered.pop_back();
    }
    std::printf("demos reales: %s\n", registered.c_str());
    EXPECT_TRUE(registered.starts_with("Scenes registered: 10 ") && registered.ends_with("menu entries: 8"));
    EXPECT_TRUE(session.Click("build.stop_game"));
    std::printf("demos reales: descarga %lld s, compilación %lld s\n",
                static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(downloaded - started).count()),
                static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(built - downloaded).count()));
    EXPECT_TRUE(session.Close());
  } else {
    std::printf("sin AE_TEST_NETWORK=1, AE_TEST_REAL_BUILD=1 y AE_TEST_DEPS_DIR: solo el remoto local y el simulador\n");
  }

  SampleFixture::Clean(base);
  return TestSupport::Result();
}
