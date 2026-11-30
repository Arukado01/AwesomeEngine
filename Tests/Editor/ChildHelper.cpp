// Proceso hijo de las pruebas de compilación (4C.4 y 4C.7): hace de CMake, de CTest, del juego y del editor de una raíz.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {
  namespace fs = std::filesystem;

  void Line(const std::string &text) {
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
  }

  std::string Utf8(const fs::path &path) {
    const std::u8string text = path.generic_u8string();
    return std::string(text.begin(), text.end());
  }

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void Sleep(int seconds) { std::this_thread::sleep_for(std::chrono::seconds(seconds)); }

  std::string After(const std::vector<std::string> &arguments, const std::string &option) {
    for (std::size_t i = 0; i + 1 < arguments.size(); ++i) {
      if (arguments[i] == option) {
        return arguments[i + 1];
      }
    }
    return {};
  }

  // Valor de una entrada de la caché, con cualquier tipo: NOMBRE:TIPO=valor.
  std::string CacheValue(const fs::path &build, const std::string &name) {
    const std::string cache = Read(build / "CMakeCache.txt");
    for (std::size_t at = cache.find(name + ":"); at != std::string::npos; at = cache.find(name + ":", at + 1)) {
      if (at == 0 || cache[at - 1] == '\n') {
        const std::size_t equals = cache.find('=', at);
        const std::size_t end = cache.find('\n', at);
        return equals == std::string::npos || equals > end ? std::string() : cache.substr(equals + 1, end - equals - 1);
      }
    }
    return {};
  }

  std::string CacheName(const fs::path &build) { return CacheValue(build, "CMAKE_PROJECT_NAME"); }

  // Configurar: una caché con el nombre de la carpeta de la raíz y el motor; AE_BUILD_EDITOR se conserva, como en CMake.
  int Configure(const std::vector<std::string> &arguments) {
    const fs::path root = fs::path(After(arguments, "-S"));
    const fs::path build = fs::path(After(arguments, "-B"));
    std::string engine;
    std::string type;
    std::string editor = CacheValue(build, "AE_BUILD_EDITOR");
    for (const std::string &argument : arguments) {
      if (argument.rfind("-DAE_ENGINE_DIR=", 0) == 0) {
        engine = argument.substr(std::string("-DAE_ENGINE_DIR=").size());
      }
      if (argument.rfind("-DCMAKE_BUILD_TYPE=", 0) == 0) {
        type = argument.substr(std::string("-DCMAKE_BUILD_TYPE=").size());
      }
      if (argument.rfind("-DAE_BUILD_EDITOR=", 0) == 0) {
        editor = argument.substr(std::string("-DAE_BUILD_EDITOR=").size());
      }
    }
    fs::create_directories(build);
    std::ofstream cache(build / "CMakeCache.txt", std::ios::binary);
    cache << "CMAKE_PROJECT_NAME:STATIC=" << Utf8(root.filename()) << "\nCMAKE_BUILD_TYPE:STRING=" << type << "\nAE_ENGINE_DIR:PATH=" << engine << "\n";
    if (!editor.empty()) {
      cache << "AE_BUILD_EDITOR:BOOL=" << editor << "\n";
    }
    Line("-- Configuring done");
    Line("-- Generating done");
    Line("-- Build files have been written to: " + Utf8(build));
    return 0;
  }

  // Como el enlazador: un ejecutable que acaba de cerrarse puede tardar un instante en soltar su archivo.
  bool CopyExecutable(const fs::path &from, const fs::path &to) {
    for (int attempt = 0; attempt < 50; ++attempt) {
      std::error_code ec;
      if (fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec)) {
        return true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
    Line("ld.exe: cannot open output file " + Utf8(to) + ": Permission denied");
    return false;
  }

  // Lo que va detrás de --target, hasta la siguiente opción.
  std::vector<std::string> Targets(const std::vector<std::string> &arguments) {
    std::vector<std::string> targets;
    bool reading = false;
    for (const std::string &argument : arguments) {
      if (argument == "--target") {
        reading = true;
      } else if (argument.rfind("--", 0) == 0) {
        reading = false;
      } else if (reading) {
        targets.push_back(argument);
      }
    }
    return targets;
  }

  // Compilar: «#error» da un error con archivo y línea, slow.flag la alarga y --target elige entre el juego y su editor.
  int Build(const fs::path &build, const fs::path &self, const std::vector<std::string> &targets) {
    const fs::path root = build.parent_path();
    std::string asked;
    for (const std::string &target : targets) {
      asked += " " + target;
    }
    Line("simulator: targets:" + (asked.empty() ? std::string(" all") : asked));
    Line("[1/3] Building CXX object Games/Source/Juego.cpp.obj");
    if (fs::exists(build / "slow.flag")) {
      std::string command = "[1/3] c++.exe -DSFML_STATIC"; // larga como las órdenes de verdad: la salida gana su barra horizontal
      for (int i = 0; i < 12; ++i) {
        command += " -IC:/Juegos/Raiz/Build/_deps/sfml-src/include/carpeta-" + std::to_string(i);
      }
      Line(command);
      for (int i = 0; i < 300; ++i) {
        Line("[1/3] compilando despacio " + std::to_string(i));
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
    }
    int failures = 0;
    for (const fs::directory_entry &entry : fs::recursive_directory_iterator(root / "Games" / "Source")) {
      if (entry.path().extension() != ".cpp") {
        continue;
      }
      std::ifstream in(entry.path());
      std::string text;
      for (int number = 1; std::getline(in, text); ++number) {
        if (text.rfind("#error", 0) == 0) {
          Line(Utf8(fs::absolute(entry.path())) + ":" + std::to_string(number) + ":2: error: " + text);
          ++failures;
        }
      }
    }
    if (failures > 0) {
      Line("ninja: build stopped: subcommand failed.");
      return 1;
    }
    Line("[2/3] Building CXX object Games/Source/Otro.cpp.obj");
    const std::string name = CacheName(build);
    const std::string flag = CacheValue(build, "AE_BUILD_EDITOR");
    const bool editorTarget = flag == "ON" || flag == "1" || flag == "TRUE";
    bool editor = targets.empty() && editorTarget;
    bool game = targets.empty();
    for (const std::string &target : targets) {
      if (target == name + "_editor") {
        if (!editorTarget) {
          Line("ninja: error: unknown target '" + target + "'"); // sin AE_BUILD_EDITOR, ae_add_project no lo crea
          return 1;
        }
        editor = true;
      } else {
        game = true;
      }
    }
    if (game) {
      Line("[3/3] Linking CXX executable " + name + ".exe");
      if (!CopyExecutable(self, build / (name + ".exe"))) {
        return 1;
      }
    }
    if (editor) {
      Line("[3/3] Linking CXX executable Editor/" + name + "_editor.exe");
      fs::create_directories(build / "Editor");
      if (!CopyExecutable(self, build / "Editor" / (name + "_editor.exe"))) {
        return 1;
      }
    }
    return 0;
  }

  // Como <proyecto>_editor.exe: anota cómo lo lanzaron y espera a que la prueba pida reabrir (sale con 75) o cerrar.
  int RootEditor(const fs::path &self, const std::vector<std::string> &arguments) {
    const fs::path folder = self.parent_path();
    std::string line = "cwd=" + Utf8(fs::current_path()) + " args=";
    for (const std::string &argument : arguments) {
      line += " " + argument;
    }
    std::ofstream(folder / "launches.txt", std::ios::binary | std::ios::app) << line << "\n";
    for (int wait = 0; wait < 600; ++wait) {
      std::error_code ec;
      if (fs::remove(folder / "reopen.flag", ec)) {
        return 75; // el código de «Compilar y reabrir» (REOPEN_EXIT_CODE)
      }
      if (fs::remove(folder / "quit.flag", ec)) {
        return 0;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return 0;
  }

  // Una descarga de muestra (4C.5): «corte» deja archivos a medias y falla como git sin red; «lento» los deja y espera.
  int Sample(const std::vector<std::string> &arguments) {
    std::string url;
    std::string destination;
    for (const std::string &argument : arguments) {
      if (argument.rfind("-DAE_SAMPLE_URL=", 0) == 0) {
        url = argument.substr(std::string("-DAE_SAMPLE_URL=").size());
      }
      if (argument.rfind("-DAE_SAMPLE_DESTINATION=", 0) == 0) {
        destination = argument.substr(std::string("-DAE_SAMPLE_DESTINATION=").size());
      }
    }
    const fs::path folder(destination);
    fs::create_directories(folder / "Games" / "Projects");
    std::ofstream(folder / "Games" / "Projects" / "Isla.json", std::ios::binary) << "{\"schemaVersion\": 1, \"id\": \"Is";
    Line("Cloning into '" + destination + "'...");
    if (url.find("lento") != std::string::npos) {
      Sleep(60);
      return 0;
    }
    Line("fatal: the remote end hung up unexpectedly");
    Line("CMake Error at FetchSample.cmake:63 (message):");
    Line("  AE_SAMPLE_ERROR: download: git clone ended with 128");
    Line("");
    return 1;
  }

  // Un nieto: el mismo programa durmiendo. Cancelar debe terminarlo también.
  int Tree(const fs::path &self) {
    std::wstring line = L"\"" + self.wstring() + L"\" sleep";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &info)) {
      return 2;
    }
    Line("child " + std::to_string(GetCurrentProcessId()));
    Line("grandchild " + std::to_string(info.dwProcessId));
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    Sleep(60);
    return 0;
  }
} // namespace

// Modos: print, exit, tree, sleep, cmake, ctest y sample; como <proyecto>.exe, el juego; como <proyecto>_editor.exe, su editor.
int main(int argc, char **argv) {
  wchar_t module[MAX_PATH];
  GetModuleFileNameW(nullptr, module, MAX_PATH);
  const fs::path self(module);
  std::vector<std::string> arguments(argv + 1, argv + argc);
  if (self.stem().wstring().ends_with(L"_editor")) {
    return RootEditor(self, arguments);
  }
  if (self.stem() != "ae_test_child") {
    // El juego compilado: dice desde dónde arranca, como el motor lee Content/ desde ahí, y espera a que lo cierren.
    Line("game cwd=" + Utf8(fs::current_path()));
    Sleep(60);
    return 0;
  }
  const std::string mode = arguments.empty() ? std::string() : arguments.front();
  if (mode == "print" && arguments.size() > 1) {
    const int count = std::stoi(arguments[1]);
    for (int i = 0; i < count; ++i) {
      Line("línea " + std::to_string(i) + " con eñe y acentos: áéíóú");
    }
    return 0;
  }
  if (mode == "exit" && arguments.size() > 1) {
    return std::stoi(arguments[1]);
  }
  if (mode == "tree") {
    return Tree(self);
  }
  if (mode == "sleep") {
    Sleep(60);
    return 0;
  }
  if (mode == "cmake") {
    const std::string build = After(arguments, "--build");
    return build.empty() ? Configure(arguments) : Build(fs::path(build), self, Targets(arguments));
  }
  if (mode == "sample") {
    return Sample(arguments);
  }
  if (mode == "ctest") {
    const std::string folder = After(arguments, "--test-dir");
    Line("Test project " + folder);
    if (fs::exists(fs::path(folder) / "slow.flag")) {
      Sleep(60); // pruebas largas: para cancelarlas a mitad
    }
    Line("100% tests passed, 0 tests failed out of 1");
    return 0;
  }
  Line("modo desconocido: " + mode);
  return 9;
}
