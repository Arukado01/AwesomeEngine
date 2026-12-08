#pragma once

#include <filesystem>

// Dónde está el ejecutable en marcha. El motor busca Content/ en el directorio de trabajo: un juego que lo lleva al lado se sitúa en su carpeta al arrancar.
namespace LaunchFolder {
  std::filesystem::path Executable(); // la ruta absoluta del ejecutable en marcha; vacía si el sistema no la da
  // Pone el directorio de trabajo en la carpeta del ejecutable si en ella está entry, un nombre relativo a esa carpeta; false, sin cambiar nada, si no está o no se pudo.
  bool EnterIfHolds(const std::filesystem::path &entry);
} // namespace LaunchFolder
