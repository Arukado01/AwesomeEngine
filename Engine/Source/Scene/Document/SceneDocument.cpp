#include "Scene/Document/SceneDocument.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <numeric>
#include <set>
#include <system_error>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace {
  namespace fs = std::filesystem;
  using Json = nlohmann::json;
  using Ordered = nlohmann::ordered_json;
  using Problem = SceneDocument::Problem;
  using Problems = SceneDocument::Problems;

  constexpr int MAX_PIXEL = 65536; // recortes y cuadros de una textura, en píxeles
  constexpr int MAX_FRAMES = 4096; // cuadros de un clip y columnas de una hoja
  constexpr int MAX_GRID = 4096; // paso de la rejilla del editor
  constexpr double MAX_FPS = 240;
  constexpr double MAX_ROTATION = 360; // un giro se escribe entre -360 y 360 grados
  constexpr double MAX_VOLUME = 100;
  constexpr std::size_t NONE = static_cast<std::size_t>(-1);

  // Nombres de dispositivo de Windows: un nivel con ese nombre no podría tener archivo.
  constexpr std::array<std::string_view, 22> DEVICE_NAMES = {"CON",  "PRN",  "AUX",  "NUL",  "COM1", "COM2", "COM3", "COM4",
                                                             "COM5", "COM6", "COM7", "COM8", "COM9", "LPT1", "LPT2", "LPT3",
                                                             "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};

  void Report(Problems &problems, std::string code, const std::string &file, std::string field, std::string detail, bool warning = false) {
    problems.push_back({std::move(code), file, std::move(field), std::move(detail), warning});
  }

  std::string Join(const std::string &prefix, std::string_view key) { return prefix.empty() ? std::string(key) : prefix + "." + std::string(key); }

  std::string Index(const std::string &field, std::size_t index) { return field + "[" + std::to_string(index) + "]"; }

  bool IsAsciiLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

  bool IsAsciiDigit(char c) { return c >= '0' && c <= '9'; }

  // UTF-8 bien formado, sin sustitutos ni formas largas: lo que no lo es no se puede escribir en JSON.
  bool IsUtf8(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size()) {
      const auto lead = static_cast<unsigned char>(text[i]);
      if (lead < 0x80) {
        ++i;
        continue;
      }
      std::size_t extra = 0; // bytes de continuación
      char32_t minimum = 0; // menor punto de código que necesita esa longitud
      if ((lead & 0xE0) == 0xC0) {
        extra = 1;
        minimum = 0x80;
      } else if ((lead & 0xF0) == 0xE0) {
        extra = 2;
        minimum = 0x800;
      } else if ((lead & 0xF8) == 0xF0) {
        extra = 3;
        minimum = 0x10000;
      } else {
        return false;
      }
      char32_t code = lead & (0x3F >> extra); // bits de datos del primer byte
      if (i + extra >= text.size()) {
        return false;
      }
      for (std::size_t k = 1; k <= extra; ++k) {
        const auto next = static_cast<unsigned char>(text[i + k]);
        if ((next & 0xC0) != 0x80) {
          return false;
        }
        code = (code << 6) | (next & 0x3F);
      }
      if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
        return false;
      }
      i += extra + 1;
    }
    return true;
  }

  // Un carácter de control no cabe en un nombre, un texto de parámetro ni una ruta.
  bool HasControl(std::string_view text) {
    return std::ranges::any_of(text, [](char c) {
      const auto byte = static_cast<unsigned char>(c);
      return byte < 0x20 || byte == 0x7F;
    });
  }

  // Código y causa de una ruta de recurso que no vale, relativa a folder; vacíos si vale.
  std::pair<std::string, std::string> CheckPath(std::string_view path, std::string_view folder) {
    if (path.empty() || path.size() > SceneDocument::MAX_PATH) {
      return {"invalid-path", "must be a path of 1 to 240 bytes"};
    }
    if (!IsUtf8(path)) {
      return {"invalid-path", "is not valid UTF-8"};
    }
    if (path.find('\\') != std::string_view::npos) {
      return {"invalid-path", "must use '/' as separator"};
    }
    if (path.front() == '/' || path.find(':') != std::string_view::npos) {
      return {"path-outside-content", "must be relative to " + std::string(folder) + ", without a root or a drive"};
    }
    std::size_t start = 0;
    while (start <= path.size()) {
      const std::size_t end = std::min(path.find('/', start), path.size());
      const std::string_view part = path.substr(start, end - start);
      if (part == "..") {
        return {"path-outside-content", "must not leave " + std::string(folder) + " with '..'"};
      }
      if (part.empty() || part == ".") {
        return {"invalid-path", "must not have empty or '.' components"};
      }
      if (HasControl(part) || part.find_first_of("*?\"<>|") != std::string_view::npos) {
        return {"invalid-path", "has a character that a file name cannot have"};
      }
      start = end + 1;
    }
    return {};
  }

  // Número estable: un valor entero se escribe sin decimales y -0 como 0; el resto, con la forma más corta que se relee igual.
  Ordered Number(double value) {
    if (value == 0) {
      return 0;
    }
    if (std::isfinite(value) && std::trunc(value) == value && std::fabs(value) < 9007199254740992.0) {
      return static_cast<std::int64_t>(value);
    }
    return value;
  }

  std::string Format(double value) { return Number(value).dump(); }

  template <std::size_t N> Ordered Numbers(const std::array<double, N> &values) {
    Ordered list = Ordered::array();
    for (const double value : values) {
      list.push_back(Number(value));
    }
    return list;
  }

  template <std::size_t N> Ordered Integers(const std::array<int, N> &values) {
    Ordered list = Ordered::array();
    for (const int value : values) {
      list.push_back(value);
    }
    return list;
  }

  // Objetos en varias líneas y listas de valores simples en una, como los descriptores de ae-project.
  void Pretty(const Ordered &value, std::size_t indent, std::string &out) {
    const std::string pad(indent + 2, ' ');
    if (value.is_object()) {
      if (value.empty()) {
        out += "{}";
        return;
      }
      out += "{\n";
      std::size_t index = 0;
      for (auto it = value.begin(); it != value.end(); ++it, ++index) {
        out += pad + Ordered(it.key()).dump(-1, ' ', false, Ordered::error_handler_t::replace) + ": ";
        Pretty(it.value(), indent + 2, out);
        out += index + 1 < value.size() ? ",\n" : "\n";
      }
      out += std::string(indent, ' ') + "}";
    } else if (value.is_array()) {
      if (std::ranges::none_of(value, [](const Ordered &item) { return item.is_structured(); })) {
        out += "[";
        for (std::size_t i = 0; i < value.size(); ++i) {
          out += (i > 0 ? ", " : "") + value[i].dump(-1, ' ', false, Ordered::error_handler_t::replace);
        }
        out += "]";
        return;
      }
      out += "[\n";
      for (std::size_t i = 0; i < value.size(); ++i) {
        out += pad;
        Pretty(value[i], indent + 2, out);
        out += i + 1 < value.size() ? ",\n" : "\n";
      }
      out += std::string(indent, ' ') + "]";
    } else {
      out += value.dump(-1, ' ', false, Ordered::error_handler_t::replace); // texto UTF-8 tal cual, sin escapar a \uXXXX
    }
  }

  // Nombre de cada tipo en el documento, en el orden de la variante.
  constexpr std::array<std::string_view, std::variant_size_v<SceneDocument::Component>> TYPE_NAMES = {
      "sprite", "animation", "collider", "audio", "camera", "marker", "behavior"};

  std::string_view TypeName(const SceneDocument::Component &component) { return TYPE_NAMES[component.index()]; }

  // Posición de un tipo de componente en la variante, calculada al compilar.
  template <class T, std::size_t I = 0> constexpr std::size_t ComponentIndex() {
    if constexpr (std::is_same_v<T, std::variant_alternative_t<I, SceneDocument::Component>>) {
      return I;
    } else {
      return ComponentIndex<T, I + 1>();
    }
  }

  // Cada componente con su tipo delante y sus campos en un orden fijo.
  struct ComponentJson {
    template <class T> static Ordered Start() {
      Ordered json = Ordered::object();
      json["type"] = TYPE_NAMES[ComponentIndex<T>()];
      return json;
    }

    Ordered operator()(const SceneDocument::Sprite &sprite) const {
      Ordered json = Start<SceneDocument::Sprite>();
      json["texture"] = sprite.texture;
      if (sprite.rect) {
        json["rect"] = Integers(*sprite.rect);
      }
      json["origin"] = Numbers(sprite.origin);
      json["color"] = Integers(sprite.color);
      json["visible"] = sprite.visible;
      return json;
    }

    Ordered operator()(const SceneDocument::Animation &animation) const {
      Ordered json = Start<SceneDocument::Animation>();
      json["first"] = animation.first;
      json["frames"] = animation.frames;
      json["fps"] = Number(animation.fps);
      json["columns"] = animation.columns;
      json["frameSize"] = Integers(animation.frameSize);
      json["mode"] = animation.mode == SceneDocument::Playback::Once ? "once" : "loop";
      json["autoplay"] = animation.autoplay;
      return json;
    }

    Ordered operator()(const SceneDocument::Collider &collider) const {
      Ordered json = Start<SceneDocument::Collider>();
      json["box"] = Numbers(collider.box);
      json["trigger"] = collider.trigger;
      return json;
    }

    Ordered operator()(const SceneDocument::Audio &audio) const {
      Ordered json = Start<SceneDocument::Audio>();
      json["sound"] = audio.sound;
      json["channel"] = audio.channel == SceneDocument::Channel::Music ? "music" : "effect";
      json["volume"] = Number(audio.volume);
      json["loop"] = audio.loop;
      json["autoplay"] = audio.autoplay;
      return json;
    }

    Ordered operator()(const SceneDocument::Camera &camera) const {
      Ordered json = Start<SceneDocument::Camera>();
      json["size"] = Numbers(camera.size);
      json["primary"] = camera.primary;
      return json;
    }

    Ordered operator()(const SceneDocument::Marker &marker) const {
      Ordered json = Start<SceneDocument::Marker>();
      json["kind"] = marker.kind;
      if (marker.box) {
        json["box"] = Numbers(*marker.box);
      }
      return json;
    }

    Ordered operator()(const SceneDocument::Behavior &behavior) const {
      Ordered json = Start<SceneDocument::Behavior>();
      json["id"] = behavior.id;
      Ordered params = Ordered::object();
      for (const auto &[name, value] : behavior.params) { // std::map: orden alfabético
        if (const bool *flag = std::get_if<bool>(&value)) {
          params[name] = *flag;
        } else if (const double *number = std::get_if<double>(&value)) {
          params[name] = Number(*number);
        } else {
          params[name] = std::get<std::string>(value);
        }
      }
      json["params"] = std::move(params);
      return json;
    }
  };

  // Forma de la versión 1: campos, tipos y valores representables; las reglas del formato las comprueba Validate.
  class Reader {
  public:
    Reader(const std::string &file, Problems &problems) : file_(file), problems_(problems) {}

    // Vacío si algo no tiene la forma de la versión 1: cualquier problema de lectura es un error.
    std::optional<SceneDocument> Document(const Json &json) {
      const std::size_t before = problems_.size();
      SceneDocument document;
      Unknown(json, {"schemaVersion", "name", "nextId", "grid", "layers", "objects"}, "");
      String(json, "name", true, "", document.name);
      Int(json, "nextId", true, "", document.nextId);
      Integers(json, "grid", false, "", document.grid);
      if (const Json *layers = List(json, "layers", true, "")) {
        for (std::size_t i = 0; i < layers->size(); ++i) {
          document.layers.push_back(ReadLayer((*layers)[i], Index("layers", i)));
        }
      }
      if (const Json *objects = List(json, "objects", true, "")) {
        for (std::size_t i = 0; i < objects->size(); ++i) {
          document.objects.push_back(ReadObject((*objects)[i], Index("objects", i)));
        }
      }
      if (problems_.size() != before) {
        return std::nullopt;
      }
      return document;
    }

  private:
    const std::string &file_;
    Problems &problems_;

    void Error(std::string code, std::string field, std::string detail) { Report(problems_, std::move(code), file_, std::move(field), std::move(detail)); }

    // Una clave que la versión 1 no conoce es un error de escritura: no debe pasar callada.
    void Unknown(const Json &object, std::initializer_list<std::string_view> known, const std::string &prefix) {
      for (const auto &item : object.items()) {
        if (std::ranges::find(known, std::string_view(item.key())) == known.end()) {
          Error("unknown-field", Join(prefix, item.key()), "is not a field of format 1");
        }
      }
    }

    bool IsObject(const Json &value, const std::string &field) {
      if (!value.is_object()) {
        Error("invalid-type", field, "must be an object");
        return false;
      }
      return true;
    }

    const Json *Field(const Json &object, std::string_view key, bool required, const std::string &prefix) {
      const auto found = object.find(std::string(key));
      if (found == object.end()) {
        if (required) {
          Error("missing-field", Join(prefix, key), "is required");
        }
        return nullptr;
      }
      return &*found;
    }

    const Json *List(const Json &object, std::string_view key, bool required, const std::string &prefix) {
      const Json *value = Field(object, key, required, prefix);
      if (value && !value->is_array()) {
        Error("invalid-type", Join(prefix, key), "must be a list");
        return nullptr;
      }
      return value;
    }

    void String(const Json &object, std::string_view key, bool required, const std::string &prefix, std::string &out) {
      if (const Json *value = Field(object, key, required, prefix)) {
        if (value->is_string()) {
          out = value->get<std::string>();
        } else {
          Error("invalid-type", Join(prefix, key), "must be a text");
        }
      }
    }

    void Bool(const Json &object, std::string_view key, const std::string &prefix, bool &out) {
      if (const Json *value = Field(object, key, false, prefix)) {
        if (value->is_boolean()) {
          out = value->get<bool>();
        } else {
          Error("invalid-type", Join(prefix, key), "must be true or false");
        }
      }
    }

    // Entero de 32 bits; su intervalo lo decide Validate.
    bool ToInt(const Json &value, const std::string &field, int &out) {
      if (!value.is_number_integer()) {
        Error("invalid-type", field, "must be an integer");
        return false;
      }
      const bool fits = value.is_number_unsigned() ? value.get<std::uint64_t>() <= static_cast<std::uint64_t>(INT_MAX)
                                                   : value.get<std::int64_t>() >= INT_MIN && value.get<std::int64_t>() <= INT_MAX;
      if (!fits) {
        Error("out-of-range", field, "must fit in a 32-bit integer");
        return false;
      }
      out = value.get<int>();
      return true;
    }

    bool ToNumber(const Json &value, const std::string &field, double &out) {
      if (!value.is_number()) {
        Error("invalid-type", field, "must be a number");
        return false;
      }
      const double number = value.get<double>();
      if (!std::isfinite(number)) {
        Error("out-of-range", field, "must be a finite number");
        return false;
      }
      out = number;
      return true;
    }

    void Int(const Json &object, std::string_view key, bool required, const std::string &prefix, int &out) {
      if (const Json *value = Field(object, key, required, prefix)) {
        ToInt(*value, Join(prefix, key), out);
      }
    }

    void Number(const Json &object, std::string_view key, bool required, const std::string &prefix, double &out) {
      if (const Json *value = Field(object, key, required, prefix)) {
        ToNumber(*value, Join(prefix, key), out);
      }
    }

    template <std::size_t N> void Numbers(const Json &object, std::string_view key, bool required, const std::string &prefix, std::array<double, N> &out) {
      const Json *value = Field(object, key, required, prefix);
      if (!value) {
        return;
      }
      const std::string field = Join(prefix, key);
      if (!value->is_array() || value->size() != N) {
        Error("invalid-type", field, "must be a list of " + std::to_string(N) + " numbers");
        return;
      }
      std::array<double, N> read{};
      for (std::size_t i = 0; i < N; ++i) {
        if (!ToNumber((*value)[i], Index(field, i), read[i])) {
          return;
        }
      }
      out = read;
    }

    template <std::size_t N> void Integers(const Json &object, std::string_view key, bool required, const std::string &prefix, std::array<int, N> &out) {
      const Json *value = Field(object, key, required, prefix);
      if (!value) {
        return;
      }
      const std::string field = Join(prefix, key);
      if (!value->is_array() || value->size() != N) {
        Error("invalid-type", field, "must be a list of " + std::to_string(N) + " integers");
        return;
      }
      std::array<int, N> read{};
      for (std::size_t i = 0; i < N; ++i) {
        if (!ToInt((*value)[i], Index(field, i), read[i])) {
          return;
        }
      }
      out = read;
    }

    SceneDocument::Layer ReadLayer(const Json &json, const std::string &field) {
      SceneDocument::Layer layer;
      if (!IsObject(json, field)) {
        return layer;
      }
      Unknown(json, {"id", "order", "visible", "locked"}, field);
      String(json, "id", true, field, layer.id);
      Int(json, "order", false, field, layer.order);
      Bool(json, "visible", field, layer.visible);
      Bool(json, "locked", field, layer.locked);
      return layer;
    }

    SceneDocument::Object ReadObject(const Json &json, const std::string &field) {
      SceneDocument::Object object;
      if (!IsObject(json, field)) {
        return object;
      }
      Unknown(json, {"id", "name", "parent", "layer", "order", "transform", "components"}, field);
      Int(json, "id", true, field, object.id);
      String(json, "name", true, field, object.name);
      if (const Json *parent = Field(json, "parent", false, field); parent && !parent->is_null()) {
        int id = 0;
        if (ToInt(*parent, Join(field, "parent"), id)) {
          object.parent = id;
        }
      }
      String(json, "layer", true, field, object.layer);
      Int(json, "order", false, field, object.order);
      if (const Json *transform = Field(json, "transform", false, field)) {
        const std::string at = Join(field, "transform");
        if (IsObject(*transform, at)) {
          Unknown(*transform, {"position", "rotation", "scale"}, at);
          Numbers(*transform, "position", false, at, object.transform.position);
          Number(*transform, "rotation", false, at, object.transform.rotation);
          Numbers(*transform, "scale", false, at, object.transform.scale);
        }
      }
      if (const Json *components = List(json, "components", false, field)) {
        const std::string at = Join(field, "components");
        for (std::size_t i = 0; i < components->size(); ++i) {
          if (std::optional<SceneDocument::Component> component = ReadComponent((*components)[i], Index(at, i))) {
            object.components.push_back(std::move(*component));
          }
        }
      }
      return object;
    }

    std::optional<SceneDocument::Component> ReadComponent(const Json &json, const std::string &field) {
      if (!IsObject(json, field)) {
        return std::nullopt;
      }
      std::string type;
      const std::size_t before = problems_.size();
      String(json, "type", true, field, type);
      if (problems_.size() != before) {
        return std::nullopt;
      }
      if (type == "sprite") {
        SceneDocument::Sprite sprite;
        Unknown(json, {"type", "texture", "rect", "origin", "color", "visible"}, field);
        String(json, "texture", true, field, sprite.texture);
        if (json.contains("rect")) {
          SceneDocument::PixelRect rect{};
          Integers(json, "rect", true, field, rect);
          sprite.rect = rect;
        }
        Numbers(json, "origin", false, field, sprite.origin);
        Integers(json, "color", false, field, sprite.color);
        Bool(json, "visible", field, sprite.visible);
        return sprite;
      }
      if (type == "animation") {
        SceneDocument::Animation animation;
        Unknown(json, {"type", "first", "frames", "fps", "columns", "frameSize", "mode", "autoplay"}, field);
        Int(json, "first", false, field, animation.first);
        Int(json, "frames", true, field, animation.frames);
        Number(json, "fps", true, field, animation.fps);
        Int(json, "columns", true, field, animation.columns);
        Integers(json, "frameSize", true, field, animation.frameSize);
        std::string mode = "loop";
        String(json, "mode", false, field, mode);
        if (mode != "loop" && mode != "once") {
          Error("invalid-value", Join(field, "mode"), "must be \"loop\" or \"once\"");
        }
        animation.mode = mode == "once" ? SceneDocument::Playback::Once : SceneDocument::Playback::Loop;
        Bool(json, "autoplay", field, animation.autoplay);
        return animation;
      }
      if (type == "collider") {
        SceneDocument::Collider collider;
        Unknown(json, {"type", "box", "trigger"}, field);
        Numbers(json, "box", true, field, collider.box);
        Bool(json, "trigger", field, collider.trigger);
        return collider;
      }
      if (type == "audio") {
        SceneDocument::Audio audio;
        Unknown(json, {"type", "sound", "channel", "volume", "loop", "autoplay"}, field);
        String(json, "sound", true, field, audio.sound);
        std::string channel = "effect";
        String(json, "channel", false, field, channel);
        if (channel != "music" && channel != "effect") {
          Error("invalid-value", Join(field, "channel"), "must be \"music\" or \"effect\"");
        }
        audio.channel = channel == "music" ? SceneDocument::Channel::Music : SceneDocument::Channel::Effect;
        Number(json, "volume", false, field, audio.volume);
        Bool(json, "loop", field, audio.loop);
        Bool(json, "autoplay", field, audio.autoplay);
        return audio;
      }
      if (type == "camera") {
        SceneDocument::Camera camera;
        Unknown(json, {"type", "size", "primary"}, field);
        Numbers(json, "size", true, field, camera.size);
        Bool(json, "primary", field, camera.primary);
        return camera;
      }
      if (type == "marker") {
        SceneDocument::Marker marker;
        Unknown(json, {"type", "kind", "box"}, field);
        String(json, "kind", true, field, marker.kind);
        if (json.contains("box")) {
          SceneDocument::Rect box{};
          Numbers(json, "box", true, field, box);
          marker.box = box;
        }
        return marker;
      }
      if (type == "behavior") {
        SceneDocument::Behavior behavior;
        Unknown(json, {"type", "id", "params"}, field);
        String(json, "id", true, field, behavior.id);
        if (const Json *params = Field(json, "params", false, field)) {
          const std::string at = Join(field, "params");
          if (IsObject(*params, at)) {
            for (const auto &item : params->items()) {
              const Json &value = item.value();
              if (value.is_boolean()) {
                behavior.params[item.key()] = value.get<bool>();
              } else if (double number = 0; value.is_number()) {
                if (ToNumber(value, Join(at, item.key()), number)) {
                  behavior.params[item.key()] = number;
                }
              } else if (value.is_string()) {
                behavior.params[item.key()] = value.get<std::string>();
              } else {
                Error("invalid-type", Join(at, item.key()), "must be a number, true or false, or a text");
              }
            }
          }
        }
        return behavior;
      }
      Error("unknown-component", Join(field, "type"),
            "'" + type + "' is not a component of format 1 (sprite, animation, collider, audio, camera, marker or behavior)");
      return std::nullopt;
    }
  };

  // Reglas del formato sobre un documento en memoria: intervalos, nombres, rutas, referencias, ciclos y avisos.
  class Checker {
  public:
    Checker(const SceneDocument &document, const std::string &file, Problems &problems)
        : document_(document), file_(file), problems_(problems) {}

    void Run() {
      if (!SceneDocument::IsLevelName(document_.name)) {
        Error("invalid-name", "name",
              "must start with an ASCII letter, use only letters, digits, '_' or '-', have at most 64 characters and not be a device name such as CON");
      }
      Range("nextId", document_.nextId, 1, SceneDocument::MAX_ID + 1);
      for (std::size_t i = 0; i < document_.grid.size(); ++i) {
        Range(Index("grid", i), document_.grid[i], 1, MAX_GRID);
      }
      Layers();
      Objects();
    }

  private:
    const SceneDocument &document_;
    const std::string &file_;
    Problems &problems_;

    void Error(std::string code, std::string field, std::string detail) { Report(problems_, std::move(code), file_, std::move(field), std::move(detail)); }

    void Warn(std::string code, std::string field, std::string detail) { Report(problems_, std::move(code), file_, std::move(field), std::move(detail), true); }

    void Range(const std::string &field, int value, int minimum, int maximum) {
      if (value < minimum || value > maximum) {
        Error("out-of-range", field, "must be between " + std::to_string(minimum) + " and " + std::to_string(maximum));
      }
    }

    // Comparado al revés para que NaN también quede fuera.
    void Range(const std::string &field, double value, double minimum, double maximum) {
      if (!(value >= minimum && value <= maximum)) {
        Error("out-of-range", field, "must be a number between " + Format(minimum) + " and " + Format(maximum));
      }
    }

    void Positive(const std::string &field, double value, double maximum) {
      if (!(value > 0 && value <= maximum)) {
        Error("out-of-range", field, "must be greater than 0 and at most " + Format(maximum));
      }
    }

    void Key(const std::string &field, const std::string &key) {
      if (!SceneDocument::IsKey(key)) {
        Error("invalid-key", field, "must start with an ASCII letter and use only letters, digits, '_', '-' or '.', with at most 64 characters");
      }
    }

    void Text(const std::string &field, const std::string &text, bool allowEmpty) {
      if ((!allowEmpty && text.empty()) || text.size() > SceneDocument::MAX_TEXT) {
        Error("invalid-text", field, allowEmpty ? "must have at most 256 bytes" : "must have 1 to 256 bytes");
      } else if (!IsUtf8(text)) {
        Error("invalid-text", field, "is not valid UTF-8");
      } else if (HasControl(text)) {
        Error("invalid-text", field, "must not have control characters");
      }
    }

    void Path(const std::string &field, const std::string &path, std::string_view folder) {
      if (auto [code, detail] = CheckPath(path, folder); !code.empty()) {
        Error(std::move(code), field, std::move(detail));
      }
    }

    template <std::size_t N> void Coordinates(const std::string &field, const std::array<double, N> &values) {
      for (std::size_t i = 0; i < N; ++i) {
        Range(Index(field, i), values[i], -SceneDocument::MAX_COORDINATE, SceneDocument::MAX_COORDINATE);
      }
    }

    // Caja en coordenadas del objeto: esquina dentro del límite y tamaño positivo.
    void Box(const std::string &field, const SceneDocument::Rect &box) {
      Range(Index(field, 0), box[0], -SceneDocument::MAX_COORDINATE, SceneDocument::MAX_COORDINATE);
      Range(Index(field, 1), box[1], -SceneDocument::MAX_COORDINATE, SceneDocument::MAX_COORDINATE);
      Positive(Index(field, 2), box[2], SceneDocument::MAX_COORDINATE);
      Positive(Index(field, 3), box[3], SceneDocument::MAX_COORDINATE);
    }

    void Layers() {
      const auto &layers = document_.layers;
      if (layers.size() > SceneDocument::MAX_LAYERS) {
        Error("too-many", "layers", "has more than 64 layers");
      }
      std::set<std::string, std::less<>> seen;
      for (std::size_t i = 0; i < layers.size(); ++i) {
        const std::string field = Index("layers", i);
        Key(Join(field, "id"), layers[i].id);
        if (!seen.insert(layers[i].id).second) {
          Error("duplicate-layer", Join(field, "id"), "layer '" + layers[i].id + "' is declared twice");
        }
        Range(Join(field, "order"), layers[i].order, -SceneDocument::MAX_ORDER, SceneDocument::MAX_ORDER);
      }
    }

    void Objects() {
      const auto &objects = document_.objects;
      if (objects.size() > SceneDocument::MAX_OBJECTS) {
        Error("too-many", "objects", "has more than 65536 objects");
        return;
      }
      std::unordered_map<int, std::size_t> index; // ID -> primera posición con ese ID
      int highest = 0;
      std::size_t highestAt = 0;
      for (std::size_t i = 0; i < objects.size(); ++i) {
        const SceneDocument::Object &object = objects[i];
        const std::string field = Index("objects", i);
        if (object.id < 1 || object.id > SceneDocument::MAX_ID) {
          Error("out-of-range", Join(field, "id"), "must be between 1 and " + std::to_string(SceneDocument::MAX_ID));
        } else if (const auto [found, inserted] = index.emplace(object.id, i); !inserted) {
          Error("duplicate-id", Join(field, "id"), "ID " + std::to_string(object.id) + " is already used by " + Index("objects", found->second));
        } else if (object.id > highest) {
          highest = object.id;
          highestAt = i;
        }
        Text(Join(field, "name"), object.name, false);
        if (!document_.FindLayer(object.layer)) {
          Error("unknown-layer", Join(field, "layer"), "names layer '" + object.layer + "', which the document does not declare");
        }
        Range(Join(field, "order"), object.order, -SceneDocument::MAX_ORDER, SceneDocument::MAX_ORDER);
        Transform(Join(field, "transform"), object.transform);
        Components(field, object);
      }
      if (highest >= document_.nextId) {
        Error("next-id-too-small", "nextId",
              "must be greater than every object ID, and " + Index("objects", highestAt) + " has ID " + std::to_string(highest));
      }
      Cameras();
      if (Parents(index)) {
        RotatedColliders(index);
      }
    }

    void Transform(const std::string &field, const SceneDocument::Transform &transform) {
      Coordinates(Join(field, "position"), transform.position);
      Range(Join(field, "rotation"), transform.rotation, -MAX_ROTATION, MAX_ROTATION);
      for (std::size_t i = 0; i < transform.scale.size(); ++i) {
        const double scale = transform.scale[i];
        if (!(std::fabs(scale) <= SceneDocument::MAX_SCALE) || scale == 0) {
          Error("out-of-range", Index(Join(field, "scale"), i), "must not be 0 and must be between -1000 and 1000");
        }
      }
    }

    void Components(const std::string &objectField, const SceneDocument::Object &object) {
      const std::string field = Join(objectField, "components");
      if (object.components.size() > SceneDocument::MAX_COMPONENTS) {
        Error("too-many", field, "has more than 32 components");
      }
      std::array<std::size_t, std::variant_size_v<SceneDocument::Component>> first;
      first.fill(NONE);
      std::set<std::string, std::less<>> behaviors;
      for (std::size_t k = 0; k < object.components.size(); ++k) {
        const SceneDocument::Component &component = object.components[k];
        const std::string at = Index(field, k);
        if (const auto *behavior = std::get_if<SceneDocument::Behavior>(&component)) {
          if (!behaviors.insert(behavior->id).second) {
            Error("duplicate-component", Join(at, "id"), "the object already has behavior '" + behavior->id + "'");
          }
        } else if (first[component.index()] != NONE) {
          Error("duplicate-component", Join(at, "type"),
                "the object already has a " + std::string(TypeName(component)) + " component in " + Index(field, first[component.index()]));
        }
        if (first[component.index()] == NONE) {
          first[component.index()] = k;
        }
        std::visit([&](const auto &value) { Check(at, value); }, component);
      }
      constexpr std::size_t ANIMATION = ComponentIndex<SceneDocument::Animation>();
      constexpr std::size_t SPRITE = ComponentIndex<SceneDocument::Sprite>();
      if (first[ANIMATION] != NONE && first[SPRITE] == NONE) {
        Error("animation-without-sprite", Index(field, first[ANIMATION]), "needs a sprite component in the same object");
      }
    }

    void Check(const std::string &at, const SceneDocument::Sprite &sprite) {
      Path(Join(at, "texture"), sprite.texture, "Content/Textures/");
      if (sprite.rect) {
        const std::string field = Join(at, "rect");
        Range(Index(field, 0), (*sprite.rect)[0], 0, MAX_PIXEL);
        Range(Index(field, 1), (*sprite.rect)[1], 0, MAX_PIXEL);
        Range(Index(field, 2), (*sprite.rect)[2], 1, MAX_PIXEL);
        Range(Index(field, 3), (*sprite.rect)[3], 1, MAX_PIXEL);
      }
      Coordinates(Join(at, "origin"), sprite.origin);
      for (std::size_t i = 0; i < sprite.color.size(); ++i) {
        Range(Index(Join(at, "color"), i), sprite.color[i], 0, 255);
      }
    }

    void Check(const std::string &at, const SceneDocument::Animation &animation) {
      Range(Join(at, "first"), animation.first, 0, MAX_PIXEL);
      Range(Join(at, "frames"), animation.frames, 1, MAX_FRAMES);
      Positive(Join(at, "fps"), animation.fps, MAX_FPS);
      Range(Join(at, "columns"), animation.columns, 1, MAX_FRAMES);
      Range(Index(Join(at, "frameSize"), 0), animation.frameSize[0], 1, MAX_PIXEL);
      Range(Index(Join(at, "frameSize"), 1), animation.frameSize[1], 1, MAX_PIXEL);
    }

    void Check(const std::string &at, const SceneDocument::Collider &collider) { Box(Join(at, "box"), collider.box); }

    void Check(const std::string &at, const SceneDocument::Audio &audio) {
      Path(Join(at, "sound"), audio.sound, audio.channel == SceneDocument::Channel::Music ? "Content/Musics/" : "Content/Sounds/");
      Range(Join(at, "volume"), audio.volume, 0.0, MAX_VOLUME);
    }

    void Check(const std::string &at, const SceneDocument::Camera &camera) {
      Positive(Index(Join(at, "size"), 0), camera.size[0], SceneDocument::MAX_COORDINATE);
      Positive(Index(Join(at, "size"), 1), camera.size[1], SceneDocument::MAX_COORDINATE);
    }

    void Check(const std::string &at, const SceneDocument::Marker &marker) {
      Key(Join(at, "kind"), marker.kind);
      if (marker.box) {
        Box(Join(at, "box"), *marker.box);
      }
    }

    void Check(const std::string &at, const SceneDocument::Behavior &behavior) {
      Key(Join(at, "id"), behavior.id);
      const std::string field = Join(at, "params");
      if (behavior.params.size() > SceneDocument::MAX_PARAMS) {
        Error("too-many", field, "has more than 64 parameters");
      }
      for (const auto &[name, value] : behavior.params) {
        const std::string param = Join(field, name);
        Key(param, name);
        if (const double *number = std::get_if<double>(&value); number && !std::isfinite(*number)) {
          Error("out-of-range", param, "must be a finite number");
        } else if (const std::string *text = std::get_if<std::string>(&value)) {
          Text(param, *text, true);
        }
      }
    }

    // Como mucho una cámara primaria por nivel (13 §8).
    void Cameras() {
      std::size_t primary = NONE;
      for (std::size_t i = 0; i < document_.objects.size(); ++i) {
        const auto &components = document_.objects[i].components;
        for (std::size_t k = 0; k < components.size(); ++k) {
          const auto *camera = std::get_if<SceneDocument::Camera>(&components[k]);
          if (!camera || !camera->primary) {
            continue;
          }
          if (primary != NONE) {
            Error("duplicate-primary-camera", Join(Index(Join(Index("objects", i), "components"), k), "primary"),
                  "a level has at most one primary camera, and " + Index("objects", primary) + " already has one");
          } else {
            primary = i;
          }
        }
      }
    }

    // Cada padre existe y ninguna cadena de padres vuelve al mismo objeto; devuelve si el árbol está bien.
    bool Parents(const std::unordered_map<int, std::size_t> &index) {
      const auto &objects = document_.objects;
      bool valid = true;
      std::vector<std::size_t> parentOf(objects.size(), NONE);
      for (std::size_t i = 0; i < objects.size(); ++i) {
        if (!objects[i].parent) {
          continue;
        }
        const int parent = *objects[i].parent;
        const std::string field = Join(Index("objects", i), "parent");
        if (parent == objects[i].id) {
          Error("parent-cycle", field, "is the object itself");
          valid = false;
        } else if (const auto found = index.find(parent); found == index.end()) {
          Error("unknown-parent", field, "names object " + std::to_string(parent) + ", which does not exist");
          valid = false;
        } else {
          parentOf[i] = found->second;
        }
      }
      // Tres estados por objeto: subir por la cadena y encontrar uno de la cadena actual cierra un ciclo.
      std::vector<char> state(objects.size(), 0);
      for (std::size_t start = 0; start < objects.size(); ++start) {
        std::vector<std::size_t> chain;
        std::size_t at = start;
        while (at != NONE && state[at] == 0) {
          state[at] = 1;
          chain.push_back(at);
          at = parentOf[at];
        }
        if (at != NONE && state[at] == 1) {
          const auto cycle = std::ranges::find(chain, at);
          const std::size_t reported = *std::min_element(cycle, chain.end());
          std::string path;
          for (auto it = cycle; it != chain.end(); ++it) {
            path += std::to_string(objects[*it].id) + " -> ";
          }
          path += std::to_string(objects[at].id);
          Error("parent-cycle", Join(Index("objects", reported), "parent"), "forms a cycle of parents: " + path);
          valid = false;
        }
        for (const std::size_t visited : chain) {
          state[visited] = 2;
        }
      }
      return valid;
    }

    // La caja de colisión no gira (13 §4): se avisa si el objeto, con sus padres, está girado.
    void RotatedColliders(const std::unordered_map<int, std::size_t> &index) {
      const auto &objects = document_.objects;
      for (std::size_t i = 0; i < objects.size(); ++i) {
        const auto &components = objects[i].components;
        const auto collider = std::ranges::find_if(components, [](const SceneDocument::Component &component) {
          return std::holds_alternative<SceneDocument::Collider>(component);
        });
        if (collider == components.end()) {
          continue;
        }
        double rotation = 0;
        // Como mucho tantos pasos como objetos: aunque el árbol estuviera roto, la subida termina.
        for (std::size_t at = i, steps = 0; steps <= objects.size(); ++steps) {
          rotation += objects[at].transform.rotation;
          const auto parent = objects[at].parent ? index.find(*objects[at].parent) : index.end();
          if (parent == index.end()) {
            break;
          }
          at = parent->second;
        }
        if (std::fmod(rotation, 360.0) != 0) {
          Warn("rotated-collider",
               Index(Join(Index("objects", i), "components"), static_cast<std::size_t>(collider - components.begin())),
               "the box does not turn: it follows the position and scale of the object, which is turned " + Format(rotation) + " degrees");
        }
      }
    }
  };

  // Quita el prefijo "[json.exception...] " del mensaje de nlohmann: el código ya lo da "invalid-json".
  std::string CleanMessage(std::string_view message) {
    if (message.starts_with("[json.exception.")) {
      if (const std::size_t end = message.find("] "); end != std::string_view::npos) {
        message.remove_prefix(end + 2);
      }
    }
    return std::string(message);
  }
} // namespace

