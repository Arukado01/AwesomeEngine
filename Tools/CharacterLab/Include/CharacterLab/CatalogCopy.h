#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// Copias mínimas del catálogo para validar y publicar.
namespace AeCharacterLab {
  // Copia a content cada versión y sus importaciones.
  void CopyCatalogs(const std::filesystem::path &root, const std::vector<std::string> &manifests, const std::filesystem::path &content);

  // Manifiestos que nombra una lista imports.
  std::vector<std::string> ImportedManifests(std::string_view imports);
} // namespace AeCharacterLab
