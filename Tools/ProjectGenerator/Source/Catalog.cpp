#include "ProjectGenerator/Catalog.h"

#include "JsonFields.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Sha256.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <set>

namespace AeProject {
  namespace {
    using JsonFields::Json;
    using Strings = std::vector<std::string>;

    // Integraciones que este motor sabe exponer; el campo binding de cada ficha debe nombrar una de ellas.
    constexpr std::array<Binding, 12> BINDINGS = {{
        {"Scene", "Scene/Scene.h", true},
        {"Scene/Document", "Scene/Document/DocumentScene.h", true},
        {"ctx.input", "Managers/InputManager.h", true},
        {"ctx.renderer", "Managers/RenderManager.h", true},
        {"ctx.save", "Managers/SaveManager.h", true},
        {"ctx.resources", "Managers/ResourceManager.h", true},
        {"ctx.animations", "Managers/AnimationManager.h", true},
        {"Navigation/HexGrid", "Navigation/HexGrid.h", true},
        {"Navigation/WeightedSearch", "Navigation/WeightedSearch.h", true},
        {"Graphics/Projection/Axonometric2D", "Graphics/Projection/Axonometric2D.h", true},
        {"Graphics/Characters", "Graphics/Characters/CharacterSprite2D.h", true},
        {"Network/LanTransport", "Network/LanTransport.h", true}, // 7B: existe con AE_ENABLE_LAN=ON, la opción que exige la ficha lan
    }};

    // Archivos *.json de una carpeta en orden ordinal; los que empiezan por '.' son de trabajo de la herramienta.
    std::vector<std::filesystem::path> JsonFiles(const std::filesystem::path &folder) {
      std::vector<std::filesystem::path> files;
      std::error_code ec;
      for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = Text::PathToUtf8(it->path().filename());
        if (it->is_regular_file() && name.ends_with(".json") && !name.starts_with(".")) {
          files.push_back(it->path());
        }
      }
      std::ranges::sort(files, {}, [](const std::filesystem::path &path) { return Text::PathToUtf8(path.filename()); });
      return files;
    }

    std::string Relative(const std::filesystem::path &root, const std::filesystem::path &path) {
      return Text::PathToUtf8(path.lexically_relative(root));
    }

    bool IsBuildOptionName(std::string_view name) {
      return name.size() > 3 && name.starts_with("AE_") && std::ranges::all_of(name, [](char c) {
               return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
             });
    }

    // "minimal@1" -> nombre y versión; vacío si no tiene esa forma.
    std::optional<std::pair<std::string, int>> SplitKey(std::string_view key) {
      const std::size_t at = key.find('@');
      if (at == std::string_view::npos || at + 1 >= key.size() || !Text::IsModuleId(key.substr(0, at))) {
        return std::nullopt;
      }
      const std::string_view digits = key.substr(at + 1);
      if (digits.size() > 6 || digits.front() == '0' || !std::ranges::all_of(digits, [](char c) { return c >= '0' && c <= '9'; })) {
        return std::nullopt;
      }
      return std::pair<std::string, int>(std::string(key.substr(0, at)), std::stoi(std::string(digits)));
    }

    // Status común a módulos y perfiles: "available" o "planned" con su fase.
    void ReadStatus(const Json &json, const std::string &file, bool &available, std::string &phase,
                    std::vector<Problem> &problems) {
      if (const auto status = JsonFields::String(json, "status", true, file, "", problems)) {
        if (*status != "available" && *status != "planned") {
          problems.push_back({file, "status", "must be \"available\" or \"planned\""});
        }
        available = *status == "available";
      }
      if (const auto value = JsonFields::String(json, "phase", true, file, "", problems)) {
        phase = *value;
        if (!available && phase.empty()) {
          problems.push_back({file, "phase", "a planned entry must name the phase that publishes it"});
        }
      }
    }

    void ReadCatalogFile(Catalog &catalog, std::vector<Problem> &problems) {
      const std::string file = "Catalog/catalog.json";
      const auto bytes = Files::Read(catalog.root / "Catalog" / "catalog.json");
      if (!bytes) {
        problems.push_back({file, "", "is missing; --catalog must point to the Tools/ProjectGenerator folder"});
        return;
      }
      const auto json = JsonFields::Parse(*bytes, file, problems);
      if (!json) {
        return;
      }
      if (!json->is_object()) {
        problems.push_back({file, "", "must be a JSON object"});
        return;
      }
      JsonFields::RejectUnknown(*json, {"catalogVersion", "summary", "buildOptions", "legacyScenes", "reservedIds"}, file,
                                "", problems);
      catalog.catalogVersion = JsonFields::Integer(*json, "catalogVersion", 1, 1000, file, "", problems).value_or(0);
      catalog.summary = JsonFields::String(*json, "summary", true, file, "", problems).value_or("");
      catalog.buildOptions = JsonFields::StringList(*json, "buildOptions", true, file, "", problems).value_or(Strings{});
      for (std::size_t i = 0; i < catalog.buildOptions.size(); ++i) {
        if (!IsBuildOptionName(catalog.buildOptions[i])) {
          problems.push_back({file, "buildOptions[" + std::to_string(i) + "]", "must look like AE_NAME"});
        }
      }
      catalog.legacyScenes = JsonFields::StringList(*json, "legacyScenes", true, file, "", problems).value_or(Strings{});
      catalog.reservedIds = JsonFields::StringList(*json, "reservedIds", true, file, "", problems).value_or(Strings{});
    }

