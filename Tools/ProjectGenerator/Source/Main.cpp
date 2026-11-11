#include "ProjectGenerator/Cli.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // evita cabeceras de Windows innecesarias
#endif
#ifndef NOMINMAX
#define NOMINMAX // evita macros min/max que rompen std::min y std::max
#endif
#include <windows.h>
#include <shellapi.h>
#endif

#ifndef AE_PROJECT_CATALOG_DIR
#define AE_PROJECT_CATALOG_DIR "Tools/ProjectGenerator" // CMake fija la ruta absoluta del motor que compila la herramienta
#endif
#ifndef AE_PROJECT_BUILD_OPTIONS
#define AE_PROJECT_BUILD_OPTIONS "" // opciones de CMake del build de la herramienta, separadas por ';'
#endif

namespace {
  // En Windows argv llega en la página de códigos local: se relee la línea de órdenes en UTF-16 y se pasa a UTF-8.
  std::vector<std::string> Arguments(int argc, char **argv) {
    std::vector<std::string> arguments;
#ifdef _WIN32
    (void)argc;
    (void)argv;
    int count = 0;
    LPWSTR *wide = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int i = 1; wide && i < count; ++i) {
      const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
      std::string text(size > 0 ? size - 1 : 0, '\0');
      if (size > 1) {
        WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, text.data(), size, nullptr, nullptr);
      }
      arguments.push_back(text);
    }
    LocalFree(wide);
#else
    for (int i = 1; i < argc; ++i) {
      arguments.emplace_back(argv[i]);
    }
#endif
    return arguments;
  }

  std::vector<std::string> SplitOptions(const std::string &text) {
    std::vector<std::string> options;
    std::size_t start = 0;
    while (start < text.size()) {
      const std::size_t end = std::min(text.find(';', start), text.size());
      if (end > start) {
        options.push_back(text.substr(start, end - start));
      }
      start = end + 1;
    }
    return options;
  }
} // namespace

namespace {
#ifdef _WIN32
  UINT previousCodePage = 0; // página de códigos de la consola antes de pasar a UTF-8; 0 si no se cambió
#endif

  // Solo ante una consola real: redirigida a un archivo o a CMake, la salida ya va en UTF-8 sin tocar nada.
  void UseUtf8Console() {
#ifdef _WIN32
    if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_CHAR) {
      previousCodePage = GetConsoleOutputCP();
      SetConsoleOutputCP(CP_UTF8); // títulos y controles se muestran con sus acentos
    }
#endif
  }

  // La consola se comparte con quien lanzó la herramienta: se le devuelve su página de códigos.
  void RestoreConsole() {
#ifdef _WIN32
    if (previousCodePage != 0) {
      SetConsoleOutputCP(previousCodePage);
    }
#endif
  }
} // namespace

int main(int argc, char **argv) {
  UseUtf8Console();
  const AeProject::CliDefaults defaults{AeProject::Text::PathFromUtf8(AE_PROJECT_CATALOG_DIR),
                                        SplitOptions(AE_PROJECT_BUILD_OPTIONS)};

  // Solo para pruebas: corta el proceso en seco tras el paso indicado, como lo haría un corte de luz o un kill.
  AeProject::StepHook hook;
  if (const char *step = std::getenv("AE_PROJECT_FAIL_AFTER_STEP"); step && *step) {
    const int target = std::atoi(step);
    hook = [target](int current, std::string_view what) {
      if (current == target) {
        std::cerr << "ae-project: simulated interruption after step " << current << " (" << what << ")\n";
        std::cout.flush();
        std::cerr.flush();
        RestoreConsole();
        std::_Exit(99); // sin destructores ni limpieza: el sistema suelta el bloqueo al cerrar el proceso
      }
    };
  }

  const int code = AeProject::RunCli(Arguments(argc, argv), defaults, std::cout, std::cerr, hook);
  RestoreConsole();
  return code;
}
