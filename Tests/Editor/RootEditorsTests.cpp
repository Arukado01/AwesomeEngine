// Editores de raíz desde el gestor (ED-08, 4C.7): compilar su editor, abrirlo aparte, traerlo al frente y reabrirlo.
#include "Editor/BuildRunner.h"
#include "Editor/RootEditor.h"
#include "Editor/RootEditors.h"
#include "Platform.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/FileLock.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using AeEditor::LaunchProblem;
  using AeEditor::LaunchState;

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void Write(const fs::path &file, const std::string &text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
  }

  std::vector<std::string> Lines(const fs::path &file) {
    std::vector<std::string> lines;
    std::ifstream in(file, std::ios::binary);
    for (std::string line; std::getline(in, line);) {
      lines.push_back(line);
    }
    return lines;
  }

  bool HasLine(const std::vector<std::string> &lines, const std::string &part) {
    return std::ranges::any_of(lines, [&part](const std::string &line) { return line.find(part) != std::string::npos; });
  }

  // Frames del gestor hasta que se cumpla, con un límite: los procesos van a su ritmo.
  bool WaitFor(AeEditor::RootEditors &editors, const std::function<bool()> &done, int seconds) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!done() && std::chrono::steady_clock::now() < limit) {
      editors.Update();
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    editors.Update();
    return done();
  }

  // Unos frames más, para comprobar que algo no pasa.
  void Settle(AeEditor::RootEditors &editors) {
    for (int frame = 0; frame < 25; ++frame) {
      editors.Update();
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
  }

  // La carpeta de trabajo con la que arrancó el editor simulado, de su línea en launches.txt.
  fs::path LaunchFolder(const std::string &line) {
    const std::size_t start = line.find("cwd=");
    const std::size_t end = line.find(" args=");
    return start == std::string::npos || end == std::string::npos ? fs::path() : AeProject::Text::PathFromUtf8(line.substr(start + 4, end - start - 4));
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // 1. El editor de una raíz lee el proceso de su gestor de la línea de órdenes; lo que no es un número no cuenta.
  {
    const char *good[] = {"editor.exe", "--manager", "4242"};
    const char *none[] = {"editor.exe"};
    const char *bad[] = {"editor.exe", "--manager", "42x"};
    const char *cut[] = {"editor.exe", "--manager"};
    EXPECT_TRUE(AeEditor::ManagerFromArguments(3, good) == 4242);
    EXPECT_TRUE(AeEditor::ManagerFromArguments(1, none) == 0);
    EXPECT_TRUE(AeEditor::ManagerFromArguments(3, bad) == 0);
    EXPECT_TRUE(AeEditor::ManagerFromArguments(2, cut) == 0);
    EXPECT_TRUE(AeEditor::Platform::ProcessRunning(AeEditor::Platform::CurrentProcessId()));
  }

  const TestSupport::TempWorkspace workspace("ae_editor_root_editors");
  const fs::path child = AeProject::Text::PathFromUtf8(AE_TEST_CHILD_EXE);
  const fs::path root = workspace.Root() / "Isla";
  const fs::path editorFolder = root / "Build" / "Editor";
  const fs::path launches = editorFolder / "launches.txt";
  Write(root / "Games" / "Source" / "Isla.cpp", "// el simulador busca errores aquí\n");
  AeEditor::BuildSettings settings;
  settings.cmake = L"\"" + child.wstring() + L"\" cmake";
  settings.engine = workspace.Root() / "motor";
  AeEditor::RootEditors editors;

  // 2. Sin caché: configura con AE_BUILD_EDITOR, compila solo <proyecto>_editor y lo abre desde su carpeta, con el gestor.
  EXPECT_TRUE(editors.Open(root, settings));
  EXPECT_TRUE(editors.State() == LaunchState::Building && !editors.Reopening());
  EXPECT_TRUE(WaitFor(editors, [&editors] { return editors.State() != LaunchState::Building; }, 60));
  EXPECT_TRUE(editors.State() == LaunchState::Launched);
  EXPECT_TRUE(Read(root / "Build" / "CMakeCache.txt").find("AE_BUILD_EDITOR:BOOL=ON") != std::string::npos);
  EXPECT_TRUE(HasLine(editors.Build().Output(), "simulator: targets: Isla_editor"));
  EXPECT_FALSE(fs::exists(root / "Build" / "Isla.exe")); // el juego no se compiló: solo el editor
  EXPECT_TRUE(WaitFor(editors, [&launches] { return Lines(launches).size() == 1; }, 30));
  const std::vector<std::string> first = Lines(launches);
  EXPECT_TRUE(!first.empty() && first[0].find("--manager " + std::to_string(AeEditor::Platform::CurrentProcessId())) != std::string::npos);
  std::error_code ec;
  EXPECT_TRUE(!first.empty() && fs::equivalent(LaunchFolder(first[0]), editorFolder, ec));
  EXPECT_TRUE(editors.IsOpen(root) && editors.AnyOpen() && editors.ProcessId(root) != 0);

  // 3. Abrirla otra vez no compila ni lanza otro: un editor por raíz, el que ya está pasa al frente.
  EXPECT_TRUE(editors.Open(root, settings));
  EXPECT_TRUE(!editors.Busy() && editors.State() == LaunchState::Launched);
  Settle(editors);
  EXPECT_TRUE(Lines(launches).size() == 1);

  // 4. «Compilar y reabrir»: sale con el código acordado y el gestor compila su editor y lo vuelve a abrir.
  Write(editorFolder / "reopen.flag", "");
  // Con el simulador, compilar y reabrir caben en un solo Update: se espera el aviso, que no se pierde, y no el estado.
  bool reopenStarted = false;
  const auto started = [&editors, &reopenStarted] {
    reopenStarted = reopenStarted || editors.TakeReopenStarted();
    return reopenStarted;
  };
  EXPECT_TRUE(WaitFor(editors, started, 30));
  EXPECT_FALSE(editors.TakeReopenStarted()); // un aviso por reapertura
  EXPECT_TRUE(editors.Reopening());
  EXPECT_TRUE(WaitFor(editors, [&] { return Lines(launches).size() == 2 && editors.State() == LaunchState::Launched; }, 60));
  EXPECT_TRUE(editors.IsOpen(root));

  // 5. Cerrarlo como siempre no lo reabre.
  Write(editorFolder / "quit.flag", "");
  EXPECT_TRUE(WaitFor(editors, [&editors] { return !editors.AnyOpen(); }, 30));
  Settle(editors);
  EXPECT_TRUE(!editors.Busy() && Lines(launches).size() == 2);

  // 6. Con un error de compilación no se abre nada y la salida dice el archivo y la línea.
  Write(root / "Games" / "Source" / "Isla.cpp", "#error roto a propósito\n");
  EXPECT_TRUE(editors.Open(root, settings));
  EXPECT_TRUE(WaitFor(editors, [&editors] { return !editors.Busy(); }, 60));
  EXPECT_TRUE(editors.State() == LaunchState::Failed && editors.Problem() == LaunchProblem::BuildFailed);
  EXPECT_TRUE(!editors.Build().Diagnostics().empty() && editors.Build().Diagnostics().front().file.filename() == "Isla.cpp");
  Settle(editors);
  EXPECT_TRUE(Lines(launches).size() == 2 && !editors.AnyOpen());
  editors.Dismiss();
  EXPECT_TRUE(editors.State() == LaunchState::Idle);

  // 7. Cancelar a mitad no deja procesos ni abre nada.
  Write(root / "Games" / "Source" / "Isla.cpp", "// arreglado\n");
  Write(root / "Build" / "slow.flag", "");
  EXPECT_TRUE(editors.Open(root, settings));
  EXPECT_TRUE(WaitFor(editors, [&editors] { return editors.Build().Output().size() > 3; }, 30));
  editors.Cancel();
  EXPECT_TRUE(editors.State() == LaunchState::Cancelled && !editors.Busy() && editors.Build().ActiveProcesses() == 0);
  fs::remove(root / "Build" / "slow.flag", ec);
  Settle(editors);
  EXPECT_TRUE(Lines(launches).size() == 2);

  // 8. Con la carpeta de compilación ocupada por otro editor no empieza, y dice por qué.
  {
    const FileLock other(AeEditor::BuildLockPath(root));
    EXPECT_TRUE(other.Held());
    EXPECT_FALSE(editors.Open(root, settings));
    EXPECT_TRUE(editors.State() == LaunchState::Failed && editors.Problem() == LaunchProblem::NotStarted);
    EXPECT_TRUE(editors.Build().Refusal() == AeEditor::BuildRefusal::Locked);
  }

  // 9. Una raíz configurada solo para jugar (sin AE_BUILD_EDITOR) se vuelve a configurar con él antes de compilar su editor.
  const fs::path port = workspace.Root() / "Puerto";
  Write(port / "Games" / "Source" / "Puerto.cpp", "// otra raíz\n");
  Write(port / "Build" / "CMakeCache.txt", "CMAKE_PROJECT_NAME:STATIC=Puerto\nCMAKE_BUILD_TYPE:STRING=Debug\nAE_ENGINE_DIR:PATH=motor\n");
  EXPECT_TRUE(editors.Open(port, settings));
  EXPECT_TRUE(WaitFor(editors, [&editors] { return !editors.Busy(); }, 60));
  EXPECT_TRUE(editors.State() == LaunchState::Launched);
  EXPECT_TRUE(HasLine(editors.Build().Output(), "-- Configuring done") && HasLine(editors.Build().Output(), "simulator: targets: Puerto_editor"));
  EXPECT_TRUE(WaitFor(editors, [&port] { return Lines(port / "Build" / "Editor" / "launches.txt").size() == 1; }, 30));
  Write(port / "Build" / "Editor" / "quit.flag", "");
  EXPECT_TRUE(WaitFor(editors, [&editors] { return !editors.AnyOpen(); }, 30));

  return TestSupport::Result();
}
