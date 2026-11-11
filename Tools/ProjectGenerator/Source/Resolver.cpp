#include "ProjectGenerator/Resolver.h"

#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Descriptor.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <deque>
#include <set>

namespace AeProject {
  namespace {
    bool Contains(const std::vector<std::string> &list, std::string_view id) {
      return std::ranges::find(list, id) != list.end();
    }

    std::string Join(const std::vector<std::string> &items) {
      std::string text;
      for (const std::string &item : items) {
        text += (text.empty() ? "" : ", ") + item;
      }
      return text.empty() ? "(none)" : text;
    }

    bool IsOn(const Options &options, const std::string &name) {
      const auto found = options.find(name);
      return found != options.end() && found->second;
    }

    // Origen de una capacidad pedida directamente: con qué campo y por qué motivo entró.
    struct Seed {
      Reason reason; // motivo con más prioridad entre los que la piden
      std::string via; // perfil u opción que la pide
      std::string field; // campo del descriptor que la pide, para los mensajes
    };
  } // namespace

  bool Resolution::Contains(std::string_view id) const {
    return std::ranges::find(modules, id, &ResolvedModule::id) != modules.end();
  }

  Options ParseOptions(const std::vector<std::string> &assignments, const Catalog &catalog,
                       std::vector<Problem> &problems) {
    Options options;
    for (const std::string &name : catalog.buildOptions) {
      options[name] = false; // una opción que el build no pasa vale OFF, como en CMake
    }
    for (const std::string &assignment : assignments) {
      const std::size_t equals = assignment.find('=');
      const std::string name = assignment.substr(0, equals);
      const std::string value = Text::Lower(equals == std::string::npos ? "" : assignment.substr(equals + 1));
      if (!catalog.HasBuildOption(name)) {
        problems.push_back({"", "--option", "unknown build option '" + name + "'; registered options: " + Join(catalog.buildOptions)});
      } else if (value == "on" || value == "true" || value == "yes" || value == "1") {
        options[name] = true;
      } else if (value == "off" || value == "false" || value == "no" || value == "0") {
        options[name] = false;
      } else {
        problems.push_back({"", "--option", "'" + assignment + "' must look like " + name + "=ON or " + name + "=OFF"});
      }
    }
    return options;
  }

  std::string DescribeOptions(const Options &options) {
    std::string text;
    for (const auto &[name, value] : options) {
      text += (text.empty() ? "" : ",") + name + (value ? "=ON" : "=OFF");
    }
    return text;
  }

  std::string ReasonText(const ResolvedModule &module) {
    switch (module.reason) {
    case Reason::Profile:
      return "required by profile " + module.via;
    case Reason::Author:
      return "requested by the author (enable)";
    case Reason::Condition:
      return "enabled by " + module.via + "=ON (enableWhen)";
    case Reason::Default:
      return "default of profile " + module.via;
    case Reason::Dependency:
      return "required by " + module.via;
    }
    return "";
  }

