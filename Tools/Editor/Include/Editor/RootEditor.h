#pragma once

#include <filesystem>
#include <optional>
#include <string>

// El editor de una raíz (<proyecto>_editor, Docs 12 §4): el mismo runner que AwesomeEditor, con las escenas del proyecto.
namespace AeEditor {
  inline constexpr int ROOT_EDITOR_SCHEMA_VERSION = 1;
  inline constexpr const char *ROOT_EDITOR_FILE = "EditorAssets/project.json"; // junto al ejecutable; lo escribe ae_add_project

  // Qué raíz abre el editor de un proyecto al arrancar.
  struct RootEditorInfo {
    std::filesystem::path root; // carpeta de la raíz, absoluta
    std::string project; // nombre del proyecto de CMake: su editor es <project>_editor
  };

  // Lee el archivo de modo raíz. Sin archivo devuelve vacío y deja problem vacío: ese ejecutable es el gestor.
  // Con un archivo que no sirve devuelve vacío y problem dice el archivo y la causa.
  std::optional<RootEditorInfo> ReadRootEditorInfo(const std::filesystem::path &file, std::string &problem);

  // Sesión del editor de una raíz, aparte de la del gestor: su distribución lleva la vista de juego y no deben pisarse.
  std::filesystem::path RootSessionFile(const std::filesystem::path &home, const std::filesystem::path &root);
} // namespace AeEditor
