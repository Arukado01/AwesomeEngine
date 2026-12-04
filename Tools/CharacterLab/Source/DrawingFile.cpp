#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Base64.h"

#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <SFML/Graphics/Image.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <limits>
#include <set>
#include <span>
#include <string_view>
#include <utility>

namespace AeCharacterLab {
  namespace {
    using Json = nlohmann::json;
    using OrderedJson = nlohmann::ordered_json;

    constexpr std::array<std::uint8_t, 8> PNG_SIGNATURE = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    constexpr std::chrono::milliseconds LOCK_WAIT{2000}; // otro editor guardando el mismo dibujo: se espera poco

    // Campos exactos de un objeto: ni falta ninguno ni sobra otro.
    bool ExactFields(const Json &object, std::initializer_list<std::string_view> fields, const std::string &where, std::string &problem) {
      for (std::string_view field : fields) {
        if (!object.contains(std::string(field))) {
          problem = where + "field '" + std::string(field) + "' is missing";
          return false;
        }
      }
      for (auto item = object.begin(); item != object.end(); ++item) {
        if (std::ranges::find(fields, std::string_view(item.key())) == fields.end()) {
          problem = where + "unknown field '" + item.key() + "'";
          return false;
        }
      }
      return true;
    }

    bool ReadInt(const Json &object, std::string_view field, const std::string &where, int &value, std::string &problem) {
      const Json &item = object.at(std::string(field));
      if (!item.is_number_integer() || item.get<long long>() < std::numeric_limits<int>::min() || item.get<long long>() > std::numeric_limits<int>::max()) {
        problem = where + "field '" + std::string(field) + "' must be an integer";
        return false;
      }
      value = static_cast<int>(item.get<long long>());
      return true;
    }

    bool ReadBool(const Json &object, std::string_view field, const std::string &where, bool &value, std::string &problem) {
      const Json &item = object.at(std::string(field));
      if (!item.is_boolean()) {
        problem = where + "field '" + std::string(field) + "' must be true or false";
        return false;
      }
      value = item.get<bool>();
      return true;
    }

    // PNG en memoria de una capa: lo escribe SFML con stb_image_write, cuyos bytes solo dependen de los píxeles.
    std::optional<std::string> EncodePng(const Bitmap &pixels) {
      const sf::Image image(sf::Vector2u(static_cast<unsigned>(pixels.Width()), static_cast<unsigned>(pixels.Height())), pixels.Bytes());
      const std::optional<std::vector<std::uint8_t>> png = image.saveToMemory("png");
      if (!png) {
        return std::nullopt;
      }
      return EncodeBase64(*png);
    }

    std::optional<Bitmap> DecodePng(const std::string &text, int width, int height, const std::string &where, std::string &problem) {
      const std::optional<std::vector<std::uint8_t>> bytes = DecodeBase64(text);
      if (!bytes) {
        problem = where + "field 'png' is not valid Base64";
        return std::nullopt;
      }
      if (bytes->size() < PNG_SIGNATURE.size() || !std::equal(PNG_SIGNATURE.begin(), PNG_SIGNATURE.end(), bytes->begin())) {
        problem = where + "field 'png' does not hold a PNG image";
        return std::nullopt;
      }
      sf::Image image;
      if (!image.loadFromMemory(bytes->data(), bytes->size())) {
        problem = where + "field 'png' holds a damaged PNG image";
        return std::nullopt;
      }
      const sf::Vector2u size = image.getSize();
      if (size.x != static_cast<unsigned>(width) || size.y != static_cast<unsigned>(height)) {
        problem = where + "its PNG is " + std::to_string(size.x) + "x" + std::to_string(size.y) + ", not the canvas " + std::to_string(width) + "x" +
                  std::to_string(height);
        return std::nullopt;
      }
      Bitmap pixels(width, height);
      const std::uint8_t *source = image.getPixelsPtr();
      std::copy(source, source + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, reinterpret_cast<std::uint8_t *>(pixels.Data()));
      return pixels;
    }

