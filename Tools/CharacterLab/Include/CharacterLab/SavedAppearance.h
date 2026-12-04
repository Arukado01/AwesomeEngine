#pragma once

#include "Graphics/Characters/CharacterAppearance.h"
#include "Graphics/Characters/CharacterCatalog2D.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Apariencias guardadas (5C.2, Docs 04 §6.2 paso 10 y R38): el documento de 04 §3.2 en un slot de SaveManager de la raíz, por proyecto y nombre.
namespace AeCharacterLab {
  inline constexpr std::string_view APPEARANCE_SLOT_PREFIX = "character-"; // character-<proyecto en minúsculas>-<nombre>
  inline constexpr int APPEARANCE_SLOT_VERSION = 1; // versión del sobre del slot; el documento lleva además su schemaVersion

  // La clave del slot que el juego lee con su SaveManager; vacía si el nombre no vale para ese proyecto, con la causa en problem.
  std::string AppearanceSlot(std::string_view project, std::string_view name, std::string &problem);
  std::filesystem::path AppearanceFile(const std::filesystem::path &root, std::string_view slot); // <raíz>/Content/Slots/<slot>.json
  std::filesystem::path AppearanceOriginals(const std::filesystem::path &root, std::string_view project); // .ae-characterlab/<ID>/appearances

  // Los nombres guardados de un proyecto, ordenados.
  std::vector<std::string> SavedAppearances(const std::filesystem::path &root, std::string_view project);

  // Una apariencia leída de su slot: el documento, aún sin validar con el catálogo, y los bytes que se leyeron.
  struct SavedAppearance {
    std::string name;
    std::string slot;
    std::string bytes; // el archivo tal como estaba: aceptar una migración comprueba que no cambió
    std::optional<CharacterAppearance> appearance;
    std::vector<std::string> problems; // por qué no se pudo leer
  };

  SavedAppearance OpenAppearance(const std::filesystem::path &root, std::string_view project, std::string_view name);

  // Guarda una apariencia ya validada; replace deja sustituir una que existe. Devuelve por qué no se pudo; vacío si se guardó.
  std::string SaveAppearance(const std::filesystem::path &root, std::string_view project, std::string_view name, const CharacterAppearance &validated,
                             bool replace);

  // Los pasos de migración de todas las versiones del catálogo que hay en Content/: cada versión publica solo los que llegan a ella.
  std::vector<CharacterMigrationStep> CatalogMigrations(const std::filesystem::path &content, const CharacterCatalog2D &catalog, CharacterProblems &problems);

  // Una migración propuesta: los valores de antes, los propuestos, ya validados con la versión actual, y el informe con los motivos.
  struct MigrationProposal {
    CharacterAppearance before;
    CharacterAppearance after;
    CharacterMigrationReport report;
  };

  // Migra una copia de la guardada hasta la versión del catálogo (04 §6.3); vacío, con los problemas, si no hay una única ruta válida.
  std::optional<MigrationProposal> ProposeMigration(const std::filesystem::path &content, const CharacterCatalog2D &catalog, const CharacterAppearance &saved,
                                                    CharacterProblems &problems);

  // Aceptarla: si el slot sigue con los bytes leídos, copia el original en .ae-characterlab/<ID>/appearances/ y guarda la migrada en el slot.
  std::string AcceptMigration(const std::filesystem::path &root, std::string_view project, const SavedAppearance &source, const CharacterAppearance &migrated);
} // namespace AeCharacterLab
