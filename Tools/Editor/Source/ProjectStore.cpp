#include "Editor/ProjectStore.h"

#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <format>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    using namespace std::chrono_literals;
    constexpr const char *FILE_NAME = "projects.json";
    constexpr const char *LOCK_NAME = "projects.json.update.lock"; // distinto del de la sustitución, que se toma dentro
    constexpr auto LOCK_WAIT = 2000ms; // otro proceso del editor puede estar escribiendo la lista
    constexpr const char *ROOTS_FIELD = "roots";

    // Clave para comparar carpetas: absoluta, normalizada, sin barra final y, en Windows, sin mayúsculas.
    std::wstring Key(const std::filesystem::path &path) {
      std::error_code error;
      std::filesystem::path absolute = std::filesystem::absolute(path, error);
      if (error) {
        absolute = path;
      }
      std::wstring key = absolute.lexically_normal().wstring();
#ifdef _WIN32
      std::ranges::replace(key, L'/', L'\\');
      std::ranges::transform(key, key.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(static_cast<wint_t>(c))); });
      while (key.size() > 3 && key.back() == L'\\') {
        key.pop_back(); // C:\ conserva la suya
      }
#else
      while (key.size() > 1 && key.back() == L'/') {
        key.pop_back();
      }
#endif
      return key;
    }

    std::string Describe(const AeProject::Failure &failure) {
      std::string text;
      for (const AeProject::Problem &problem : failure.Problems()) {
        text += (text.empty() ? "" : "; ") + AeProject::Format(problem);
      }
      return text;
    }
  } // namespace

  bool SameRoot(const std::filesystem::path &a, const std::filesystem::path &b) { return Key(a) == Key(b); }

  std::string DefaultRootName(const std::filesystem::path &root) {
    const std::filesystem::path normal = root.lexically_normal();
    const std::filesystem::path name = normal.has_filename() ? normal.filename() : normal.parent_path().filename();
    return name.empty() ? AeProject::Text::PathToUtf8(root) : AeProject::Text::PathToUtf8(name);
  }

  // Con milisegundos: dos aperturas seguidas no empatan, y el texto sigue ordenándose como la fecha.
  std::string NowUtc() {
    return std::format("{:%Y-%m-%dT%H:%M:%S}Z", std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now()));
  }

  bool AddRoot(std::vector<RootEntry> &roots, RootEntry entry) {
    if (std::ranges::any_of(roots, [&entry](const RootEntry &root) { return SameRoot(root.path, entry.path); })) {
      return false;
    }
    if (entry.name.empty()) {
      entry.name = DefaultRootName(entry.path);
    }
    roots.push_back(std::move(entry));
    return true;
  }

  bool RemoveRoot(std::vector<RootEntry> &roots, const std::filesystem::path &root) {
    return std::erase_if(roots, [&root](const RootEntry &entry) { return SameRoot(entry.path, root); }) > 0;
  }

  bool TouchRoot(std::vector<RootEntry> &roots, const std::filesystem::path &root, const std::string &when) {
    for (RootEntry &entry : roots) {
      if (SameRoot(entry.path, root)) {
        entry.lastOpened = when;
        return true;
      }
    }
    return false;
  }

  std::vector<RootEntry> SortedByRecent(std::vector<RootEntry> roots) {
    // La fecha ISO se ordena como texto. Las nunca abiertas van detrás, por nombre.
    std::ranges::stable_sort(roots, [](const RootEntry &a, const RootEntry &b) {
      if (a.lastOpened.empty() != b.lastOpened.empty()) {
        return !a.lastOpened.empty();
      }
      if (a.lastOpened != b.lastOpened) {
        return a.lastOpened > b.lastOpened;
      }
      return a.name < b.name;
    });
    return roots;
  }

  void WriteRoots(const std::vector<RootEntry> &roots, nlohmann::json &document) {
    if (!document.is_object()) {
      document = nlohmann::json::object();
    }
    nlohmann::json list = nlohmann::json::array();
    for (const RootEntry &root : roots) {
      list.push_back({{"path", AeProject::Text::PathToUtf8(root.path)}, {"name", root.name}, {"lastOpened", root.lastOpened}, {"sample", root.sample}});
    }
    document[ROOTS_FIELD] = std::move(list);
  }

  std::vector<RootEntry> ReadRoots(const nlohmann::json &document, std::vector<std::string> &problems) {
    std::vector<RootEntry> roots;
    if (!document.is_object()) {
      return roots;
    }
    const auto list = document.find(ROOTS_FIELD);
    if (list == document.end()) {
      return roots;
    }
    if (!list->is_array()) {
      problems.push_back(std::format("field '{}': expected an array; the list starts empty", ROOTS_FIELD));
      return roots;
    }
    for (std::size_t index = 0; index < list->size(); ++index) {
      const nlohmann::json &item = (*list)[index];
      const std::string where = std::format("{}[{}]", ROOTS_FIELD, index);
      const auto path = item.is_object() ? item.find("path") : item.end();
      if (!item.is_object() || path == item.end() || !path->is_string() || path->get<std::string>().empty()) {
        problems.push_back(where + ": expected an object with a non-empty 'path'; the entry is ignored");
        continue;
      }
      RootEntry entry;
      entry.path = AeProject::Text::PathFromUtf8(path->get<std::string>());
      const auto text = [&item, &where, &problems](const char *field) {
        const auto value = item.find(field);
        if (value == item.end()) {
          return std::string();
        }
        if (!value->is_string()) {
          problems.push_back(where + "." + field + ": expected a string; it is ignored");
          return std::string();
        }
        return value->get<std::string>();
      };
      entry.name = text("name");
      entry.lastOpened = text("lastOpened");
      if (const auto sample = item.find("sample"); sample != item.end()) {
        if (sample->is_boolean()) {
          entry.sample = sample->get<bool>();
        } else {
          problems.push_back(where + ".sample: expected true or false; it is ignored");
        }
      }
      if (!AddRoot(roots, std::move(entry))) {
        problems.push_back(where + ": the same folder is listed twice; the later entry is ignored");
      }
    }
    return roots;
  }

  ProjectStore::ProjectStore(std::filesystem::path home) : home_(std::move(home)) {}

  std::filesystem::path ProjectStore::File() const { return home_ / FILE_NAME; }

  DocumentResult ProjectStore::Load(std::vector<RootEntry> &roots, std::vector<std::string> &problems) const {
    roots.clear();
    if (home_.empty()) {
      return {DocumentStatus::Missing, {}}; // sin carpeta del editor no hay lista: nunca se lee un projects.json del directorio de trabajo
    }
    Document document(File(), PROJECTS_SCHEMA_VERSION);
    nlohmann::json data;
    DocumentResult result = document.Load(data);
    if (result) {
      roots = ReadRoots(data, problems);
    }
    return result;
  }

  DocumentResult ProjectStore::Update(const std::function<bool(std::vector<RootEntry> &)> &change, std::vector<RootEntry> &roots,
                                      std::vector<std::string> &problems) const {
    if (home_.empty()) {
      return {DocumentStatus::IoError, "no editor folder: the project list is not saved"};
    }
    try {
      std::error_code ignored;
      std::filesystem::create_directories(home_, ignored);
      const AeProject::Files::ExclusiveLock lock(home_ / LOCK_NAME, "editor project list", LOCK_WAIT);
      Document document(File(), PROJECTS_SCHEMA_VERSION);
      nlohmann::json data = nlohmann::json::object();
      const DocumentResult loaded = document.Load(data);
      if (loaded.status == DocumentStatus::FutureVersion || loaded.status == DocumentStatus::IoError) {
        roots.clear();
        return loaded; // escrito por un editor más nuevo o ilegible por el sistema: no se toca
      }
      roots = loaded ? ReadRoots(data, problems) : std::vector<RootEntry>();
      if (!loaded) {
        data = nlohmann::json::object(); // dañado: se empieza de cero y Save aparta el original antes de escribir
      }
      if (!change(roots)) {
        return loaded.status == DocumentStatus::Damaged ? loaded : DocumentResult{};
      }
      WriteRoots(roots, data);
      return document.Save(std::move(data));
    } catch (const AeProject::Failure &failure) {
      return {DocumentStatus::IoError, Describe(failure)};
    } catch (const std::exception &cause) {
      return {DocumentStatus::IoError, AeProject::Text::PathToUtf8(File()) + ": " + cause.what()};
    }
  }
} // namespace AeEditor