    void ReadModule(Catalog &catalog, const std::filesystem::path &path, std::vector<Problem> &problems) {
      const std::string file = Relative(catalog.root, path);
      const auto json = JsonFields::Parse(Files::Read(path).value_or(""), file, problems);
      if (!json) {
        return;
      }
      if (!json->is_object()) {
        problems.push_back({file, "", "must be a JSON object"});
        return;
      }
      JsonFields::RejectUnknown(*json,
                                {"id", "version", "status", "phase", "requires", "conflicts", "buildOptions", "binding",
                                 "summary", "example", "acceptanceTest"},
                                file, "", problems);
      Module module;
      module.file = file;
      module.id = JsonFields::String(*json, "id", true, file, "", problems).value_or("");
      module.version = JsonFields::Integer(*json, "version", 1, 1000, file, "", problems).value_or(0);
      ReadStatus(*json, file, module.available, module.phase, problems);
      module.dependencies = JsonFields::StringList(*json, "requires", true, file, "", problems).value_or(Strings{});
      module.conflicts = JsonFields::StringList(*json, "conflicts", true, file, "", problems).value_or(Strings{});
      module.buildOptions = JsonFields::StringList(*json, "buildOptions", true, file, "", problems).value_or(Strings{});
      module.binding = JsonFields::String(*json, "binding", true, file, "", problems).value_or("");
      module.summary = JsonFields::String(*json, "summary", true, file, "", problems).value_or("");
      module.example = JsonFields::String(*json, "example", true, file, "", problems).value_or("");
      module.acceptanceTest = JsonFields::String(*json, "acceptanceTest", true, file, "", problems).value_or("");

      const std::string stem = Text::PathToUtf8(path.stem());
      if (!Text::IsModuleId(module.id)) {
        problems.push_back({file, "id", "must use lowercase letters and digits separated by '-', like \"render-2d\""});
      } else if (module.id != stem) {
        problems.push_back({file, "id", "is '" + module.id + "' but the file is named '" + stem + ".json'"});
      } else if (!catalog.modules.emplace(module.id, module).second) {
        problems.push_back({file, "id", "module '" + module.id + "' is declared twice; each capability has one provider"});
      }
    }

    void ReadProfile(Catalog &catalog, const std::filesystem::path &path, std::vector<Problem> &problems) {
      const std::string file = Relative(catalog.root, path);
      const auto json = JsonFields::Parse(Files::Read(path).value_or(""), file, problems);
      if (!json) {
        return;
      }
      if (!json->is_object()) {
        problems.push_back({file, "", "must be a JSON object"});
        return;
      }
      JsonFields::RejectUnknown(*json,
                                {"id", "version", "status", "phase", "context", "template", "required", "defaults",
                                 "optional", "summary", "example", "acceptanceTest"},
                                file, "", problems);
      Profile profile;
      profile.file = file;
      profile.id = JsonFields::String(*json, "id", true, file, "", problems).value_or("");
      profile.version = JsonFields::Integer(*json, "version", 1, 1000, file, "", problems).value_or(0);
      ReadStatus(*json, file, profile.available, profile.phase, problems);
      profile.context = JsonFields::String(*json, "context", true, file, "", problems).value_or("");
      profile.templateId = JsonFields::String(*json, "template", true, file, "", problems).value_or("");
      profile.required = JsonFields::StringList(*json, "required", true, file, "", problems).value_or(Strings{});
      profile.defaults = JsonFields::StringList(*json, "defaults", true, file, "", problems).value_or(Strings{});
      profile.optional = JsonFields::StringList(*json, "optional", true, file, "", problems).value_or(Strings{});
      profile.summary = JsonFields::String(*json, "summary", true, file, "", problems).value_or("");
      profile.example = JsonFields::String(*json, "example", true, file, "", problems).value_or("");
      profile.acceptanceTest = JsonFields::String(*json, "acceptanceTest", true, file, "", problems).value_or("");

      if (!Text::IsModuleId(profile.id)) {
        problems.push_back({file, "id", "must use lowercase letters and digits separated by '-'"});
        return;
      }
      if (!Text::IsModuleId(profile.context)) {
        problems.push_back({file, "context", "must use lowercase letters and digits separated by '-'"});
      }
      if (!SplitKey(profile.templateId)) {
        problems.push_back({file, "template", "must look like name@version, for example \"scene-basic@1\""});
      }
      const std::string stem = Text::PathToUtf8(path.stem());
      if (profile.Key() != stem) {
        problems.push_back({file, "id", "describes '" + profile.Key() + "' but the file is named '" + stem + ".json'"});
      } else if (!catalog.profiles.emplace(profile.Key(), profile).second) {
        problems.push_back({file, "id", "profile '" + profile.Key() + "' is declared twice"});
      }
    }