const SceneDocument::Object *SceneDocument::Find(int id) const {
  const auto found = std::ranges::find(objects, id, &Object::id);
  return found == objects.end() ? nullptr : &*found;
}

SceneDocument::Object *SceneDocument::Find(int id) { return const_cast<Object *>(static_cast<const SceneDocument *>(this)->Find(id)); }

const SceneDocument::Layer *SceneDocument::FindLayer(std::string_view id) const {
  const auto found = std::ranges::find(layers, id, &Layer::id);
  return found == layers.end() ? nullptr : &*found;
}

int SceneDocument::AllocateId() {
  if (nextId < 1 || nextId > MAX_ID) {
    return 0;
  }
  return nextId++;
}

std::vector<std::size_t> SceneDocument::DrawOrder() const {
  std::vector<int> layerOrder(objects.size(), 0);
  for (std::size_t i = 0; i < objects.size(); ++i) {
    if (const Layer *layer = FindLayer(objects[i].layer)) {
      layerOrder[i] = layer->order;
    }
  }
  std::vector<std::size_t> order(objects.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  // Ordenación estable: en un empate queda la posición en el documento.
  std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
    if (layerOrder[a] != layerOrder[b]) {
      return layerOrder[a] < layerOrder[b];
    }
    return objects[a].order < objects[b].order;
  });
  return order;
}