    std::string Lower(std::string_view text) {
      std::string lower(text);
      std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return lower;
    }
  } // namespace

  DrawingSnapshot Snapshot(const DrawingDocument &document) {
    return DrawingSnapshot{document.Width(), document.Height(), document.Mirror(), document.Active(), document.Layers().Layers()};
  }

  std::optional<std::string> LayerPngCache::Encode(const Layer &layer) {
    if (!layer.pixels) {
      return std::nullopt;
    }
    if (const auto found = entries_.find(layer.id); found != entries_.end() && found->second.pixels == layer.pixels) {
      return found->second.png;
    }
    std::optional<std::string> png = EncodePng(*layer.pixels);
    if (png) {
      entries_[layer.id] = Entry{layer.pixels, *png};
      ++encoded_;
    }
    return png;
  }

  void LayerPngCache::Keep(const std::vector<Layer> &layers) {
    std::erase_if(entries_, [&](const auto &entry) { return std::ranges::none_of(layers, [&](const Layer &layer) { return layer.id == entry.first; }); });
  }

  std::optional<std::string> WriteDrawing(const DrawingDocument &document, std::string &problem) { return WriteDrawing(Snapshot(document), problem); }

  std::optional<std::string> WriteDrawing(const DrawingSnapshot &drawing, std::string &problem, LayerPngCache *cache) {
    OrderedJson json;
    json["format"] = std::string(DRAWING_FORMAT);
    json["schemaVersion"] = DRAWING_SCHEMA;
    json["width"] = drawing.width;
    json["height"] = drawing.height;
    const Symmetry &mirror = drawing.symmetry;
    OrderedJson symmetry;
    symmetry["horizontal"] = mirror.horizontal;
    symmetry["vertical"] = mirror.vertical;
    symmetry["axisX2"] = mirror.axisX2;
    symmetry["axisY2"] = mirror.axisY2;
    json["symmetry"] = std::move(symmetry);
    json["active"] = drawing.active;
    OrderedJson layers = OrderedJson::array();
    if (cache != nullptr) {
      cache->Keep(drawing.layers);
    }
    for (const Layer &layer : drawing.layers) {
      const std::optional<std::string> png = cache != nullptr ? cache->Encode(layer) : (layer.pixels ? EncodePng(*layer.pixels) : std::nullopt);
      if (!png) {
        problem = "layer " + std::to_string(layer.id) + ": its image could not be encoded as PNG";
        return std::nullopt;
      }
      OrderedJson entry;
      entry["id"] = layer.id;
      entry["name"] = layer.name;
      entry["visible"] = layer.visible;
      entry["locked"] = layer.locked;
      entry["opacity"] = layer.opacity;
      entry["png"] = *png;
      layers.push_back(std::move(entry));
    }
    json["layers"] = std::move(layers);
    return json.dump(2) + "\n";
  }

