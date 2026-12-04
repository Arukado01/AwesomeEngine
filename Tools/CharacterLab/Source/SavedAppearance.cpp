#include "CharacterLab/SavedAppearance.h"

#include "Managers/SaveManager.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <exception>
#include <system_error>
#include <utility>

namespace AeCharacterLab {
  namespace {
    namespace fs = std::filesystem;
    constexpr std::size_t MAX_SLOT_LENGTH = 64; // el que admite SaveManager para el nombre de un slot
    constexpr int MAX_ORIGINALS = 1000; // copias de originales con el mismo nombre y versión antes de rendirse

    std::string Lower(std::string_view text) {
      std::string lower(text);
      std::ranges::transform(lower, lower.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
      return lower;
    }

    bool Alnum(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'); }

    // Los slots de un proyecto empiezan por «character-<proyecto en minúsculas>-»: un ID de juego no lleva guiones, así que no chocan.
    std::string Prefix(std::string_view project) { return std::string(APPEARANCE_SLOT_PREFIX) + Lower(project) + "-"; }

    // Una ruta relativa de un manifiesto, sin subir de carpeta ni empezar en la raíz del disco.
    bool Inside(std::string_view relative) {
      return !relative.empty() && relative.front() != '/' && relative.front() != '\\' && relative.find("..") == std::string_view::npos && relative.find(':') == std::string_view::npos;
    }
  } // namespace

  std::string AppearanceSlot(std::string_view project, std::string_view name, std::string &problem) {
    if (project.empty() || !std::ranges::all_of(project, Alnum)) {
      problem = "'" + std::string(project) + "' is not a project ID";
      return {};
    }
    const bool valid = !name.empty() && std::ranges::all_of(name, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; }) &&
                       name.front() != '-' && name.front() != '_';
    if (!valid) {
      problem = "the name '" + std::string(name) + "' must use lowercase letters, digits, '-' or '_' and start with a letter or a digit";
      return {};
    }
    const std::string prefix = Prefix(project);
    if (prefix.size() + name.size() > MAX_SLOT_LENGTH) {
      problem = "the name '" + std::string(name) + "' is too long: in " + std::string(project) + " it can have at most " + std::to_string(MAX_SLOT_LENGTH - prefix.size()) +
                " characters";
      return {};
    }
    return prefix + std::string(name);
  }

  fs::path AppearanceFile(const fs::path &root, std::string_view slot) { return root / "Content" / "Slots" / AeProject::Text::PathFromUtf8(std::string(slot) + ".json"); }

  fs::path AppearanceOriginals(const fs::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "appearances";
  }

  std::vector<std::string> SavedAppearances(const fs::path &root, std::string_view project) {
    std::vector<std::string> names;
    const std::string prefix = Prefix(project);
    const SaveManager saves(root / "Content");
    for (const std::string &slot : saves.Slots()) { // ya ordenados
      if (slot.size() > prefix.size() && slot.starts_with(prefix)) {
        names.push_back(slot.substr(prefix.size()));
      }
    }
    return names;
  }

  SavedAppearance OpenAppearance(const fs::path &root, std::string_view project, std::string_view name) {
    SavedAppearance saved;
    saved.name = name;
    std::string problem;
    saved.slot = AppearanceSlot(project, name, problem);
    if (saved.slot.empty()) {
      saved.problems.push_back(problem);
      return saved;
    }
    const fs::path file = AppearanceFile(root, saved.slot);
    try {
      saved.bytes = AeProject::Files::Read(file).value_or("");
    } catch (const std::exception &cause) {
      saved.problems.push_back(cause.what());
      return saved;
    }
    // El sobre lo lee SaveManager, como el juego; el documento, el Character System, que rechaza campos desconocidos.
    const SaveManager saves(root / "Content");
    const SlotDocument document = saves.ReadSlot(saved.slot, APPEARANCE_SLOT_VERSION);
    if (!document.result) {
      saved.problems.push_back(document.result.status == SaveStatus::Missing ? "there is no saved appearance '" + saved.name + "' in " + std::string(project)
                                                                             : document.result.message);
      return saved;
    }
    CharacterProblems problems;
    saved.appearance = CharacterAppearance::FromJson(document.data, AeProject::Text::PathToUtf8(file), problems);
    for (const CharacterProblem &read : problems) {
      saved.problems.push_back(DescribeCharacterProblem(read));
    }
    return saved;
  }

  std::string SaveAppearance(const fs::path &root, std::string_view project, std::string_view name, const CharacterAppearance &validated, bool replace) {
    std::string problem;
    const std::string slot = AppearanceSlot(project, name, problem);
    if (slot.empty()) {
      return problem;
    }
    std::error_code error;
    if (!replace && fs::exists(AppearanceFile(root, slot), error)) {
      return "there is already a saved appearance '" + std::string(name) + "' in " + std::string(project);
    }
    // Solo IDs lógicos (04 §3.2), en un slot de SaveManager: escritura atómica que nunca pisa un slot dañado o de una versión más nueva.
    SaveManager saves(root / "Content");
    const SaveResult result = saves.WriteSlot(slot, APPEARANCE_SLOT_VERSION, validated.ToJson());
    return result ? std::string() : result.message;
  }