SceneDocument::Problems SceneDocument::Validate(const std::string &file) const {
  Problems problems;
  Checker(*this, file, problems).Run();
  return problems;
}

std::string SceneDocument::ToText() const {
  Ordered json = Ordered::object();
  json["schemaVersion"] = SCHEMA_VERSION;
  json["name"] = name;
  json["nextId"] = nextId;
  json["grid"] = Integers(grid);
  Ordered layerList = Ordered::array();
  for (const Layer &layer : layers) {
    Ordered item = Ordered::object();
    item["id"] = layer.id;
    item["order"] = layer.order;
    item["visible"] = layer.visible;
    item["locked"] = layer.locked;
    layerList.push_back(std::move(item));
  }
  json["layers"] = std::move(layerList);
  Ordered objectList = Ordered::array();
  for (const Object &object : objects) {
    Ordered item = Ordered::object();
    item["id"] = object.id;
    item["name"] = object.name;
    item["parent"] = object.parent ? Ordered(*object.parent) : Ordered(nullptr);
    item["layer"] = object.layer;
    item["order"] = object.order;
    Ordered transform = Ordered::object();
    transform["position"] = Numbers(object.transform.position);
    transform["rotation"] = Number(object.transform.rotation);
    transform["scale"] = Numbers(object.transform.scale);
    item["transform"] = std::move(transform);
    Ordered components = Ordered::array();
    for (const Component &component : object.components) {
      components.push_back(std::visit(ComponentJson{}, component));
    }
    item["components"] = std::move(components);
    objectList.push_back(std::move(item));
  }
  json["objects"] = std::move(objectList);
  std::string out;
  Pretty(json, 0, out);
  return out + "\n";
}

