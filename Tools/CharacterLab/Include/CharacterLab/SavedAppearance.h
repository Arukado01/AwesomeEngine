#pragma once

#include "Graphics/Characters/CharacterAppearance.h"
#include "Graphics/Characters/CharacterCatalog2D.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Apariencias guardadas en slots de SaveManager.
namespace AeCharacterLab {
  inline constexpr std::string_view APPEARANCE_SLOT_PREFIX = "character-"; // character-<proyecto en minúsculas>-<nombre>
  inline constexpr int APPEARANCE_SLOT_VERSION = 1; // versión del sobre del slot

  // Clave del slot que lee el juego, o vacía.
  std::string AppearanceSlot(std::string_view project, std::string_view name, std::string &problem);
  std::filesystem::path AppearanceFile(const std::filesystem::path &root, std::string_view slot); // <raíz>/Content/Slots/<slot>.json
  std::filesystem::path AppearanceOriginals(const std::filesystem::path &root, std::string_view project); // .ae-characterlab/<ID>/appearances

  // Los nombres guardados de un proyecto, ordenados.
  std::vector<std::string> SavedAppearances(const std::filesystem::path &root, std::string_view project);

  // Apariencia leída de su slot, sin validar.
  struct SavedAppearance {
    std::string name;
    std::string slot;
    std::string bytes; // archivo leído para detectar cambios
    std::optional<CharacterAppearance> appearance;
    std::vector<std::string> problems; // por qué no se pudo leer
  };

  SavedAppearance OpenAppearance(const std::filesystem::path &root, std::string_view project, std::string_view name);

  // Guarda una apariencia validada, o dice por qué no.
  std::string SaveAppearance(const std::filesystem::path &root, std::string_view project, std::string_view name, const CharacterAppearance &validated,
                             bool replace);

  // Pasos de migración de todas las versiones del catálogo.
  std::vector<CharacterMigrationStep> CatalogMigrations(const std::filesystem::path &content, const CharacterCatalog2D &catalog, CharacterProblems &problems);

  // Migración propuesta con antes, después e informe.
  struct MigrationProposal {
    CharacterAppearance before;
    CharacterAppearance after;
    CharacterMigrationReport report;
  };

  // Migra una copia hasta la versión actual.
  std::optional<MigrationProposal> ProposeMigration(const std::filesystem::path &content, const CharacterCatalog2D &catalog, const CharacterAppearance &saved,
                                                    CharacterProblems &problems);

  // Aceptar la migración guarda antes el original.
  std::string AcceptMigration(const std::filesystem::path &root, std::string_view project, const SavedAppearance &source, const CharacterAppearance &migrated);
} // namespace AeCharacterLab