  std::vector<CharacterMigrationStep> CatalogMigrations(const fs::path &content, const CharacterCatalog2D &catalog, CharacterProblems &problems) {
    std::vector<CharacterMigrationStep> steps;
    // El manifiesto vive en Characters/<dueño>/<versión>/<archivo>: las demás versiones son las carpetas hermanas con el mismo archivo.
    const std::string &manifest = catalog.Reference().manifest;
    const std::size_t last = manifest.rfind('/');
    const std::size_t parent = last == std::string::npos || last == 0 ? std::string::npos : manifest.rfind('/', last - 1);
    if (parent == std::string::npos) {
      return steps;
    }
    const fs::path owner = content / AeProject::Text::PathFromUtf8(manifest.substr(0, parent));
    const fs::path file = AeProject::Text::PathFromUtf8(manifest.substr(last + 1));
    std::vector<fs::path> folders;
    std::error_code error;
    for (const fs::directory_entry &entry : fs::directory_iterator(owner, error)) {
      std::error_code kind;
      if (entry.is_directory(kind) && !AeProject::Files::IsLink(entry.path())) {
        folders.push_back(entry.path());
      }
    }
    std::ranges::sort(folders);
    for (const fs::path &folder : folders) {
      const std::optional<std::string> bytes = AeProject::Files::Read(folder / file);
      const nlohmann::json json = bytes ? nlohmann::json::parse(*bytes, nullptr, false) : nlohmann::json();
      const bool ours = json.is_object() && json.contains("catalogId") && json["catalogId"] == catalog.Model().CatalogId();
      if (!ours || !json.contains("migrations") || !json["migrations"].is_array()) {
        continue;
      }
      for (const nlohmann::json &entry : json["migrations"]) {
        if (!entry.is_string() || !Inside(entry.get<std::string>())) {
          continue;
        }
        const fs::path path = folder / AeProject::Text::PathFromUtf8(entry.get<std::string>());
        const std::optional<std::string> text = AeProject::Files::Read(path);
        const nlohmann::json step = text ? nlohmann::json::parse(*text, nullptr, false) : nlohmann::json();
        if (std::optional<CharacterMigrationStep> read = ReadCharacterMigration(step, AeProject::Text::PathToUtf8(path), problems)) {
          steps.push_back(std::move(*read));
        }
      }
    }
    return steps;
  }

  std::optional<MigrationProposal> ProposeMigration(const fs::path &content, const CharacterCatalog2D &catalog, const CharacterAppearance &saved,
                                                    CharacterProblems &problems) {
    MigrationProposal proposal;
    proposal.before = saved;
    // Un paso dañado de otra versión solo cuenta si la ruta lo necesitaba: sus problemas se dicen si la migración falla.
    CharacterProblems reading;
    std::vector<CharacterMigrationStep> steps;
    try {
      steps = CatalogMigrations(content, catalog, reading);
    } catch (const std::exception &cause) {
      problems.push_back({"io-error", catalog.Identity(), "", "migrations", "", cause.what()});
      return std::nullopt;
    }
    std::optional<CharacterAppearance> after = MigrateCharacterAppearance(saved, steps, catalog.Model(), proposal.report, problems);
    if (!after) {
      problems.insert(problems.end(), reading.begin(), reading.end());
      return std::nullopt;
    }
    proposal.after = std::move(*after);
    return proposal;
  }

  std::string AcceptMigration(const fs::path &root, std::string_view project, const SavedAppearance &source, const CharacterAppearance &migrated) {
    if (source.slot.empty() || !source.appearance) {
      return "open a saved appearance first";
    }
    try {
      // La fuente tiene que seguir en la revisión que se leyó (04 §6.3): si otro escritor la cambió, se vuelve a abrir.
      const std::optional<std::string> now = AeProject::Files::Read(AppearanceFile(root, source.slot));
      if (!now || *now != source.bytes) {
        return "the saved appearance '" + source.name + "' changed since it was opened; open it again";
      }
      // El original queda tal cual fuera de Content/; una copia anterior con otros bytes no se sobrescribe.
      const fs::path folder = AppearanceOriginals(root, project);
      const std::string base = source.name + "@" + source.appearance->catalogVersion;
      fs::path original = folder / AeProject::Text::PathFromUtf8(base + ".json");
      for (int i = 2; AeProject::Files::Read(original).value_or(source.bytes) != source.bytes; ++i) {
        if (i > MAX_ORIGINALS) {
          return AeProject::Text::PathToUtf8(folder) + ": too many copies of the original of '" + source.name + "'";
        }
        original = folder / AeProject::Text::PathFromUtf8(base + "-" + std::to_string(i) + ".json");
      }
      AeProject::Files::Write(original, source.bytes);
    } catch (const std::exception &cause) {
      return std::string("the original could not be kept: ") + cause.what();
    }
    return SaveAppearance(root, project, source.name, migrated, true);
  }
} // namespace AeCharacterLab
