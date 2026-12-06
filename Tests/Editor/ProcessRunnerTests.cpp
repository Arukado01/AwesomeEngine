// Ejecutor de compilación sin ventana (ED-05, 4C.4), con ae_test_child haciendo de CMake, CTest y el juego.
#include "ChildProcess.h"
#include "Editor/BuildRunner.h"
#include "Editor/RootActions.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <thread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::BuildAction;
  using AeEditor::BuildRefusal;
  using AeEditor::BuildState;

  const fs::path CHILD = AeProject::Text::PathFromUtf8(AE_TEST_CHILD_EXE);

  void Write(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << bytes;
  }

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  bool Alive(unsigned long id) {
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, id);
    if (process == nullptr) {
      return false;
    }
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return running;
  }

  // El asa de un proceso que vive, para seguirlo cuando muera: Windows puede dar su número a otro proceso en cuanto termina (H-60).
  HANDLE Follow(unsigned long id) { return OpenProcess(SYNCHRONIZE, FALSE, id); }

  // El proceso seguido ya terminó; suelta su asa.
  bool Ended(HANDLE process) {
    if (process == nullptr) {
      return false;
    }
    const bool ended = WaitForSingleObject(process, 0) == WAIT_OBJECT_0;
    CloseHandle(process);
    return ended;
  }

  // Recoge la salida de un proceso hasta que termine (o hasta diez segundos).
  std::string Collect(AeEditor::ChildProcess &process) {
    std::string output;
    for (int wait = 0; wait < 1000 && process.Running(); ++wait) {
      output += process.Drain();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    process.Cancel();
    return output + process.Drain();
  }

  // Lo que haría el editor cada frame, hasta que la compilación termine (o hasta 30 s).
  void Finish(AeEditor::BuildRunner &runner) {
    for (int wait = 0; wait < 3000 && runner.Busy(); ++wait) {
      runner.Update();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
  }

  bool HasLine(const std::vector<std::string> &lines, const std::string &part) {
    return std::ranges::any_of(lines, [&part](const std::string &line) { return line.find(part) != std::string::npos; });
  }

  // El simulador hace de CMake y de CTest; el PATH real sigue teniendo cmake, ninja y el compilador.
  AeEditor::BuildSettings Simulated(const fs::path &engine) {
    AeEditor::BuildSettings settings;
    settings.engine = engine;
    settings.cmake = L"\"" + CHILD.wstring() + L"\" cmake";
    settings.ctest = L"\"" + CHILD.wstring() + L"\" ctest";
    return settings;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_editor_process_runner");

  // 1. Un proceso hijo: toda su salida llega, también las tildes, y su código de salida.
  {
    AeEditor::ChildProcess child;
    EXPECT_TRUE(child.Start(L"\"" + CHILD.wstring() + L"\" print 2000", workspace.Root()));
    const std::string output = Collect(child);
    EXPECT_TRUE(output.find("línea 0 con eñe y acentos: áéíóú") != std::string::npos && output.find("línea 1999 ") != std::string::npos);
    EXPECT_TRUE(child.ExitCode() == 0);
    EXPECT_TRUE(child.Start(L"\"" + CHILD.wstring() + L"\" exit 3", workspace.Root()));
    (void)Collect(child);
    EXPECT_TRUE(child.ExitCode() == 3);
    // Un ejecutable lanzado sin cmd.exe, como el juego: sin argumentos, el simulador dice que no sabe qué hacer.
    EXPECT_TRUE(child.StartProgram(CHILD, workspace.Root()));
    EXPECT_TRUE(Collect(child).find("modo desconocido") != std::string::npos && child.ExitCode() == 9);
  }

  // 2. Cancelar termina el árbol entero: el hijo y el nieto que lanzó.
  {
    AeEditor::ChildProcess child;
    EXPECT_TRUE(child.Start(L"\"" + CHILD.wstring() + L"\" tree", workspace.Root()));
    std::string output;
    for (int wait = 0; wait < 500 && output.find("grandchild ") == std::string::npos; ++wait) {
      output += child.Drain();
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    const auto number = [&output](const std::string &key) {
      const std::size_t at = output.find(key);
      return at == std::string::npos ? 0ul : std::stoul(output.substr(at + key.size()));
    };
    const unsigned long son = number("child "), grandson = number("grandchild ");
    EXPECT_TRUE(son != 0 && grandson != 0 && Alive(son) && Alive(grandson) && child.ActiveProcesses() >= 3);
    const HANDLE sonProcess = Follow(son);
    const HANDLE grandsonProcess = Follow(grandson);
    child.Cancel(); // al volver, ya no queda ninguno: ni un instante después
    const bool sonEnded = Ended(sonProcess);
    const bool grandsonEnded = Ended(grandsonProcess);
    EXPECT_TRUE(sonEnded && grandsonEnded);
    EXPECT_TRUE(child.ActiveProcesses() == 0 && !child.Running());
  }

  // 3. Errores y avisos de GCC, Clang y MSVC, con la ruta resuelta desde la carpeta de compilación, y el avance de Ninja.
  {
    const fs::path build = workspace.Root() / "raiz" / "Build";
    const auto gcc = AeEditor::ParseDiagnostic("C:/Juegos/Raiz/Games/Source/Isla.cpp:12:5: error: 'Player' was not declared in this scope", build);
    EXPECT_TRUE(gcc && gcc->file == fs::path("C:/Juegos/Raiz/Games/Source/Isla.cpp").lexically_normal() && gcc->line == 12 && gcc->column == 5 && gcc->error &&
                gcc->message == "'Player' was not declared in this scope");
    const auto relative = AeEditor::ParseDiagnostic("../Games/Source/Isla.cpp:7: warning: unused variable 'x'", build);
    EXPECT_TRUE(relative && relative->file == (workspace.Root() / "raiz" / "Games" / "Source" / "Isla.cpp").lexically_normal() && relative->line == 7 && !relative->error);
    const auto fatal = AeEditor::ParseDiagnostic("Games/Include/Isla.h:3:10: fatal error: Missing.h: No such file or directory\r", build);
    EXPECT_TRUE(fatal && fatal->error && fatal->line == 3 && fatal->message == "Missing.h: No such file or directory");
    const auto msvc = AeEditor::ParseDiagnostic(R"(C:\Juegos\Raiz\Games\Source\Isla.cpp(42,17): error C2065: 'Player': undeclared identifier)", build);
    EXPECT_TRUE(msvc && msvc->line == 42 && msvc->column == 17 && msvc->error && msvc->message == "'Player': undeclared identifier");
    // Con los colores de GCC activados (-fdiagnostics-color=always) también se reconoce.
    const auto colored = AeEditor::ParseDiagnostic("\x1b[01m\x1b[KC:/Juegos/Raiz/Games/Source/Isla.cpp:12:5:\x1b[m\x1b[K \x1b[01;31m\x1b[Kerror: \x1b[m\x1b[K'Player' was not declared", build);
    EXPECT_TRUE(colored && colored->file == fs::path("C:/Juegos/Raiz/Games/Source/Isla.cpp").lexically_normal() && colored->line == 12 && colored->column == 5 &&
                colored->error && colored->message == "'Player' was not declared");
    for (const char *other : {"C:/x/Isla.cpp:3:1: note: declared here", "In file included from C:/x/Isla.cpp:2:", "ninja: build stopped: subcommand failed.",
                              "[3/240] Building CXX object Isla.cpp.obj", "-- Configuring done"}) {
      EXPECT_FALSE(AeEditor::ParseDiagnostic(other, build).has_value());
    }
    EXPECT_TRUE(AeEditor::ParseProgress("[3/240] Building CXX object Isla.cpp.obj") == std::pair(3, 240));
    EXPECT_FALSE(AeEditor::ParseProgress("[a/240] x").has_value() || AeEditor::ParseProgress("-- Build files").has_value());
  }

  // 4. Herramientas: en una carpeta con cmake y un compilador pero sin ninja, falta justo ninja; en una vacía, las tres.
  {
    const fs::path tools = workspace.Root() / "herramientas";
    Write(tools / "cmake.cmd", "@echo off\n");
    Write(tools / "c++.cmd", "@echo off\n");
    fs::create_directories(workspace.Root() / "vacia");
    EXPECT_TRUE(AeEditor::MissingTools(tools.wstring()) == std::vector<std::string>{"ninja"});
    EXPECT_TRUE(AeEditor::MissingTools((workspace.Root() / "vacia").wstring()) == (std::vector<std::string>{"cmake", "ninja", "c++"}));
  }

  // 5. Compilar sin caché configura antes; jugar arranca el juego en su carpeta de compilación; probar corre CTest.
  const fs::path root = workspace.Root() / "Archipielago";
  Write(root / "Games" / "Source" / "Isla.cpp", "int main() { return 0; }\n");
  const AeEditor::BuildSettings settings = Simulated(workspace.Root() / "motor");
  AeEditor::BuildRunner runner;
  EXPECT_TRUE(runner.Start(root, BuildAction::Build, settings) && runner.Busy() && AeEditor::BuildInProgress(root));
  Finish(runner);
  EXPECT_TRUE(runner.State() == BuildState::Succeeded && runner.ExitCode() == 0 && !AeEditor::BuildInProgress(root));
  EXPECT_TRUE(HasLine(runner.Output(), "-- Configuring done") && HasLine(runner.Output(), "Linking CXX executable Archipielago.exe"));
  EXPECT_TRUE(runner.Progress() == std::pair(3, 3) && runner.Diagnostics().empty());
  EXPECT_TRUE(AeEditor::GameExecutable(root) == root / "Build" / "Archipielago.exe" && fs::exists(root / "Build" / "Archipielago.exe"));
  EXPECT_TRUE(std::ifstream(root / "Build" / "CMakeCache.txt").good());
  EXPECT_TRUE(runner.Start(root, BuildAction::Play, settings));
  for (int wait = 0; wait < 500 && runner.GameOutput().find("game cwd=") == std::string::npos; ++wait) {
    runner.Update();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  const std::string cwd = AeProject::Text::PathToUtf8((root / "Build").generic_string());
  EXPECT_TRUE(runner.GameRunning() && runner.GameOutput().find("game cwd=" + cwd) != std::string::npos); // desde su carpeta de compilación
  runner.StopGame();
  EXPECT_FALSE(runner.GameRunning());
  // Compilar recién lanzado el juego: se cierra y su ejecutable se puede reescribir enseguida.
  for (int round = 0; round < 5; ++round) {
    EXPECT_TRUE(runner.Start(root, BuildAction::Play, settings) && runner.GameRunning());
    EXPECT_TRUE(runner.Start(root, BuildAction::Build, settings) && !runner.GameRunning());
    Finish(runner);
    EXPECT_TRUE(runner.State() == BuildState::Succeeded);
  }
  EXPECT_TRUE(runner.Start(root, BuildAction::Test, settings));
  Finish(runner);
  EXPECT_TRUE(runner.State() == BuildState::Succeeded && HasLine(runner.Output(), "100% tests passed"));
  // Otra configuración que la de la caché: «Compilar» configura antes, con ella; con la misma, ya no.
  AeEditor::BuildSettings release = settings;
  release.configuration = "Release";
  EXPECT_TRUE(runner.Start(root, BuildAction::Build, release));
  Finish(runner);
  EXPECT_TRUE(runner.State() == BuildState::Succeeded && HasLine(runner.Output(), "-- Configuring done"));
  EXPECT_TRUE(Read(root / "Build" / "CMakeCache.txt").find("CMAKE_BUILD_TYPE:STRING=Release\n") != std::string::npos);
  EXPECT_TRUE(runner.Start(root, BuildAction::Build, release));
  Finish(runner);
  EXPECT_TRUE(runner.State() == BuildState::Succeeded && !HasLine(runner.Output(), "-- Configuring done"));
  EXPECT_TRUE(runner.Start(root, BuildAction::Build, settings)); // de vuelta a Debug
  Finish(runner);
  EXPECT_TRUE(runner.State() == BuildState::Succeeded && Read(root / "Build" / "CMakeCache.txt").find("CMAKE_BUILD_TYPE:STRING=Debug\n") != std::string::npos);

  // 6. Un error de compilación llega con su archivo y su línea.
  Write(root / "Games" / "Source" / "Isla.cpp", "int main() {\n  return 0;\n}\n\n#error falta el jugador\n");
  EXPECT_TRUE(runner.Start(root, BuildAction::Build, settings));
  Finish(runner);
  EXPECT_TRUE(runner.State() == BuildState::Failed && runner.ExitCode() == 1 && runner.Diagnostics().size() == 1);
  if (!runner.Diagnostics().empty()) {
    EXPECT_TRUE(runner.Diagnostics()[0].file == (root / "Games" / "Source" / "Isla.cpp").lexically_normal() && runner.Diagnostics()[0].line == 5);
  }
  Write(root / "Games" / "Source" / "Isla.cpp", "int main() { return 0; }\n");

  // 7. Una compilación lenta: la segunda se rechaza (aquí y desde otro editor), las guardas la ven, y cancelarla no deja nada.
  Write(root / "Build" / "slow.flag", "");
  EXPECT_TRUE(runner.Start(root, BuildAction::Build, settings));
  for (int wait = 0; wait < 300 && !HasLine(runner.Output(), "compilando despacio 3"); ++wait) {
    runner.Update();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  EXPECT_FALSE(runner.Start(root, BuildAction::Build, settings));
  EXPECT_TRUE(runner.Refusal() == BuildRefusal::Busy && runner.Busy());
  EXPECT_FALSE(runner.CanPlay() || runner.Start(root, BuildAction::Play, settings)); // el juego no dejaría enlazar su ejecutable
  EXPECT_TRUE(runner.Refusal() == BuildRefusal::Busy && !runner.GameRunning());
  AeEditor::BuildRunner other; // otro editor sobre la misma raíz
  EXPECT_FALSE(other.Start(root, BuildAction::Build, settings));
  EXPECT_TRUE(other.Refusal() == BuildRefusal::Locked);
  AeEditor::DeleteContext context;
  context.registered = {root};
  context.hasRecycleBin = [](const fs::path &) { return true; };
  const AeEditor::DeleteCheck building = AeEditor::CheckDelete(root, context);
  EXPECT_TRUE(std::ranges::any_of(building.problems, [](const AeEditor::GuardProblem &problem) { return problem.guard == AeEditor::Guard::Building; }));
  EXPECT_TRUE(AeEditor::CleanBuild(root).outcome == AeEditor::CleanOutcome::InUse && fs::exists(root / "Build" / "CMakeCache.txt"));
  const unsigned long builder = runner.ProcessId();
  EXPECT_TRUE(Alive(builder) && runner.ActiveProcesses() >= 2);
  const HANDLE builderProcess = Follow(builder);
  runner.Cancel();
  const bool builderEnded = Ended(builderProcess);
  EXPECT_TRUE(runner.State() == BuildState::Cancelled && builderEnded && runner.ActiveProcesses() == 0 && !AeEditor::BuildInProgress(root));
  fs::remove(root / "Build" / "slow.flag");
  EXPECT_TRUE(runner.Start(root, BuildAction::Build, settings)); // la carpeta vuelve a compilar
  Finish(runner);
  EXPECT_TRUE(runner.State() == BuildState::Succeeded);

  // 8. Sin ninja en PATH no se lanza nada y se dice qué falta.
  AeEditor::BuildSettings withoutNinja = settings;
  withoutNinja.path = (workspace.Root() / "herramientas").wstring();
  EXPECT_FALSE(runner.Start(root, BuildAction::Build, withoutNinja));
  EXPECT_TRUE(runner.Refusal() == BuildRefusal::MissingTools && runner.Detail() == "ninja" && runner.State() == BuildState::Succeeded);
  // Jugar sin haber compilado nada tampoco: no hay ejecutable.
  EXPECT_FALSE(runner.Start(workspace.Root() / "SinCompilar", BuildAction::Play, settings));
  EXPECT_TRUE(runner.Refusal() == BuildRefusal::NothingToPlay);
  return TestSupport::Result();
}
