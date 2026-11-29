#pragma once

#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Publisher.h"
#include "ProjectGenerator/Sha256.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"
#include "TestSupport.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#ifndef AE_PROJECT_CATALOG_DIR
#error "AE_PROJECT_CATALOG_DIR debe apuntar a Tools/ProjectGenerator"
#endif

// Utilidades compartidas por las pruebas del generador: fixtures de catálogo, huellas y diagnósticos.
namespace GeneratorSupport {
  namespace fs = std::filesystem;

  inline const fs::path CATALOG = AeProject::Text::PathFromUtf8(AE_PROJECT_CATALOG_DIR); // catálogo publicado del motor

  // Excepción que las pruebas lanzan desde el gancho de pasos para simular un corte.
  struct Interrupted {};

  inline AeProject::StepHook InterruptAfter(int target) {
    return [target](int step, std::string_view) {
      if (step == target) {
        throw Interrupted{};
      }
    };
  }

  inline void WriteText(const fs::path &path, std::string_view text) { AeProject::Files::Write(path, text); }
  inline std::string ReadText(const fs::path &path) { return AeProject::Files::Read(path).value_or(""); }
  inline void AppendText(const fs::path &path, std::string_view text) { WriteText(path, ReadText(path) + std::string(text)); }

  // Huella de cada archivo bajo root, por ruta relativa: comparar dos mapas compara byte a byte.
  inline std::map<std::string, std::string> Snapshot(const fs::path &root) {
    std::map<std::string, std::string> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
      if (it->is_regular_file()) {
        files[AeProject::Text::PathToUtf8(it->path().lexically_relative(root))] = AeProject::Sha256Hex(ReadText(it->path()));
      }
    }
    return files;
  }

  // Ejecuta una acción y devuelve los problemas del Failure que lance (vacío si no lanza).
  inline std::vector<AeProject::Problem> ProblemsOf(const std::function<void()> &action,
                                                    AeProject::FailureKind *kind = nullptr) {
    try {
      action();
    } catch (const AeProject::Failure &failure) {
      if (kind) {
        *kind = failure.Kind();
      }
      return failure.Problems();
    }
    return {};
  }

  // Algún problema contiene todos los fragmentos en su texto completo (archivo, campo y causa).
  inline bool HasProblem(const std::vector<AeProject::Problem> &problems, std::initializer_list<std::string_view> parts) {
    for (const AeProject::Problem &problem : problems) {
      const std::string text = AeProject::Format(problem);
      bool all = true;
      for (const std::string_view part : parts) {
        all = all && text.find(part) != std::string::npos;
      }
      if (all) {
        return true;
      }
    }
    for (const AeProject::Problem &problem : problems) {
      std::fprintf(stderr, "  diagnóstico: %s\n", AeProject::Format(problem).c_str()); // ayuda a ver qué se obtuvo
    }
    return false;
  }

  // Ficha de módulo de prueba con valores neutros.
  inline std::string ModuleJson(const std::string &id, const std::string &status = "available",
                            const std::vector<std::string> &requires_ = {}, const std::vector<std::string> &conflicts = {},
                            const std::vector<std::string> &options = {}, const std::string &binding = "Scene") {
    nlohmann::json json = {{"id", id},
                           {"version", 1},
                           {"status", status},
                           {"phase", status == "planned" ? "9" : ""},
                           {"requires", requires_},
                           {"conflicts", conflicts},
                           {"buildOptions", options},
                           {"binding", binding},
                           {"summary", "fixture"},
                           {"example", "fixture"},
                           {"acceptanceTest", "fixture"}};
    return json.dump(2);
  }

  inline std::string ProfileJson(const std::string &id, int version, const std::vector<std::string> &required,
                             const std::vector<std::string> &defaults = {}, const std::vector<std::string> &optional = {},
                             const std::string &status = "available", const std::string &plate = "scene-basic@1") {
    nlohmann::json json = {{"id", id},
                           {"version", version},
                           {"status", status},
                           {"phase", status == "planned" ? "9" : ""},
                           {"context", "fixture"},
                           {"template", plate},
                           {"required", required},
                           {"defaults", defaults},
                           {"optional", optional},
                           {"summary", "fixture"},
                           {"example", "fixture"},
                           {"acceptanceTest", "fixture"}};
    return json.dump(2);
  }

  // Catálogo de prueba: catalog.json propio y la plantilla publicada; módulos y perfiles los pone cada prueba.
  inline fs::path FixtureCatalog(const fs::path &root, const std::map<std::string, std::string> &modules,
                                 const std::map<std::string, std::string> &profiles) {
    WriteText(root / "Catalog" / "catalog.json",
              R"({"catalogVersion": 1, "summary": "fixture", "buildOptions": ["AE_ENABLE_LAN"], "legacyScenes": ["Bounce"], "reservedIds": ["Menu", "Scene"]})");
    for (const auto &[name, text] : modules) {
      WriteText(root / "Catalog" / "Modules" / (name + ".json"), text);
    }
    for (const auto &[name, text] : profiles) {
      WriteText(root / "Catalog" / "Profiles" / (name + ".json"), text);
    }
    fs::copy(CATALOG / "Templates", root / "Templates", fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    return root;
  }

  // Copia completa del catálogo publicado, para variar una sola ficha.
  inline fs::path CopyCatalog(const fs::path &root) {
    fs::create_directories(root);
    fs::copy(CATALOG / "Catalog", root / "Catalog", fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    fs::copy(CATALOG / "Templates", root / "Templates", fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    return root;
  }

  // Descriptor del ejemplo de 05 §4.
  inline AeProject::Descriptor IslaDescriptor(const AeProject::Catalog &catalog) {
    AeProject::Descriptor descriptor;
    descriptor.catalogVersion = catalog.catalogVersion;
    descriptor.id = "IslaDemo";
    descriptor.profile = "minimal@1";
    descriptor.enable = {"save-json"};
    descriptor.parts = {"Rules"};
    descriptor.menu = {true, "Isla de prueba", "Abre la pausa para volver al men\xC3\xBA"};
    descriptor.file = AeProject::DescriptorPath(descriptor.id);
    return descriptor;
  }

  inline AeProject::CreateRequest IslaRequest(const fs::path &root, const AeProject::Catalog &catalog) {
    return {root, IslaDescriptor(catalog), AeProject::Options{{"AE_ENABLE_LAN", false}}};
  }

  // Bytes exactos del ejemplo de 05 §4: create debe publicar justo este descriptor.
  inline const std::string ISLA_DESCRIPTOR = "{\n"
                                             "  \"schemaVersion\": 1,\n"
                                             "  \"catalogVersion\": 1,\n"
                                             "  \"id\": \"IslaDemo\",\n"
                                             "  \"profile\": \"minimal@1\",\n"
                                             "  \"enable\": [\"save-json\"],\n"
                                             "  \"disable\": [],\n"
                                             "  \"parts\": [\"Rules\"],\n"
                                             "  \"menu\": {\n"
                                             "    \"visible\": true,\n"
                                             "    \"title\": \"Isla de prueba\",\n"
                                             "    \"controls\": \"Abre la pausa para volver al men\xC3\xBA\"\n"
                                             "  }\n"
                                             "}\n";
} // namespace GeneratorSupport
