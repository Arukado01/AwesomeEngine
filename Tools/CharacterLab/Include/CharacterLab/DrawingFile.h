#pragma once

#include "CharacterLab/DrawingDocument.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Borradores de dibujo en JSON con capas PNG en Base64.
namespace AeCharacterLab {
  inline constexpr std::string_view DRAWING_FORMAT = "awesome-characterlab-drawing";
  inline constexpr int DRAWING_SCHEMA = 1;
  inline constexpr std::size_t MAX_DRAWING_NAME = 48;

  // Bytes canónicos, el mismo dibujo da lo mismo.
  std::optional<std::string> WriteDrawing(const DrawingDocument &document, std::string &problem);
  // Lectura estricta del dibujo.
  std::optional<DrawingDocument> ReadDrawing(std::string_view bytes, std::string &problem);

  // Carpeta drawings del proyecto, fuera de Content.
  std::filesystem::path DrawingsFolder(const std::filesystem::path &root, std::string_view project);
  // Nombre ASCII de hasta 48 y no reservado.
  bool ValidDrawingName(std::string_view name, std::string &problem);
  std::vector<std::string> ListDrawings(const std::filesystem::path &folder); // los nombres, sin «.json», ordenados
  // Escritura atómica con bloqueo y temporal.
  std::string SaveDrawing(const std::filesystem::path &file, const DrawingDocument &document);
  std::optional<DrawingDocument> LoadDrawing(const std::filesystem::path &file, std::string &problem);
} // namespace AeCharacterLab