    // Busca ciclos en "requires" y devuelve el camino completo, como "a -> b -> a".
    bool CheckCycles(const Catalog &catalog, std::vector<Problem> &problems) {
      enum class Mark { New, Active, Done };
      std::map<std::string, Mark> marks;
      std::vector<std::string> stack;
      bool acyclic = true;
      std::function<void(const std::string &)> visit = [&](const std::string &id) {
        marks[id] = Mark::Active;
        stack.push_back(id);
        for (const std::string &dependency : catalog.modules.at(id).dependencies) {
          if (!catalog.modules.contains(dependency)) {
            continue; // la referencia desconocida se informa aparte
          }
          if (marks[dependency] == Mark::Active) {
            std::string path;
            for (auto it = std::ranges::find(stack, dependency); it != stack.end(); ++it) {
              path += *it + " -> ";
            }
            problems.push_back({catalog.modules.at(id).file, "requires", "dependency cycle: " + path + dependency});
            acyclic = false;
          } else if (marks[dependency] == Mark::New) {
            visit(dependency);
          }
        }
        stack.pop_back();
        marks[id] = Mark::Done;
      };
      for (const auto &[id, module] : catalog.modules) {
        if (marks[id] == Mark::New) {
          visit(id);
        }
      }
      return acyclic;
    }

    // Primer módulo planificado alcanzable desde id, con la cadena que lleva hasta él.
    std::optional<std::string> PlannedChain(const Catalog &catalog, const std::string &id) {
      std::set<std::string> seen;
      std::function<std::optional<std::string>(const std::string &)> walk =
          [&](const std::string &current) -> std::optional<std::string> {
        const Module *module = catalog.FindModule(current);
        if (!module || !seen.insert(current).second) {
          return std::nullopt;
        }
        if (!module->available) {
          return current;
        }
        for (const std::string &dependency : module->dependencies) {
          if (auto chain = walk(dependency)) {
            return current + " -> " + *chain;
          }
        }
        return std::nullopt;
      };
      return walk(id);
    }

    void CheckModules(const Catalog &catalog, bool acyclic, std::vector<Problem> &problems) {
      for (const auto &[id, module] : catalog.modules) {
        const std::array<std::pair<const char *, const std::vector<std::string> *>, 2> lists = {
            {{"requires", &module.dependencies}, {"conflicts", &module.conflicts}}};
        for (const auto &[field, list] : lists) {
          for (std::size_t i = 0; i < list->size(); ++i) {
            const std::string &other = (*list)[i];
            const std::string name = std::string(field) + "[" + std::to_string(i) + "]";
            if (other == id) {
              problems.push_back({module.file, name, "a module cannot reference itself"});
            } else if (!catalog.modules.contains(other)) {
              problems.push_back({module.file, name, "unknown module '" + other + "'"});
            }
          }
        }
        for (std::size_t i = 0; i < module.buildOptions.size(); ++i) {
          if (!catalog.HasBuildOption(module.buildOptions[i])) {
            problems.push_back({module.file, "buildOptions[" + std::to_string(i) + "]",
                                "option '" + module.buildOptions[i] + "' is not registered in Catalog/catalog.json"});
          }
        }
        const Binding *binding = FindBinding(module.binding);
        if (!binding) {
          problems.push_back({module.file, "binding", "names an engine integration that does not exist: '" + module.binding + "'"});
        } else if (module.available && !binding->available) {
          problems.push_back({module.file, "binding", "an available module cannot use the planned integration '" + module.binding + "'"});
        }
        if (acyclic && module.available) {
          if (const auto chain = PlannedChain(catalog, id); chain && *chain != id) {
            problems.push_back({module.file, "requires", "an available module cannot depend on a planned one (" + *chain + ")"});
          }
        }
      }
    }

