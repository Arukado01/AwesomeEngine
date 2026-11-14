// Proceso hijo de las pruebas de compilación (4C.4): hace de CMake, de CTest y del juego sin compilar nada.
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

  std::string CacheName(const fs::path &build) {
    const std::string cache = Read(build / "CMakeCache.txt");
    const std::string key = "CMAKE_PROJECT_NAME:STATIC=";
    const std::size_t at = cache.find(key);
    return at == std::string::npos ? std::string() : cache.substr(at + key.size(), cache.find('\n', at) - at - key.size());
  }

  // Configurar: deja una caché con el nombre del proyecto (el de la carpeta de la raíz) y el motor pedido.
  int Configure(const std::vector<std::string> &arguments) {
    const fs::path root = fs::path(After(arguments, "-S"));
    const fs::path build = fs::path(After(arguments, "-B"));
    std::string engine;
    std::string type;
    for (const std::string &argument : arguments) {
      if (argument.rfind("-DAE_ENGINE_DIR=", 0) == 0) {
        engine = argument.substr(std::string("-DAE_ENGINE_DIR=").size());
      }
      if (argument.rfind("-DCMAKE_BUILD_TYPE=", 0) == 0) {
        type = argument.substr(std::string("-DCMAKE_BUILD_TYPE=").size());
      }
    }
    fs::create_directories(build);
    std::ofstream(build / "CMakeCache.txt", std::ios::binary) << "CMAKE_PROJECT_NAME:STATIC=" << Utf8(root.filename()) << "\nCMAKE_BUILD_TYPE:STRING=" << type
                                                              << "\nAE_ENGINE_DIR:PATH=" << engine << "\n";
    Line("-- Configuring done");
    Line("-- Generating done");
    Line("-- Build files have been written to: " + Utf8(build));
    return 0;
  }

  // Compilar: cada fuente con «#error» da un error con archivo y línea; con slow.flag tarda (para cancelar a mitad).
  int Build(const fs::path &build, const fs::path &self) {
    const fs::path root = build.parent_path();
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
    Line("[3/3] Linking CXX executable " + name + ".exe");
    fs::copy_file(self, build / (name + ".exe"), fs::copy_options::overwrite_existing);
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

// Modos: print <n>, exit <código>, tree, sleep, cmake (configurar o --build), ctest y sample; como <proyecto>.exe, el juego.
int main(int argc, char **argv) {
  wchar_t module[MAX_PATH];
  GetModuleFileNameW(nullptr, module, MAX_PATH);
  const fs::path self(module);
  std::vector<std::string> arguments(argv + 1, argv + argc);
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
    return build.empty() ? Configure(arguments) : Build(fs::path(build), self);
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