std::string SceneDocument::Describe(const Problem &problem) {
  std::string line;
  if (!problem.file.empty()) {
    line += problem.file + ": ";
  }
  if (!problem.field.empty()) {
    line += problem.field + ": ";
  }
  return line + problem.detail + " [" + problem.code + (problem.warning ? ", warning]" : "]");
}

bool SceneDocument::HasErrors(const Problems &problems) {
  return std::ranges::any_of(problems, [](const Problem &problem) { return !problem.warning; });
}

bool SceneDocument::IsKey(std::string_view key) {
  return !key.empty() && key.size() <= MAX_KEY && IsAsciiLetter(key.front()) &&
         std::ranges::all_of(key, [](char c) { return IsAsciiLetter(c) || IsAsciiDigit(c) || c == '_' || c == '-' || c == '.'; });
}

bool SceneDocument::IsLevelName(std::string_view name) {
  if (name.empty() || name.size() > MAX_KEY || !IsAsciiLetter(name.front()) ||
      !std::ranges::all_of(name, [](char c) { return IsAsciiLetter(c) || IsAsciiDigit(c) || c == '_' || c == '-'; })) {
    return false;
  }
  std::string upper(name);
  std::ranges::transform(upper, upper.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
  return std::ranges::find(DEVICE_NAMES, std::string_view(upper)) == DEVICE_NAMES.end();
}

std::string SceneDocument::PathProblem(std::string_view path) { return CheckPath(path, "its Content/ folder").second; }

const std::vector<SceneDocument::Migration> &SceneDocument::Migrations() {
  static const std::vector<Migration> steps; // la versión 1 es la primera: todavía no hay saltos
  return steps;
}

SceneDocument::ReadResult SceneDocument::Parse(std::string_view text, const std::string &file, const std::vector<Migration> &migrations) {
  ReadResult result;
  Json json;
  try {
    json = Json::parse(text.begin(), text.end());
  } catch (const Json::exception &error) {
    Report(result.problems, "invalid-json", file, "", CleanMessage(error.what()));
    return result;
  }
  if (!json.is_object()) {
    Report(result.problems, "invalid-type", file, "", "the document must be a JSON object");
    return result;
  }
  const auto version = json.find("schemaVersion");
  if (version == json.end()) {
    Report(result.problems, "missing-field", file, "schemaVersion", "is required");
    return result;
  }
  if (!version->is_number_integer()) {
    Report(result.problems, "invalid-type", file, "schemaVersion", "must be an integer");
    return result;
  }
  if (version->is_number_unsigned() ? version->get<std::uint64_t>() > static_cast<std::uint64_t>(INT_MAX)
                                    : version->get<std::int64_t>() < INT_MIN || version->get<std::int64_t>() > INT_MAX) {
    Report(result.problems, "out-of-range", file, "schemaVersion", "must fit in a 32-bit integer");
    return result;
  }
  result.version = version->get<int>();
  if (result.version > SCHEMA_VERSION) {
    result.status = Status::FutureVersion;
    Report(result.problems, "future-version", file, "schemaVersion",
           "is format " + std::to_string(result.version) + ", written by a newer engine; this one reads format " + std::to_string(SCHEMA_VERSION) +
               ", so the document is not opened and its file is left as it was");
    return result;
  }
  // Cada salto trabaja sobre el JSON leído, que ya es una copia: el texto y el archivo no cambian.
  for (int from = result.version; from < SCHEMA_VERSION; ++from) {
    const std::string step = std::to_string(from) + "->" + std::to_string(from + 1);
    const auto found = std::ranges::find_if(migrations, [from](const Migration &migration) { return migration.from == from && migration.apply; });
    if (found == migrations.end()) {
      Report(result.problems, "unsupported-version", file, "schemaVersion",
             "is format " + std::to_string(result.version) + ", and there is no migration from format " + std::to_string(from) + " to " +
                 std::to_string(from + 1));
      return result;
    }
    const std::size_t before = result.problems.size();
    bool applied = false;
    try {
      applied = found->apply(json, file, result.problems);
    } catch (const std::exception &error) {
      Report(result.problems, "migration-failed", file, "", "the migration " + step + " stopped: " + CleanMessage(error.what()));
      return result;
    }
    const bool failed = !applied || !json.is_object() ||
                        std::any_of(result.problems.begin() + static_cast<std::ptrdiff_t>(before), result.problems.end(),
                                    [](const Problem &problem) { return !problem.warning; });
    if (failed) {
      if (!HasErrors(Problems(result.problems.begin() + static_cast<std::ptrdiff_t>(before), result.problems.end()))) {
        Report(result.problems, "migration-failed", file, "", "the migration " + step + " did not produce a document");
      }
      return result;
    }
    json["schemaVersion"] = from + 1;
    result.migrations.push_back(step);
  }
  std::optional<SceneDocument> document = Reader(file, result.problems).Document(json);
  if (!document) {
    return result;
  }
  Problems checks = document->Validate(file);
  const bool valid = !HasErrors(checks);
  result.problems.insert(result.problems.end(), std::make_move_iterator(checks.begin()), std::make_move_iterator(checks.end()));
  if (valid) {
    result.status = Status::Ok;
    result.document = std::move(document);
  }
  return result;
}

SceneDocument::ReadResult SceneDocument::Load(const fs::path &path, const std::string &file, const std::vector<Migration> &migrations) {
  ReadResult result;
  std::error_code ec;
  if (!fs::exists(path, ec)) {
    result.status = ec ? Status::IoError : Status::Missing;
    Report(result.problems, ec ? "io-error" : "missing-file", file, "", ec ? "could not be checked: " + ec.message() : "does not exist");
    return result;
  }
  if (!fs::is_regular_file(path, ec)) {
    result.status = Status::IoError;
    Report(result.problems, "io-error", file, "", "is not a file");
    return result;
  }
  const std::uintmax_t size = fs::file_size(path, ec);
  if (ec) {
    result.status = Status::IoError;
    Report(result.problems, "io-error", file, "", "could not be measured: " + ec.message());
    return result;
  }
  if (size > MAX_FILE) {
    Report(result.problems, "too-large", file, "", "has more than 64 MiB");
    return result;
  }
  // Solo lectura: el archivo no se abre nunca para escribir aquí.
  std::ifstream in(path, std::ios::binary);
  std::string text(static_cast<std::size_t>(size), '\0');
  if (!in || !in.read(text.data(), static_cast<std::streamsize>(size))) {
    result.status = Status::IoError;
    Report(result.problems, "io-error", file, "", "could not be read");
    return result;
  }
  return Parse(text, file, migrations);
}
