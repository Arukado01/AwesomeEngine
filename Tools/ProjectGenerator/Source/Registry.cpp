#include "ProjectGenerator/Registry.h"

#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <set>

namespace AeProject {
  namespace {
    // Los derivados son solo ASCII: compilan igual con cualquier página de códigos del compilador.
    constexpr std::string_view BANNER =
        "// Generado por ae-project registry a partir de Games/Projects/*.json: no editar, se rehace en cada build.\n";

    void Notify(const StepHook &hook, int step, std::string_view what) {
      if (hook) {
        hook(step, what);
      }
    }

    std::string RenderHeader(const std::vector<LoadedProject> &projects) {
      std::string ids;
      for (const LoadedProject &project : projects) {
        ids += (ids.empty() ? "" : ", ") + Text::CppLiteral(project.descriptor.id);
      }
      std::string text(BANNER);
      text += "#pragma once\n\n#include \"Scene/ProjectRegistry.h\"\n\n#include <array>\n#include <string_view>\n\n";
      text += "namespace GeneratedProjects {\n";
      text += "  // Proyectos de este ejecutable en orden ordinal de ID.\n";
      text += "  inline constexpr std::array<std::string_view, " + std::to_string(projects.size()) + "> PROJECT_IDS = {" + ids + "};\n";
      text += "} // namespace GeneratedProjects\n";
      return text;
    }

    std::string RenderSource(const std::vector<LoadedProject> &projects) {
      std::string text(BANNER);
      text += "#include \"ProjectRegistry.h\"\n\n#include \"Core/EngineConfig.h\"\n\n";
      for (const LoadedProject &project : projects) {
        text += "#include \"" + project.descriptor.id + ".h\"\n";
      }
      text += projects.empty() ? "" : "\n";
      text += "#include <array>\n#include <memory>\n\n";
      text += "namespace GeneratedProjects {\n";

      // Fábrica: todas las escenas, visibles u ocultas, una vez cada una.
      text += "  // Cada escena se registra una sola vez; AddScene falla ante un nombre repetido.\n";
      if (projects.empty()) {
        text += "  void RegisterScenes(SceneFactory::Scenes &, EngineContext &) {}\n\n";
      } else {
        text += "  void RegisterScenes(SceneFactory::Scenes &scenes, EngineContext &context) {\n";
        for (const LoadedProject &project : projects) {
          const std::string &id = project.descriptor.id;
          text += "    AddScene(scenes, " + Text::CppLiteral(id) + ", std::make_unique<" + id + "::Game>(context));\n";
        }
        text += "  }\n\n";
      }

      // Menú: solo los proyectos públicos, sin tocar nada más (corre mientras se construye gConfig).
      std::vector<const LoadedProject *> visible;
      for (const LoadedProject &project : projects) {
        if (project.descriptor.menu.visible) {
          visible.push_back(&project);
        }
      }
      // Primero los que fijan menu.order, de menor a mayor; los demás detrás, en el orden ordinal de su ID.
      std::ranges::stable_sort(visible, {}, [](const LoadedProject *project) {
        return project->descriptor.menu.order.value_or(MAX_MENU_ORDER + 1);
      });
      text += "  // Solo los proyectos con menu.visible=true tienen boton, en el orden de menu.order; corre mientras se construye gConfig.\n";
      if (visible.empty()) {
        text += "  void AppendMenuEntries(std::vector<GameEntry> &) {}\n\n";
      } else {
        text += "  void AppendMenuEntries(std::vector<GameEntry> &games) {\n";
        for (const LoadedProject *project : visible) {
          const MenuEntry &menu = project->descriptor.menu;
          text += "    games.push_back({" + Text::CppLiteral(project->descriptor.id) + ", " + Text::CppLiteral(menu.title) +
                  ", " + Text::CppLiteral(menu.controls) + "});\n";
        }
        text += "  }\n\n";
      }

      // Tabla pasiva de catálogos: una fila por proyecto con characterCatalog, ya en orden de projectId.
      std::string rows;
      std::size_t count = 0;
      for (const LoadedProject &project : projects) {
        if (const auto &reference = project.descriptor.characterCatalog) {
          rows += "        {" + Text::CppLiteral(project.descriptor.id) + ", " + Text::CppLiteral(reference->catalogId) + ", " +
                  Text::CppLiteral(reference->catalogVersion) + ", " + Text::CppLiteral(reference->manifest) + "},\n";
          ++count;
        }
      }
      text += "  namespace {\n";
      text += "    // Catalogos de personajes declarados, ordenados por projectId; un proyecto sin catalogo no tiene fila.\n";
      text += "    constexpr std::array<CatalogReference, " + std::to_string(count) + "> CATALOG_REFERENCES = ";
      text += count == 0 ? "{};\n" : "{{\n" + rows + "    }};\n";
      text += "  } // namespace\n\n";
      text += "  std::span<const CatalogReference> CatalogReferences() { return CATALOG_REFERENCES; }\n";
      text += "} // namespace GeneratedProjects\n";
      return text;
    }

