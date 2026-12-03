#pragma once

#include "CharacterLab/ImportSheet.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Borradores de la mesa de importación (Docs 04 §6.1): un JSON por hoja y, al lado, el PNG importado tal cual, dentro de la raíz.
namespace AeCharacterLab {
  inline constexpr std::string_view IMPORT_FORMAT = "awesome-characterlab-import";
  inline constexpr int IMPORT_SCHEMA = 1;

  // Carpeta de las hojas de un proyecto: <raíz>/Games/Projects/.ae-characterlab/<ID>/imports/, fuera de Content/.
  std::filesystem::path ImportsFolder(const std::filesystem::path &root, std::string_view project);
  // Bytes canónicos: claves en orden fijo y una celda por línea. La misma hoja da los mismos bytes.
  std::optional<std::string> WriteImport(const ImportSheet &sheet, std::string &problem);
  // Lectura estricta contra su imagen: formato, versión, campos conocidos, la huella del PNG y la hoja entera.
  std::optional<ImportSheet> ReadImport(std::string_view bytes, Bitmap image, std::string_view sha256, std::string &problem);
  std::vector<std::string> ListImports(const std::filesystem::path &folder); // los nombres que tienen su .json y su .png, ordenados
  std::string SaveImport(const std::filesystem::path &folder, std::string_view name, const ImportSheet &sheet); // escribe el .json; vacío si salió bien
  std::optional<ImportSheet> LoadImport(const std::filesystem::path &folder, std::string_view name, std::string &problem);
} // namespace AeCharacterLab