  std::optional<DrawingDocument> ReadDrawing(std::string_view bytes, std::string &problem) {
    const Json json = Json::parse(bytes.begin(), bytes.end(), nullptr, false);
    if (json.is_discarded() || !json.is_object()) {
      problem = "not a JSON object";
      return std::nullopt;
    }
    if (!json.contains("format") || !json.at("format").is_string() || json.at("format").get<std::string>() != DRAWING_FORMAT) {
      problem = "not a CharacterLab drawing: field 'format' must be \"" + std::string(DRAWING_FORMAT) + "\"";
      return std::nullopt;
    }
    if (!json.contains("schemaVersion") || !json.at("schemaVersion").is_number_integer()) {
      problem = "field 'schemaVersion' must be an integer";
      return std::nullopt;
    }
    const long long schema = json.at("schemaVersion").get<long long>();
    if (schema > DRAWING_SCHEMA) {
      problem = "written by a newer CharacterLab (schemaVersion " + std::to_string(schema) + "); this one reads " + std::to_string(DRAWING_SCHEMA);
      return std::nullopt;
    }
    if (schema != DRAWING_SCHEMA) {
      problem = "schemaVersion " + std::to_string(schema) + " does not exist";
      return std::nullopt;
    }
    if (!ExactFields(json, {"format", "schemaVersion", "width", "height", "symmetry", "active", "layers"}, "", problem)) {
      return std::nullopt;
    }
    int width = 0;
    int height = 0;
    int active = 0;
    if (!ReadInt(json, "width", "", width, problem) || !ReadInt(json, "height", "", height, problem) || !ReadInt(json, "active", "", active, problem)) {
      return std::nullopt;
    }
    if (width < 1 || height < 1 || width > MAX_SIDE || height > MAX_SIDE) {
      problem = "the canvas must be between 1x1 and " + std::to_string(MAX_SIDE) + "x" + std::to_string(MAX_SIDE) + " pixels, not " +
                std::to_string(width) + "x" + std::to_string(height);
      return std::nullopt; // antes de decodificar ninguna imagen
    }
    DrawingDocument::State state;
    state.layers = LayerStack(width, height);
    state.active = active < 0 ? 0 : static_cast<LayerId>(active);
    const Json &symmetry = json.at("symmetry");
    if (!symmetry.is_object()) {
      problem = "field 'symmetry' must be an object";
      return std::nullopt;
    }
    if (!ExactFields(symmetry, {"horizontal", "vertical", "axisX2", "axisY2"}, "symmetry: ", problem) ||
        !ReadBool(symmetry, "horizontal", "symmetry: ", state.symmetry.horizontal, problem) ||
        !ReadBool(symmetry, "vertical", "symmetry: ", state.symmetry.vertical, problem) ||
        !ReadInt(symmetry, "axisX2", "symmetry: ", state.symmetry.axisX2, problem) ||
        !ReadInt(symmetry, "axisY2", "symmetry: ", state.symmetry.axisY2, problem)) {
      return std::nullopt;
    }
    const Json &layers = json.at("layers");
    if (!layers.is_array()) {
      problem = "field 'layers' must be an array";
      return std::nullopt;
    }
    if (layers.empty() || layers.size() > MAX_LAYERS) {
      problem = "a drawing has between 1 and " + std::to_string(MAX_LAYERS) + " layers, not " + std::to_string(layers.size());
      return std::nullopt;
    }
    for (std::size_t index = 0; index < layers.size(); ++index) {
      const Json &entry = layers[index];
      const std::string where = "layers[" + std::to_string(index) + "]: ";
      if (!entry.is_object()) {
        problem = where + "must be an object";
        return std::nullopt;
      }
      Layer header;
      int id = 0;
      if (!ExactFields(entry, {"id", "name", "visible", "locked", "opacity", "png"}, where, problem) || !ReadInt(entry, "id", where, id, problem) ||
          !ReadBool(entry, "visible", where, header.visible, problem) || !ReadBool(entry, "locked", where, header.locked, problem) ||
          !ReadInt(entry, "opacity", where, header.opacity, problem)) {
        return std::nullopt;
      }
      if (!entry.at("name").is_string() || !entry.at("png").is_string()) {
        problem = where + "fields 'name' and 'png' must be text";
        return std::nullopt;
      }
      if (id < 1) {
        problem = where + "field 'id' must be 1 or more";
        return std::nullopt;
      }
      header.id = static_cast<LayerId>(id);
      header.name = entry.at("name").get<std::string>();
      std::optional<Bitmap> pixels = DecodePng(entry.at("png").get<std::string>(), width, height, where, problem);
      if (!pixels) {
        return std::nullopt;
      }
      if (state.layers.Restore(std::move(header), std::move(*pixels)) == 0) {
        problem = where + "layer id " + std::to_string(id) + " is repeated";
        return std::nullopt;
      }
    }
    return DrawingDocument::FromState(std::move(state), problem);
  }

  std::filesystem::path DrawingsFolder(const std::filesystem::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "drawings";
  }

