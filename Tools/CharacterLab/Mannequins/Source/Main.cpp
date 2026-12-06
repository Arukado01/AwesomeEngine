// ae-mannequins: el guion de los maniquíes de prueba del motor (Docs 04 §19, R47 y CH-08). Los monta desde cero en una raíz de trabajo y,
// si se pide, copia su paquete compartido a una carpeta, lo compara con el que ya hay en otra y exporta las hojas de contacto de la revisión.
#include "Mannequins/Mannequins.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>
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

#ifndef AE_MANNEQUINS_CATALOG_DIR
#define AE_MANNEQUINS_CATALOG_DIR "Tools/ProjectGenerator" // CMake fija la ruta absoluta del motor que compila la herramienta
#endif

namespace {
  namespace fs = std::filesystem;

  constexpr int EXIT_DONE = 0;
  constexpr int EXIT_FAILED = 1; // argumentos que no valen, o los maniquíes no se pudieron montar
  constexpr int EXIT_DIFFERENT = 2; // el paquete montado no es el de la carpeta que se compara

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

  int Usage() {
    std::cerr << "usage: ae-mannequins --root <folder> [--package <folder>] [--check <folder>] [--sheets <folder>] [--scale <1-8>] [--catalog <Tools/ProjectGenerator>]\n"
                 "  --root     empty or missing folder where the workshop project, its templates and the shared package are built\n"
                 "  --package  copies the files of the shared package under <folder>/Content\n"
                 "  --check    compares the shared package with the files under <folder>/Content\n"
                 "  --sheets   writes the contact sheets of every action and view, at --scale (4 by default)\n";
    return EXIT_FAILED;
  }
} // namespace

int main(int argc, char **argv) {
  const std::vector<std::string> arguments = Arguments(argc, argv);
  std::map<std::string, std::string> options;
  for (std::size_t i = 0; i < arguments.size(); i += 2) {
    const std::string &name = arguments[i];
    const bool known = name == "--root" || name == "--package" || name == "--check" || name == "--sheets" || name == "--scale" || name == "--catalog";
    if (!known || i + 1 >= arguments.size() || options.contains(name)) {
      return Usage();
    }
    options[name] = arguments[i + 1];
  }
  if (!options.contains("--root")) {
    return Usage();
  }
  const auto folder = [&options](const char *name) { return fs::absolute(AeProject::Text::PathFromUtf8(options.at(name))); };
  const fs::path root = folder("--root");
  const fs::path catalog = options.contains("--catalog") ? folder("--catalog") : AeProject::Text::PathFromUtf8(AE_MANNEQUINS_CATALOG_DIR);
  const int scale = options.contains("--scale") ? std::atoi(options.at("--scale").c_str()) : 4;

  std::vector<std::string> problems;
  std::vector<std::string> notes;
  const bool built = AeMannequins::Build(root, catalog, problems, &notes);
  for (const std::string &note : notes) {
    std::cout << note << "\n";
  }
  if (!built) {
    for (const std::string &problem : problems) {
      std::cerr << "ae-mannequins: " << problem << "\n";
    }
    return EXIT_FAILED;
  }
  const std::map<std::string, std::string> package = AeMannequins::PackageFiles(root);
  std::cout << "built " << AeMannequins::WORKSHOP_CATALOG << "@" << AeMannequins::WORKSHOP_VERSION << " and the shared package " << AeMannequins::PACKAGE << "@"
            << AeMannequins::PACKAGE_VERSION << " (" << package.size() << " files) in " << AeProject::Text::PathToUtf8(root) << "\n";

  try {
    if (options.contains("--package")) {
      const fs::path content = folder("--package") / "Content";
      for (const auto &[path, bytes] : package) {
        AeProject::Files::Write(content / AeProject::Text::PathFromUtf8(path), bytes);
      }
      std::cout << "copied the shared package to " << AeProject::Text::PathToUtf8(content) << "\n";
    }
    if (options.contains("--sheets")) {
      if (!AeMannequins::ExportSheets(root, folder("--sheets"), scale, problems)) {
        for (const std::string &problem : problems) {
          std::cerr << "ae-mannequins: " << problem << "\n";
        }
        return EXIT_FAILED;
      }
      std::cout << "wrote the contact sheets to " << AeProject::Text::PathToUtf8(folder("--sheets")) << "\n";
    }
    if (options.contains("--check")) {
      const fs::path content = folder("--check") / "Content";
      const std::vector<std::string> differences = AeMannequins::Differences(package, AeMannequins::ContentFiles(content));
      for (const std::string &line : differences) {
        std::cerr << "ae-mannequins: " << line << "\n";
      }
      if (!differences.empty()) {
        std::cerr << "ae-mannequins: the shared package is not the one in " << AeProject::Text::PathToUtf8(content) << "\n";
        return EXIT_DIFFERENT;
      }
      std::cout << "the shared package is the one in " << AeProject::Text::PathToUtf8(content) << ", file by file\n";
    }
  } catch (const std::exception &cause) {
    std::cerr << "ae-mannequins: " << cause.what() << "\n";
    return EXIT_FAILED;
  }
  return EXIT_DONE;
}