  Resolution Resolve(const Descriptor &descriptor, const Catalog &catalog, const Options &options, ResolveMode mode,
                     std::vector<Problem> &problems) {
    Resolution resolution;
    resolution.profile = descriptor.profile;
    const std::string &file = descriptor.file;
    const std::size_t before = problems.size();

    const Profile *profile = catalog.FindProfile(descriptor.profile);
    if (!profile) {
      std::vector<std::string> selectable;
      for (const auto &[key, candidate] : catalog.profiles) {
        if (candidate.available) {
          selectable.push_back(key);
        }
      }
      problems.push_back({file, "profile", "unknown profile '" + descriptor.profile + "'; selectable profiles: " + Join(selectable)});
      return resolution;
    }
    if (!profile->available) {
      problems.push_back({file, "profile", "profile '" + profile->Key() + "' is planned for phase " + profile->phase +
                                               " and cannot be selected until its sample is validated"});
      return resolution;
    }

    // 1. Semillas: requisitos, habilitaciones del autor, condiciones en ON y defaults no desactivados.
    std::map<std::string, Seed> seeds;
    const auto offer = [&](const std::string &id, Reason reason, const std::string &via, const std::string &field) {
      const auto [it, inserted] = seeds.emplace(id, Seed{reason, via, field});
      if (!inserted && reason < it->second.reason) {
        it->second = Seed{reason, via, field};
      }
    };
    const auto usable = [&](const std::string &id, const std::string &field) {
      const Module *module = catalog.FindModule(id);
      if (!module) {
        problems.push_back({file, field, "unknown module '" + id + "'"});
        return false;
      }
      if (!module->available) {
        problems.push_back({file, field, "module '" + id + "' is planned for phase " + module->phase + " and cannot be enabled yet"});
        return false;
      }
      return true;
    };

    for (const std::string &id : profile->required) {
      offer(id, Reason::Profile, profile->Key(), "profile");
    }
    std::set<std::string> disabled;
    for (std::size_t i = 0; i < descriptor.disable.size(); ++i) {
      const std::string &id = descriptor.disable[i];
      const std::string field = "disable[" + std::to_string(i) + "]";
      if (!catalog.FindModule(id)) {
        problems.push_back({file, field, "unknown module '" + id + "'"});
      } else if (Contains(profile->required, id)) {
        problems.push_back({file, field, "'" + id + "' is required by profile " + profile->Key() + " and cannot be disabled"});
      } else if (Contains(descriptor.enable, id)) {
        problems.push_back({file, field, "'" + id + "' is also listed in enable"});
      } else {
        disabled.insert(id);
      }
    }
    for (std::size_t i = 0; i < descriptor.enable.size(); ++i) {
      const std::string field = "enable[" + std::to_string(i) + "]";
      if (usable(descriptor.enable[i], field)) {
        offer(descriptor.enable[i], Reason::Author, "", field);
      }
    }
    for (const auto &[id, option] : descriptor.enableWhen) {
      const std::string field = "enableWhen." + id;
      if (Contains(descriptor.enable, id) || Contains(descriptor.disable, id)) {
        problems.push_back({file, field, "'" + id + "' cannot be conditional and also listed in enable or disable"});
      } else if (catalog.HasBuildOption(option) && usable(id, field) && IsOn(options, option)) {
        offer(id, Reason::Condition, option, field); // con la opción en OFF el módulo se omite sin error
      }
    }
    for (const std::string &id : profile->defaults) {
      if (!disabled.contains(id)) {
        offer(id, Reason::Default, profile->Key(), "profile");
      }
    }

    // 2. Clausura por "requires"; cada capacidad recuerda quién la arrastró para explicar la cadena.
    std::map<std::string, std::string> parent;
    std::deque<std::string> queue;
    for (const auto &[id, seed] : seeds) {
      parent.emplace(id, "");
      queue.push_back(id);
    }
    while (!queue.empty()) {
      const std::string id = queue.front();
      queue.pop_front();
      if (const Module *module = catalog.FindModule(id)) {
        for (const std::string &dependency : module->dependencies) {
          if (parent.emplace(dependency, id).second) {
            queue.push_back(dependency);
          }
        }
      }
    }
    const auto chain = [&](std::string id) {
      std::vector<std::string> path;
      while (!id.empty()) {
        path.push_back(id);
        id = parent.at(id);
      }
      std::string text;
      for (auto it = path.rbegin(); it != path.rend(); ++it) {
        text += (text.empty() ? "" : " -> ") + *it;
      }
      return text;
    };
    const auto origin = [&](std::string id) {
      while (!parent.at(id).empty()) {
        id = parent.at(id);
      }
      return seeds.at(id).field;
    };

    // 3. Desactivaciones que la clausura contradice, módulos planificados, conflictos y opciones.
    for (std::size_t i = 0; i < descriptor.disable.size(); ++i) {
      const std::string &id = descriptor.disable[i];
      if (disabled.contains(id) && parent.contains(id)) {
        problems.push_back({file, "disable[" + std::to_string(i) + "]", "'" + id + "' cannot be disabled: " + chain(id)});
      }
    }
    for (const auto &[id, from] : parent) {
      const Module *module = catalog.FindModule(id);
      if (module && !module->available && !from.empty()) {
        problems.push_back({file, origin(id), "module '" + id + "' is planned for phase " + module->phase + " (" + chain(id) + ")"});
      }
    }
    std::set<std::pair<std::string, std::string>> conflicts; // par ordenado: el mismo informe en ambos sentidos
    for (const auto &[id, from] : parent) {
      if (const Module *module = catalog.FindModule(id)) {
        for (const std::string &other : module->conflicts) {
          if (parent.contains(other)) {
            conflicts.insert(std::minmax(id, other));
          }
        }
      }
    }
    for (const auto &[first, second] : conflicts) {
      problems.push_back({file, "enable", "'" + first + "' conflicts with '" + second + "'; keep only one of them"});
    }
    std::set<std::string> required;
    std::set<std::string> pending;
    for (const auto &[id, from] : parent) {
      if (const Module *module = catalog.FindModule(id)) {
        for (const std::string &option : module->buildOptions) {
          required.insert(option);
          if (IsOn(options, option)) {
            continue;
          }
          if (mode == ResolveMode::Plan) {
            pending.insert(option);
          } else {
            problems.push_back({file, origin(id), "'" + id + "' requires " + option + "=ON but this build has " + option +
                                                      "=OFF; reconfigure with -D" + option + "=ON or declare it in enableWhen"});
          }
        }
      }
    }
    if (problems.size() != before) {
      return resolution;
    }

    // 4. Orden topológico (Kahn); los empates salen en orden ordinal, así el orden de enable no importa.
    std::map<std::string, std::size_t> remaining;
    std::map<std::string, std::vector<std::string>> dependents;
    std::set<std::string> ready;
    for (const auto &[id, from] : parent) {
      std::size_t count = 0;
      for (const std::string &dependency : catalog.FindModule(id)->dependencies) {
        ++count;
        dependents[dependency].push_back(id);
      }
      remaining[id] = count;
      if (count == 0) {
        ready.insert(id);
      }
    }
    while (!ready.empty()) {
      const std::string id = *ready.begin();
      ready.erase(ready.begin());

      ResolvedModule resolved{id, Reason::Dependency, ""};
      if (const auto seed = seeds.find(id); seed != seeds.end()) {
        resolved.reason = seed->second.reason;
        resolved.via = seed->second.via;
      } else {
        // El dependiente de menor ID explica la inclusión, sin importar el orden de búsqueda.
        for (const auto &[other, from] : parent) {
          if (Contains(catalog.FindModule(other)->dependencies, id)) {
            resolved.via = other;
            break;
          }
        }
      }
      resolution.modules.push_back(resolved);
      for (const std::string &dependent : dependents[id]) {
        if (--remaining[dependent] == 0) {
          ready.insert(dependent);
        }
      }
    }
    resolution.requiredOptions.assign(required.begin(), required.end());
    resolution.pendingOptions.assign(pending.begin(), pending.end());
    return resolution;
  }
} // namespace AeProject
