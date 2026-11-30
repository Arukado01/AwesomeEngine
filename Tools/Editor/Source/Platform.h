#pragma once

#include <filesystem>
#include <optional>

// Lo que el editor pide al sistema y SFML no ofrece.
namespace AeEditor::Platform {
  std::optional<std::filesystem::path> Environment(const char *name); // variable de entorno, sin pasar por la página de códigos
  std::filesystem::path ExecutableDirectory(); // carpeta del ejecutable, vacía si el sistema no la da
  bool OpenFolder(const std::filesystem::path &folder); // la abre en el explorador, false si falla

  // El HWND en Windows, sin efecto en otros sistemas.
  bool IsMaximized(void *nativeWindow);
  void Maximize(void *nativeWindow);
} // namespace AeEditor::Platform
