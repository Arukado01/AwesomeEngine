#include "CharacterLab/Palette.h"
#include "CharacterLab/DrawingFile.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <sstream>

namespace AeCharacterLab {
  namespace {
    using Json = nlohmann::json;
    using OrderedJson = nlohmann::ordered_json;

    int HexValue(char c) {
      if (c >= '0' && c <= '9') {
        return c - '0';
      }
      const char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return lower >= 'a' && lower <= 'f' ? lower - 'a' + 10 : -1;
    }

    std::string_view Trim(std::string_view text) {
      while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
        text.remove_prefix(1);
      }
      while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
        text.remove_suffix(1);
      }
      return text;
    }

    // Las líneas de un texto, con su número desde 1; acepta finales LF y CRLF y quita el BOM de UTF-8.
    std::vector<std::pair<int, std::string_view>> Lines(std::string_view text) {
      if (text.starts_with("\xEF\xBB\xBF")) {
        text.remove_prefix(3);
      }
      std::vector<std::pair<int, std::string_view>> lines;
      int number = 0;
      while (!text.empty()) {
        const std::size_t end = text.find('\n');
        lines.push_back({++number, Trim(text.substr(0, end))});
        if (end == std::string_view::npos) {
          break;
        }
        text.remove_prefix(end + 1);
      }
      return lines;
    }

    std::optional<int> Byte(std::string_view token) {
      int value = -1;
      const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
      if (error != std::errc() || end != token.data() + token.size() || value < 0 || value > 255) {
        return std::nullopt;
      }
      return value;
    }
  } // namespace

  Palette DefaultPalette() {
    Palette palette{"Basica", {}};
    for (const char *hex : {"#000000", "#3b3b3b", "#7a7a7a", "#bfbfbf", "#ffffff", "#7a1e1e", "#d93636", "#f28c28", "#f2d230", "#2e6b34", "#5fbf4a",
                            "#1e3a7a", "#3a7bd9", "#8cc8f2", "#6b4226", "#f2c28c"}) {
      palette.colors.push_back(*ParseColor(hex));
    }
    return palette;
  }

  std::string FormatColor(Rgba color) {
    char text[10];
    std::snprintf(text, sizeof(text), "#%02x%02x%02x%02x", color.r, color.g, color.b, color.a);
    return text;
  }

  std::optional<Rgba> ParseColor(std::string_view text) {
    if (text.starts_with('#')) {
      text.remove_prefix(1);
    }
    if (text.size() != 6 && text.size() != 8) {
      return std::nullopt;
    }
    std::uint8_t channels[4] = {0, 0, 0, 255};
    for (std::size_t i = 0; i < text.size(); i += 2) {
      const int high = HexValue(text[i]);
      const int low = HexValue(text[i + 1]);
      if (high < 0 || low < 0) {
        return std::nullopt;
      }
      channels[i / 2] = static_cast<std::uint8_t>(high * 16 + low);
    }
    return Rgba{channels[0], channels[1], channels[2], channels[3]};
  }

  std::string WritePalette(const Palette &palette) {
    OrderedJson json;
    json["format"] = std::string(PALETTE_FORMAT);
    json["schemaVersion"] = PALETTE_SCHEMA;
    OrderedJson colors = OrderedJson::array();
    for (const Rgba color : palette.colors) {
      colors.push_back(FormatColor(color));
    }
    json["colors"] = std::move(colors);
    return json.dump(2) + "\n";
  }

  std::optional<Palette> ReadPalette(std::string_view bytes, std::string name, std::string &problem) {
    const Json json = Json::parse(bytes.begin(), bytes.end(), nullptr, false);
    if (json.is_discarded() || !json.is_object()) {
      problem = "not a JSON object";
      return std::nullopt;
    }
    if (!json.contains("format") || !json.at("format").is_string() || json.at("format").get<std::string>() != PALETTE_FORMAT) {
      problem = "not a CharacterLab palette: field 'format' must be \"" + std::string(PALETTE_FORMAT) + "\"";
      return std::nullopt;
    }
    if (!json.contains("schemaVersion") || !json.at("schemaVersion").is_number_integer()) {
      problem = "field 'schemaVersion' must be an integer";
      return std::nullopt;
    }
    const long long schema = json.at("schemaVersion").get<long long>();
    if (schema != PALETTE_SCHEMA) {
      problem = schema > PALETTE_SCHEMA ? "written by a newer CharacterLab (schemaVersion " + std::to_string(schema) + ")"
                                        : "schemaVersion " + std::to_string(schema) + " does not exist";
      return std::nullopt;
    }
    for (auto item = json.begin(); item != json.end(); ++item) {
      if (item.key() != "format" && item.key() != "schemaVersion" && item.key() != "colors") {
        problem = "unknown field '" + item.key() + "'";
        return std::nullopt;
      }
    }
    if (!json.contains("colors") || !json.at("colors").is_array()) {
      problem = "field 'colors' must be an array";
      return std::nullopt;
    }
    const Json &colors = json.at("colors");
    if (colors.size() > MAX_PALETTE_COLORS) {
      problem = "a palette has at most " + std::to_string(MAX_PALETTE_COLORS) + " colors, not " + std::to_string(colors.size());
      return std::nullopt;
    }
    Palette palette{std::move(name), {}};
    for (std::size_t i = 0; i < colors.size(); ++i) {
      const std::optional<Rgba> color = colors[i].is_string() && colors[i].get<std::string>().size() == 9 ? ParseColor(colors[i].get<std::string>()) : std::nullopt;
      if (!color) {
        problem = "colors[" + std::to_string(i) + "] must be \"#rrggbbaa\"";
        return std::nullopt;
      }
      palette.colors.push_back(*color);
    }
    return palette;
  }

  std::optional<Palette> ImportGpl(std::string_view text, std::string name, std::string &problem) {
    const auto lines = Lines(text);
    if (lines.empty() || lines.front().second != "GIMP Palette") {
      problem = "line 1: a GIMP palette starts with \"GIMP Palette\"";
      return std::nullopt;
    }
    Palette palette{std::move(name), {}};
    for (std::size_t i = 1; i < lines.size(); ++i) {
      const auto [number, line] = lines[i];
      if (line.empty() || line.starts_with('#') || line.starts_with("Name:") || line.starts_with("Columns:")) {
        continue;
      }
      // «R G B nombre»: tres enteros de 0 a 255 y, si hay, el nombre del color, que se descarta.
      std::istringstream fields{std::string(line)};
      std::string r, g, b;
      fields >> r >> g >> b;
      const std::optional<int> red = Byte(r), green = Byte(g), blue = Byte(b);
      if (!red || !green || !blue) {
        problem = "line " + std::to_string(number) + ": expected three values from 0 to 255";
        return std::nullopt;
      }
      if (palette.colors.size() == MAX_PALETTE_COLORS) {
        problem = "a palette has at most " + std::to_string(MAX_PALETTE_COLORS) + " colors";
        return std::nullopt;
      }
      palette.colors.push_back(Rgba{static_cast<std::uint8_t>(*red), static_cast<std::uint8_t>(*green), static_cast<std::uint8_t>(*blue), 255});
    }
    return palette;
  }

  std::optional<Palette> ImportHex(std::string_view text, std::string name, std::string &problem) {
    Palette palette{std::move(name), {}};
    for (const auto &[number, line] : Lines(text)) {
      if (line.empty()) {
        continue;
      }
      const std::optional<Rgba> color = ParseColor(line);
      if (!color) {
        problem = "line " + std::to_string(number) + ": expected a color like RRGGBB";
        return std::nullopt;
      }
      if (palette.colors.size() == MAX_PALETTE_COLORS) {
        problem = "a palette has at most " + std::to_string(MAX_PALETTE_COLORS) + " colors";
        return std::nullopt;
      }
      palette.colors.push_back(*color);
    }
    return palette;
  }

  std::string ExportGpl(const Palette &palette) {
    std::string text = "GIMP Palette\nName: " + palette.name + "\nColumns: 8\n#\n";
    for (const Rgba color : palette.colors) {
      char line[48];
      std::snprintf(line, sizeof(line), "%3d %3d %3d\t%s\n", color.r, color.g, color.b, FormatColor(color).substr(0, 7).c_str());
      text += line;
    }
    return text;
  }

  std::string ExportHex(const Palette &palette) {
    std::string text;
    for (const Rgba color : palette.colors) {
      text += FormatColor(color).substr(1, 6) + "\n";
    }
    return text;
  }

  std::filesystem::path PalettesFolder(const std::filesystem::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "palettes";
  }

  std::filesystem::path ExportsFolder(const std::filesystem::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "exports";
  }

  std::vector<std::string> ListPalettes(const std::filesystem::path &folder) { return ListDrawings(folder); } // mismas reglas de nombre y extensión

  std::string SavePalette(const std::filesystem::path &file, const Palette &palette) { return WriteAtomically(file, WritePalette(palette)); }

  std::optional<Palette> LoadPalette(const std::filesystem::path &file, std::string &problem) {
    std::optional<std::string> bytes;
    try {
      bytes = AeProject::Files::Read(file);
    } catch (const std::exception &cause) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + cause.what();
      return std::nullopt;
    }
    if (!bytes) {
      problem = AeProject::Text::PathToUtf8(file) + ": does not exist";
      return std::nullopt;
    }
    std::optional<Palette> palette = ReadPalette(*bytes, AeProject::Text::PathToUtf8(file.stem()), problem);
    if (!palette) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + problem;
    }
    return palette;
  }
} // namespace AeCharacterLab
