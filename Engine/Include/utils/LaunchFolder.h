#pragma once

#include <filesystem>

// Carpeta del ejecutable en marcha.
namespace LaunchFolder {
  std::filesystem::path Executable(); // ruta del ejecutable, vacía si no se sabe
  // Entra en la carpeta del ejecutable si tiene entry.
  bool EnterIfHolds(const std::filesystem::path &entry);
} // namespace LaunchFolder