    // Vista tipada del conjunto resuelto: el compilador comprueba las cabeceras que el proyecto puede usar.
    std::string RenderCapabilities(const Catalog &catalog, const LoadedProject &project) {
      const std::string &id = project.descriptor.id;
      std::set<std::string> headers;
      std::string resolved;
      for (const ResolvedModule &module : project.resolution.modules) {
        const Binding *binding = FindBinding(catalog.FindModule(module.id)->binding);
        if (binding && binding->available && !binding->header.empty()) {
          headers.emplace(binding->header);
        }
        resolved += (resolved.empty() ? "" : ", ") + Text::CppLiteral(module.id);
      }

      std::string text = "// Generado por ae-project registry a partir de " + project.descriptor.file + ": no editar.\n";
      text += "#pragma once\n\n";
      for (const std::string &header : headers) {
        text += "#include \"" + header + "\"\n";
      }
      text += "\n#include <array>\n#include <string_view>\n\n";
      text += "// Capacidades resueltas de " + id + ": se cambian en su descriptor, nunca aqui.\n";
      text += "namespace " + id + "::Capabilities {\n";
      text += "  inline constexpr std::string_view PROFILE = " + Text::CppLiteral(project.descriptor.profile) + "; // perfil exacto\n";
      text += "  inline constexpr std::array<std::string_view, " + std::to_string(project.resolution.modules.size()) +
              "> RESOLVED = {" + resolved + "}; // orden de dependencias\n\n";
      text += "  // true si la capacidad forma parte del conjunto resuelto para este build.\n";
      for (const auto &[module, entry] : catalog.modules) {
        text += "  inline constexpr bool HAS_" + Text::MacroName(module) + " = " +
                (project.resolution.Contains(module) ? "true" : "false") + ";\n";
      }
      text += "} // namespace " + id + "::Capabilities\n";
      return text;
    }

    bool IsCapabilitiesHeader(std::string_view name) {
      constexpr std::string_view SUFFIX = "Capabilities.h";
      return name.size() > SUFFIX.size() && name.ends_with(SUFFIX) &&
             Text::IsIdentifier(name.substr(0, name.size() - SUFFIX.size()));
    }
  } // namespace

  std::vector<RegistryFile> RenderRegistry(const Catalog &catalog, const std::vector<LoadedProject> &projects) {
    std::vector<RegistryFile> files = {{"ProjectRegistry.cpp", RenderSource(projects)},
                                       {"ProjectRegistry.h", RenderHeader(projects)}};
    for (const LoadedProject &project : projects) {
      files.push_back({project.descriptor.id + "Capabilities.h", RenderCapabilities(catalog, project)});
    }
    std::ranges::sort(files, {}, &RegistryFile::name);
    return files;
  }

  RegistryReport WriteRegistry(const Catalog &catalog, const RegistryRequest &request, const StepHook &hook,
                               std::chrono::milliseconds wait) {
    const std::filesystem::path &out = request.out;
    Files::ExclusiveLock lock(out / ".ae-registry.lock", "registry", wait); // uno por directorio binario

    // Se invalida la marca antes de empezar: si algo falla, el build no acepta un conjunto a medias.
    const auto stamp = out / "registry.stamp";
    std::error_code ec;
    std::filesystem::remove(stamp, ec);

    std::vector<Problem> problems;
    const ProjectSet set = LoadProjects(catalog, request.root, request.options, ResolveMode::Strict, problems);
    ThrowIfAny(problems); // los derivados anteriores quedan intactos
    const std::vector<RegistryFile> files = RenderRegistry(catalog, set.projects);

    const auto staging = out / ".staging";
    Files::RemoveTree(staging);
    for (const RegistryFile &file : files) {
      Files::Write(staging / file.name, file.bytes);
    }
    int step = 0;
    Notify(hook, step++, "staged");

    // Las huellas de catálogo, descriptores y opciones deben seguir iguales antes de publicar.
    std::vector<Problem> again;
    const Catalog current = LoadCatalog(catalog.root);
    const ProjectSet check = LoadProjects(current, request.root, request.options, ResolveMode::Strict, again);
    if (current.fingerprint != catalog.fingerprint || check.fingerprint != set.fingerprint) {
      throw Failure(FailureKind::Conflict, {{"Games/Projects", "", "the catalog or a descriptor changed while the registry was generated; run the build again"}});
    }

    RegistryReport report;
    report.projects = set.projects.size();
    std::set<std::string> names;
    for (const RegistryFile &file : files) {
      names.insert(file.name);
      // Solo se sustituye lo que cambia: así no se recompila nada por un registro idéntico.
      if (Files::Read(out / file.name) == file.bytes) {
        report.unchanged.push_back(file.name);
        continue;
      }
      Files::Replace(staging / file.name, out / file.name);
      report.written.push_back(file.name);
      Notify(hook, step++, file.name);
    }
    for (std::filesystem::directory_iterator it(out, ec), end; !ec && it != end; it.increment(ec)) {
      const std::string name = Text::PathToUtf8(it->path().filename());
      if (it->is_regular_file() && IsCapabilitiesHeader(name) && !names.contains(name)) {
        report.removed.push_back(name); // cabecera de un proyecto cuyo descriptor ya no existe
      }
    }
    for (const std::string &name : report.removed) {
      std::filesystem::remove(out / name, ec);
    }
    Files::RemoveTree(staging);
    Files::Write(stamp, set.fingerprint + "\n");
    Notify(hook, step, "stamp");
    return report;
  }
} // namespace AeProject
