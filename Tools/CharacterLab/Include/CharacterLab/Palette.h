#pragma once

#include "CharacterLab/Bitmap.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Paletas de color de un proyecto (Docs 04 §9.1): se crean, se clonan, se importan y se exportan; los dibujos las comparten.
namespace AeCharacterLab {
  inline constexpr std::string_view PALETTE_FORMAT = "awesome-characterlab-palette";
  inline constexpr int PALETTE_SCHEMA = 1;
  inline constexpr std::size_t MAX_PALETTE_COLORS = 256;

  struct Palette {
    std::string name; // el del archivo, con las reglas de los nombres de dibujo
    std::vector<Rgba> colors;

    bool operator==(const Palette &) const = default;
  };

  Palette DefaultPalette(); // dieciséis colores de partida para un proyecto que aún no tiene paletas
  std::string FormatColor(Rgba color); // "#rrggbbaa" en minúsculas
  std::optional<Rgba> ParseColor(std::string_view text); // "#rrggbb" o "#rrggbbaa"; sin «#» también

  std::string WritePalette(const Palette &palette); // bytes canónicos, como los borradores
  std::optional<Palette> ReadPalette(std::string_view bytes, std::string name, std::string &problem); // estricta
  std::optional<Palette> ImportGpl(std::string_view text, std::string name, std::string &problem); // paleta de GIMP, Aseprite o Krita
  std::optional<Palette> ImportHex(std::string_view text, std::string name, std::string &problem); // un color RRGGBB por línea
  std::string ExportGpl(const Palette &palette); // sin alfa: el formato no lo guarda
  std::string ExportHex(const Palette &palette);

  std::filesystem::path PalettesFolder(const std::filesystem::path &root, std::string_view project); // .ae-characterlab/<ID>/palettes
  std::filesystem::path ExportsFolder(const std::filesystem::path &root, std::string_view project); // .ae-characterlab/<ID>/exports
  std::vector<std::string> ListPalettes(const std::filesystem::path &folder);
  std::string SavePalette(const std::filesystem::path &file, const Palette &palette); // atómico; vacío si salió bien
  std::optional<Palette> LoadPalette(const std::filesystem::path &file, std::string &problem);
} // namespace AeCharacterLab