    void CheckProfiles(const Catalog &catalog, bool acyclic, std::vector<Problem> &problems) {
      for (const auto &[key, profile] : catalog.profiles) {
        std::map<std::string, std::string> owner; // módulo -> lista que lo declaró
        const std::array<std::pair<const char *, const std::vector<std::string> *>, 3> lists = {
            {{"required", &profile.required}, {"defaults", &profile.defaults}, {"optional", &profile.optional}}};
        for (const auto &[field, list] : lists) {
          for (std::size_t i = 0; i < list->size(); ++i) {
            const std::string &id = (*list)[i];
            const std::string name = std::string(field) + "[" + std::to_string(i) + "]";
            if (!catalog.modules.contains(id)) {
              problems.push_back({profile.file, name, "unknown module '" + id + "'"});
            } else if (const auto [it, inserted] = owner.emplace(id, field); !inserted) {
              problems.push_back({profile.file, name, "'" + id + "' is already listed in '" + it->second + "'"});
            } else if (profile.available && acyclic && std::string_view(field) != "optional") {
              // Un perfil seleccionable exige que todo lo que activa esté publicado.
              if (const auto chain = PlannedChain(catalog, id)) {
                problems.push_back({profile.file, name, "an available profile cannot activate a planned module (" + *chain + ")"});
              }
            }
          }
        }
        if (profile.available) {
          CheckTemplate(catalog.root, profile.templateId, profile.file, problems);
        }
      }
    }

    // Huella de todo lo que puede cambiar lo que genera la herramienta: fichas y plantillas.
    std::string Fingerprint(const std::filesystem::path &root) {
      std::vector<std::pair<std::string, std::filesystem::path>> files;
      for (const char *folder : {"Catalog", "Templates"}) {
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it(root / folder, ec), end; !ec && it != end; it.increment(ec)) {
          if (it->is_regular_file()) {
            files.emplace_back(Relative(root, it->path()), it->path());
          }
        }
      }
      std::ranges::sort(files);
      Sha256 hash;
      for (const auto &[name, path] : files) {
        const std::string bytes = Files::Read(path).value_or("");
        hash.Update(name);
        hash.Update(std::string_view("\0", 1));
        hash.Update(std::to_string(bytes.size()));
        hash.Update(std::string_view("\0", 1));
        hash.Update(bytes);
      }
      return hash.HexDigest();
    }
  } // namespace

  const Binding *FindBinding(std::string_view id) {
    const auto found = std::ranges::find(BINDINGS, id, &Binding::id);
    return found == BINDINGS.end() ? nullptr : &*found;
  }

  const Module *Catalog::FindModule(std::string_view id) const {
    const auto found = modules.find(std::string(id));
    return found == modules.end() ? nullptr : &found->second;
  }

  const Profile *Catalog::FindProfile(std::string_view key) const {
    const auto found = profiles.find(std::string(key));
    return found == profiles.end() ? nullptr : &found->second;
  }

  bool Catalog::HasBuildOption(std::string_view option) const {
    return std::ranges::find(buildOptions, option) != buildOptions.end();
  }

  std::string Catalog::ReservedReason(std::string_view id) const {
    // Se compara sin mayúsculas: en Windows "bounce.h" y "Bounce.h" son el mismo archivo.
    const std::string lower = Text::Lower(id);
    for (const std::string &scene : legacyScenes) {
      if (Text::Lower(scene) == lower) {
        return "collides with the legacy scene '" + scene + "', which the engine showcase registers without a descriptor";
      }
    }
    for (const std::string &name : reservedIds) {
      if (Text::Lower(name) == lower) {
        return "collides with the engine name '" + name + "'";
      }
    }
    return "";
  }

  Catalog LoadCatalog(const std::filesystem::path &root) {
    Catalog catalog;
    catalog.root = root;
    std::vector<Problem> problems;

    ReadCatalogFile(catalog, problems);
    for (const auto &path : JsonFiles(root / "Catalog" / "Modules")) {
      ReadModule(catalog, path, problems);
    }
    for (const auto &path : JsonFiles(root / "Catalog" / "Profiles")) {
      ReadProfile(catalog, path, problems);
    }
    if (catalog.modules.empty()) {
      problems.push_back({"Catalog/Modules", "", "contains no module"});
    }

    // Se valida el catálogo entero aunque ninguna escena use la ficha afectada.
    const bool acyclic = CheckCycles(catalog, problems);
    CheckModules(catalog, acyclic, problems);
    CheckProfiles(catalog, acyclic, problems);
    ThrowIfAny(problems);

    catalog.fingerprint = Fingerprint(root);
    return catalog;
  }
} // namespace AeProject