  bool ValidDrawingName(std::string_view name, std::string &problem) {
    const auto allowed = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_'; };
    if (name.empty() || name.size() > MAX_DRAWING_NAME || !std::ranges::all_of(name, allowed) || !std::isalnum(static_cast<unsigned char>(name.front()))) {
      problem = "a drawing name has 1 to " + std::to_string(MAX_DRAWING_NAME) + " ASCII letters, digits, '-' or '_' and starts with a letter or digit";
      return false;
    }
    // Nombres que Windows reserva para dispositivos, también con extensión: «nul.json» no es un archivo.
    static const std::set<std::string> RESERVED = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
                                                   "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
    if (RESERVED.contains(Lower(name))) {
      problem = "'" + std::string(name) + "' is a device name reserved by Windows";
      return false;
    }
    return true;
  }

  std::vector<std::string> ListDrawings(const std::filesystem::path &folder) {
    std::vector<std::string> names;
    std::error_code error;
    for (const std::filesystem::directory_entry &entry : std::filesystem::directory_iterator(folder, error)) {
      std::error_code kind;
      if (!entry.is_regular_file(kind) || entry.path().extension() != ".json") {
        continue; // los temporales (.tmp) y los bloqueos (.lock) de un guardado no son dibujos
      }
      const std::string name = AeProject::Text::PathToUtf8(entry.path().stem());
      std::string ignored;
      if (ValidDrawingName(name, ignored)) {
        names.push_back(name);
      }
    }
    std::ranges::sort(names, [](const std::string &a, const std::string &b) {
      const std::string la = Lower(a);
      const std::string lb = Lower(b);
      return la != lb ? la < lb : a < b; // sin distinguir mayúsculas, y estable si solo difieren en ellas
    });
    return names;
  }

  std::string SaveDrawing(const std::filesystem::path &file, const DrawingDocument &document) { return SaveDrawing(file, Snapshot(document)); }

  std::string SaveDrawing(const std::filesystem::path &file, const DrawingSnapshot &drawing, LayerPngCache *cache) {
    std::string problem;
    const std::optional<std::string> bytes = WriteDrawing(drawing, problem, cache);
    if (!bytes) {
      return AeProject::Text::PathToUtf8(file) + ": " + problem;
    }
    return WriteAtomically(file, *bytes);
  }

  std::string WriteAtomically(const std::filesystem::path &file, std::string_view bytes) {
    try {
      // El bloqueo cubre el temporal y el renombrado, como Storage::Replace del editor: dos escritores no comparten el .tmp.
      std::filesystem::path lock = file;
      lock += ".lock";
      const AeProject::Files::ExclusiveLock guard(lock, "characterlab file", LOCK_WAIT);
      std::filesystem::path temporary = file;
      temporary += ".tmp";
      AeProject::Files::Write(temporary, bytes);
      AeProject::Files::Replace(temporary, file); // un lector ve el archivo anterior o el nuevo, nunca medio
      return {};
    } catch (const AeProject::Failure &failure) {
      std::string text;
      for (const AeProject::Problem &item : failure.Problems()) {
        text += (text.empty() ? "" : "; ") + AeProject::Format(item);
      }
      return text.empty() ? AeProject::Text::PathToUtf8(file) + ": " + failure.what() : text;
    } catch (const std::exception &cause) {
      return AeProject::Text::PathToUtf8(file) + ": " + cause.what();
    }
  }

