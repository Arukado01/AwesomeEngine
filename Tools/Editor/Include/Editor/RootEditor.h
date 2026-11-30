#pragma once

#include <filesystem>
#include <optional>
#include <string>

// Editor de una raíz con el runner de AwesomeEditor.
namespace AeEditor {
  inline constexpr int ROOT_EDITOR_SCHEMA_VERSION = 1;
  inline constexpr const char *ROOT_EDITOR_FILE = "EditorAssets/project.json"; // junto al ejecutable, lo escribe ae_add_project
  inline constexpr int REOPEN_EXIT_CODE = 75; // código de «Compilar y reabrir» para que el gestor reabra
  inline constexpr const char *MANAGER_ARGUMENT = "--manager"; // seguido del proceso del gestor que lanzó al editor

  // Qué raíz abre el editor de un proyecto al arrancar.
  struct RootEditorInfo {
    std::filesystem::path root; // carpeta de la raíz, absoluta
    std::string project; // proyecto CMake, su editor es <project>_editor
  };

  // Lee el modo raíz, sin archivo es el gestor.
  std::optional<RootEditorInfo> ReadRootEditorInfo(const std::filesystem::path &file, std::string &problem);

  // Sesión propia del editor de raíz, aparte del gestor.
  std::filesystem::path RootSessionFile(const std::filesystem::path &home, const std::filesystem::path &root);

  // Proceso del gestor según los argumentos, 0 si ninguno.
  unsigned long ManagerFromArguments(int argc, const char *const *argv);
} // namespace AeEditor
