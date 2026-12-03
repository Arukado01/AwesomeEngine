#pragma once

#include "CharacterLab/ImportSheet.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Borradores de importación, JSON y PNG por hoja.
namespace AeCharacterLab {
  inline constexpr std::string_view IMPORT_FORMAT = "awesome-characterlab-import";
  inline constexpr int IMPORT_SCHEMA = 1;

  // Carpeta imports del proyecto, fuera de Content.
  std::filesystem::path ImportsFolder(const std::filesystem::path &root, std::string_view project);
  // Bytes canónicos con una celda por línea.
  std::optional<std::string> WriteImport(const ImportSheet &sheet, std::string &problem);
  // Lectura estricta contra su imagen.
  std::optional<ImportSheet> ReadImport(std::string_view bytes, Bitmap image, std::string_view sha256, std::string &problem);
  std::vector<std::string> ListImports(const std::filesystem::path &folder); // los nombres que tienen su .json y su .png, ordenados
  std::string SaveImport(const std::filesystem::path &folder, std::string_view name, const ImportSheet &sheet); // escribe el .json, vacío si salió bien
  std::optional<ImportSheet> LoadImport(const std::filesystem::path &folder, std::string_view name, std::string &problem);
} // namespace AeCharacterLab