  std::optional<Bitmap> ReadPng(const std::filesystem::path &file, std::string &problem) {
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
    std::string reason;
    std::optional<Bitmap> pixels = ReadPngBytes(*bytes, reason);
    if (!pixels) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + reason;
    }
    return pixels;
  }

  std::optional<Bitmap> ReadPngBytes(std::string_view bytes, std::string &problem) {
    if (bytes.size() < PNG_SIGNATURE.size() || !std::equal(PNG_SIGNATURE.begin(), PNG_SIGNATURE.end(), reinterpret_cast<const std::uint8_t *>(bytes.data()))) {
      problem = "not a PNG image";
      return std::nullopt;
    }
    sf::Image image;
    if (!image.loadFromMemory(bytes.data(), bytes.size())) {
      problem = "damaged PNG image";
      return std::nullopt;
    }
    const sf::Vector2u size = image.getSize();
    if (size.x == 0 || size.y == 0 || size.x > MAX_IMPORT_SIDE || size.y > MAX_IMPORT_SIDE) {
      problem = std::to_string(size.x) + "x" + std::to_string(size.y) + " is outside 1x1 to " + std::to_string(MAX_IMPORT_SIDE) + "x" +
                std::to_string(MAX_IMPORT_SIDE);
      return std::nullopt;
    }
    Bitmap pixels(static_cast<int>(size.x), static_cast<int>(size.y));
    const std::uint8_t *source = image.getPixelsPtr();
    std::copy(source, source + static_cast<std::size_t>(size.x) * size.y * 4, reinterpret_cast<std::uint8_t *>(pixels.Data()));
    return pixels;
  }

  std::string WritePng(const std::filesystem::path &file, const Bitmap &image) {
    const std::optional<std::string> bytes = PngBytes(image);
    if (!bytes) {
      return AeProject::Text::PathToUtf8(file) + ": the image could not be encoded as PNG";
    }
    return WriteAtomically(file, *bytes);
  }

  std::optional<std::string> PngBytes(const Bitmap &image) {
    if (image.Width() < 1 || image.Height() < 1) {
      return std::nullopt;
    }
    // SFML lo escribe con stb_image_write: los bytes solo dependen de los píxeles.
    const sf::Image png(sf::Vector2u(static_cast<unsigned>(image.Width()), static_cast<unsigned>(image.Height())), image.Bytes());
    const std::optional<std::vector<std::uint8_t>> bytes = png.saveToMemory("png");
    if (!bytes) {
      return std::nullopt;
    }
    return std::string(reinterpret_cast<const char *>(bytes->data()), bytes->size());
  }

  std::string FileStem(const std::filesystem::path &file, std::size_t limit) {
    // Letras de U+00C0 a U+00FF sin tilde ni diéresis («Cañón» da «Canon»); × y ÷ no son letras.
    static constexpr std::string_view LATIN1 = "AAAAAAACEEEEIIIIDNOOOOO_OUUUUYTsaaaaaaaceeeeiiiidnooooo_ouuuuyty";
    static_assert(LATIN1.size() == 64);
    const std::string text = AeProject::Text::PathToUtf8(file.stem());
    std::string stem;
    for (std::size_t i = 0; i < text.size(); ++i) {
      const unsigned char c = static_cast<unsigned char>(text[i]);
      const unsigned char next = i + 1 < text.size() ? static_cast<unsigned char>(text[i + 1]) : static_cast<unsigned char>(0);
      if (c == 0xC3 && (next & 0xC0) == 0x80) {
        stem += LATIN1[static_cast<std::size_t>(next - 0x80)];
        ++i;
      } else if ((c & 0xC0) == 0x80) {
        continue; // resto de un carácter de varios bytes: su primer byte ya dejó un «_»
      } else {
        const bool allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        stem += allowed ? static_cast<char>(c) : '_'; // espacios, signos y otras letras pasan a un «_»: el nombre sigue siendo reconocible
      }
    }
    while (!stem.empty() && !std::isalnum(static_cast<unsigned char>(stem.front()))) {
      stem.erase(stem.begin());
    }
    stem.resize(std::min(stem.size(), limit));
    std::string ignored;
    return stem.empty() || !ValidDrawingName(stem, ignored) ? std::string("Imagen") : stem;
  }

  std::optional<DrawingDocument> LoadDrawing(const std::filesystem::path &file, std::string &problem) {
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
    std::optional<DrawingDocument> document = ReadDrawing(*bytes, problem);
    if (!document) {
      problem = AeProject::Text::PathToUtf8(file) + ": " + problem;
    }
    return document;
  }
} // namespace AeCharacterLab
