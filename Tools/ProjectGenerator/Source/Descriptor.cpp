#include "ProjectGenerator/Descriptor.h"

#include "JsonFields.h"
#include "ProjectGenerator/Catalog.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <array>
#include <map>

namespace AeProject {
  namespace {
    using JsonFields::Json;
    using Ordered = nlohmann::ordered_json;

    // Escribe objetos en varias líneas y listas de valores simples en una, como el ejemplo de 05 §4.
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
          out += pad + Ordered(it.key()).dump() + ": ";
          Pretty(it.value(), indent + 2, out);
          out += index + 1 < value.size() ? ",\n" : "\n";
        }
        out += std::string(indent, ' ') + "}";
      } else if (value.is_array()) {
        const bool flat = std::ranges::none_of(value, [](const Ordered &item) { return item.is_structured(); });
        if (flat) {
          out += "[";
          for (std::size_t i = 0; i < value.size(); ++i) {
            out += (i > 0 ? ", " : "") + value[i].dump();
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
        out += value.dump(); // texto UTF-8 tal cual, sin escapar a \uXXXX
      }
    }

    std::string Pretty(const Ordered &value) {
      std::string out;
      Pretty(value, 0, out);
      return out + "\n";
    }

    // Nombres de par que chocarían con lo que el proyecto ya declara en su namespace.
    constexpr std::array<std::string_view, 2> RESERVED_PARTS = {"Game", "Capabilities"};

    void ReadMenu(const Json &json, Descriptor &descriptor, const std::string &file, std::vector<Problem> &problems) {
      const Json *menu = JsonFields::Field(json, "menu", true, file, "", problems);
      if (!menu) {
        return;
      }
      if (!menu->is_object()) {
        problems.push_back({file, "menu", "must be an object with visible, title and controls"});
        return;
      }
      JsonFields::RejectUnknown(*menu, {"visible", "order", "title", "controls"}, file, "menu", problems);
      descriptor.menu.visible = JsonFields::Boolean(*menu, "visible", file, "menu", problems).value_or(true);
      if (const Json *order = JsonFields::Field(*menu, "order", false, file, "menu", problems)) {
        // Opcional: fija la posición del botón para conservar un orden histórico como el de las demos.
        if (order->is_number_integer() && order->get<long long>() >= 1 && order->get<long long>() <= MAX_MENU_ORDER) {
          descriptor.menu.order = order->get<int>();
        } else {
          problems.push_back({file, "menu.order", "must be a whole number between 1 and " + std::to_string(MAX_MENU_ORDER)});
        }
      }
      descriptor.menu.title = JsonFields::String(*menu, "title", true, file, "menu", problems).value_or("");
      descriptor.menu.controls = JsonFields::String(*menu, "controls", true, file, "menu", problems).value_or("");
    }

    void ReadCharacterCatalog(const Json &json, Descriptor &descriptor, const std::string &file,
                              std::vector<Problem> &problems) {
      const Json *reference = JsonFields::Field(json, "characterCatalog", false, file, "", problems);
      if (!reference) {
        return;
      }
      if (!reference->is_object()) {
        problems.push_back({file, "characterCatalog", "must be an object with catalogId, catalogVersion and manifest"});
        return;
      }
      JsonFields::RejectUnknown(*reference, {"catalogId", "catalogVersion", "manifest"}, file, "characterCatalog", problems);
      CharacterCatalogRef value;
      value.catalogId = JsonFields::String(*reference, "catalogId", true, file, "characterCatalog", problems).value_or("");
      value.catalogVersion =
          JsonFields::String(*reference, "catalogVersion", true, file, "characterCatalog", problems).value_or("");
      value.manifest = JsonFields::String(*reference, "manifest", true, file, "characterCatalog", problems).value_or("");
      descriptor.characterCatalog = value;
    }

    bool IsCatalogId(std::string_view id) {
      return !id.empty() && id.front() >= 'a' && id.front() <= 'z' && std::ranges::all_of(id, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
             });
    }

    // Versión exacta del arte: tres números, como "1.0.0".
    bool IsArtVersion(std::string_view version) {
      int numbers = 0;
      std::size_t digits = 0;
      for (const char c : version) {
        if (c >= '0' && c <= '9') {
          ++digits;
        } else if (c == '.' && digits > 0) {
          ++numbers;
          digits = 0;
        } else {
          return false;
        }
      }
      return digits > 0 && numbers == 2;
    }

    void ValidateText(std::string_view text, std::size_t minimum, std::size_t maximum, const std::string &file,
                      const std::string &field, std::vector<Problem> &problems) {
      if (!Text::IsValidUtf8(text)) {
        problems.push_back({file, field, "must be valid UTF-8"});
        return;
      }
      if (text.find('\0') != std::string_view::npos) {
        problems.push_back({file, field, "must not contain the NUL character"});
        return;
      }
      const std::size_t length = Text::CodePoints(text);
      if (length < minimum || length > maximum) {
        problems.push_back({file, field, "must have between " + std::to_string(minimum) + " and " +
                                             std::to_string(maximum) + " characters (found " + std::to_string(length) + ")"});
      } else if (minimum > 0 && std::ranges::all_of(text, [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; })) {
        problems.push_back({file, field, "must contain visible text"});
      }
    }
  } // namespace

  std::optional<Descriptor> ParseDescriptor(std::string_view bytes, const std::string &file,
                                            std::vector<Problem> &problems) {
    const std::size_t before = problems.size();
    const auto json = JsonFields::Parse(bytes, file, problems);
    if (!json) {
      return std::nullopt;
    }
    if (!json->is_object()) {
      problems.push_back({file, "", "must be a JSON object"});
      return std::nullopt;
    }
    JsonFields::RejectUnknown(*json,
                              {"schemaVersion", "catalogVersion", "id", "profile", "enable", "disable", "enableWhen",
                               "parts", "assets", "menu", "characterCatalog"},
                              file, "", problems);

    Descriptor descriptor;
    descriptor.file = file;
    if (const auto version = JsonFields::Integer(*json, "schemaVersion", 1, 1000, file, "", problems)) {
      descriptor.schemaVersion = *version;
      if (*version != SCHEMA_VERSION) {
        problems.push_back({file, "schemaVersion",
                            "is " + std::to_string(*version) + " but this ae-project reads version " +
                                std::to_string(SCHEMA_VERSION) + "; use the ae-project of that engine version or migrate the descriptor"});
      }
    }
    descriptor.catalogVersion = JsonFields::Integer(*json, "catalogVersion", 1, 1000, file, "", problems).value_or(0);
    descriptor.id = JsonFields::String(*json, "id", true, file, "", problems).value_or("");
    descriptor.profile = JsonFields::String(*json, "profile", true, file, "", problems).value_or("");
    descriptor.enable = JsonFields::StringList(*json, "enable", false, file, "", problems).value_or(std::vector<std::string>{});
    descriptor.disable = JsonFields::StringList(*json, "disable", false, file, "", problems).value_or(std::vector<std::string>{});
    descriptor.parts = JsonFields::StringList(*json, "parts", false, file, "", problems).value_or(std::vector<std::string>{});
    descriptor.assets = JsonFields::StringList(*json, "assets", false, file, "", problems).value_or(std::vector<std::string>{});

    if (const Json *conditions = JsonFields::Field(*json, "enableWhen", false, file, "", problems)) {
      if (!conditions->is_object()) {
        problems.push_back({file, "enableWhen", "must map a capability to a build option, like {\"lan\": \"AE_ENABLE_LAN\"}"});
      } else {
        for (auto it = conditions->begin(); it != conditions->end(); ++it) {
          if (!it.value().is_string()) {
            problems.push_back({file, "enableWhen." + it.key(), "must name a build option"});
            continue;
          }
          descriptor.enableWhen.emplace_back(it.key(), it.value().get<std::string>());
        }
        std::ranges::sort(descriptor.enableWhen);
      }
    }
    ReadMenu(*json, descriptor, file, problems);
    ReadCharacterCatalog(*json, descriptor, file, problems);

    if (problems.size() != before) {
      return std::nullopt;
    }
    return descriptor;
  }

  void ValidateIdentifier(std::string_view name, const Catalog &catalog, const std::string &file,
                          const std::string &field, bool part, std::vector<Problem> &problems) {
    const std::string quoted = "'" + std::string(name) + "'";
    if (!Text::IsIdentifier(name)) {
      problems.push_back({file, field, quoted + " must start with an uppercase ASCII letter and contain only letters and digits (at most " +
                                           std::to_string(Text::MAX_ID_LENGTH) + ")"});
      return;
    }
    if (Text::IsCppKeyword(name)) {
      problems.push_back({file, field, quoted + " is a C++ keyword"});
    }
    if (Text::IsWindowsDeviceName(name)) {
      problems.push_back({file, field, quoted + " is a reserved device name on Windows and cannot be a file name"});
    }
    if (part) {
      if (std::ranges::find(RESERVED_PARTS, name) != RESERVED_PARTS.end()) {
        problems.push_back({file, field, quoted + " is already used inside the project namespace"});
      }
      return;
    }
    if (const std::string reason = catalog.ReservedReason(name); !reason.empty()) {
      problems.push_back({file, field, quoted + " " + reason});
    }
    // El registro genera <ID>Capabilities.h: un ID con ese sufijo podría tapar la cabecera de otro proyecto.
    if (Text::Lower(name).ends_with("capabilities")) {
      problems.push_back({file, field, quoted + " must not end with 'Capabilities' (reserved for generated headers)"});
    }
  }

  void ValidateDescriptor(const Descriptor &descriptor, const Catalog &catalog, std::vector<Problem> &problems) {
    const std::string &file = descriptor.file;
    ValidateIdentifier(descriptor.id, catalog, file, "id", false, problems);
    if (Text::IsIdentifier(descriptor.id) && file != DescriptorPath(descriptor.id)) {
      problems.push_back({file, "id", "is '" + descriptor.id + "' but the descriptor must be " + DescriptorPath(descriptor.id)});
    }
    if (descriptor.catalogVersion != catalog.catalogVersion) {
      problems.push_back({file, "catalogVersion",
                          "pins catalog version " + std::to_string(descriptor.catalogVersion) + " but the active catalog is version " +
                              std::to_string(catalog.catalogVersion) + "; migrate the descriptor before using this catalog"});
    }

    ValidateText(descriptor.menu.title, 1, MAX_TITLE_LENGTH, file, "menu.title", problems);
    ValidateText(descriptor.menu.controls, 0, MAX_CONTROLS_LENGTH, file, "menu.controls", problems);
    if (descriptor.menu.order && (*descriptor.menu.order < 1 || *descriptor.menu.order > MAX_MENU_ORDER)) {
      problems.push_back({file, "menu.order", "must be a whole number between 1 and " + std::to_string(MAX_MENU_ORDER)});
    }

    std::map<std::string, std::string> lowered; // nombre en minúsculas -> nombre declarado
    for (std::size_t i = 0; i < descriptor.parts.size(); ++i) {
      const std::string field = "parts[" + std::to_string(i) + "]";
      const std::string &part = descriptor.parts[i];
      ValidateIdentifier(part, catalog, file, field, true, problems);
      if (const auto [it, inserted] = lowered.emplace(Text::Lower(part), part); !inserted && it->second != part) {
        problems.push_back({file, field, "'" + part + "' and '" + it->second + "' are the same file on Windows"});
      }
    }
    for (std::size_t i = 0; i < descriptor.assets.size(); ++i) {
      if (const std::string cause = Text::RelativePathProblem(descriptor.assets[i]); !cause.empty()) {
        problems.push_back({file, "assets[" + std::to_string(i) + "]", cause});
      }
    }
    for (const auto &[capability, option] : descriptor.enableWhen) {
      if (!catalog.HasBuildOption(option)) {
        problems.push_back({file, "enableWhen." + capability, "names the unregistered build option '" + option + "'"});
      }
    }
    if (const auto &reference = descriptor.characterCatalog) {
      if (!IsCatalogId(reference->catalogId)) {
        problems.push_back({file, "characterCatalog.catalogId", "must use lowercase ASCII letters, digits, '.', '_' or '-'"});
      }
      if (!IsArtVersion(reference->catalogVersion)) {
        problems.push_back({file, "characterCatalog.catalogVersion", "must be an exact version like \"1.0.0\""});
      }
      if (const std::string cause = Text::RelativePathProblem(reference->manifest); !cause.empty()) {
        problems.push_back({file, "characterCatalog.manifest", cause});
      } else if (!reference->manifest.ends_with(".json")) {
        problems.push_back({file, "characterCatalog.manifest", "must name the catalog's JSON manifest"});
      }
    }
  }

  std::string SerializeDescriptor(const Descriptor &descriptor) {
    Ordered json = Ordered::object();
    json["schemaVersion"] = descriptor.schemaVersion;
    json["catalogVersion"] = descriptor.catalogVersion;
    json["id"] = descriptor.id;
    json["profile"] = descriptor.profile;
    json["enable"] = descriptor.enable;
    json["disable"] = descriptor.disable;
    if (!descriptor.enableWhen.empty()) {
      Ordered conditions = Ordered::object();
      for (const auto &[capability, option] : descriptor.enableWhen) {
        conditions[capability] = option;
      }
      json["enableWhen"] = conditions;
    }
    if (!descriptor.parts.empty()) {
      json["parts"] = descriptor.parts;
    }
    if (!descriptor.assets.empty()) {
      json["assets"] = descriptor.assets;
    }
    json["menu"]["visible"] = descriptor.menu.visible;
    if (descriptor.menu.order) {
      json["menu"]["order"] = *descriptor.menu.order;
    }
    json["menu"]["title"] = descriptor.menu.title;
    json["menu"]["controls"] = descriptor.menu.controls;
    if (const auto &reference = descriptor.characterCatalog) {
      json["characterCatalog"]["catalogId"] = reference->catalogId;
      json["characterCatalog"]["catalogVersion"] = reference->catalogVersion;
      json["characterCatalog"]["manifest"] = reference->manifest;
    }
    return Pretty(json);
  }

  std::string SetAssetsInDescriptor(std::string_view bytes, const std::vector<std::string> &assets) {
    Ordered json = Ordered::parse(bytes.begin(), bytes.end());
    if (json.contains("assets") || assets.empty()) {
      if (assets.empty()) {
        json.erase("assets"); // sin assets el campo no se escribe, como hace create
      } else {
        json["assets"] = assets;
      }
      return Pretty(json);
    }
    // Sin "assets" se inserta antes de menu para que el archivo siga el orden del contrato.
    Ordered rebuilt = Ordered::object();
    bool inserted = false;
    for (auto it = json.begin(); it != json.end(); ++it) {
      if (!inserted && (it.key() == "menu" || it.key() == "characterCatalog")) {
        rebuilt["assets"] = assets;
        inserted = true;
      }
      rebuilt[it.key()] = it.value();
    }
    if (!inserted) {
      rebuilt["assets"] = assets;
    }
    return Pretty(rebuilt);
  }

  std::string SetMenuInDescriptor(std::string_view bytes, const MenuEntry &menu) {
    Ordered json = Ordered::parse(bytes.begin(), bytes.end());
    Ordered entry = Ordered::object(); // mismo orden de campos que publica create
    entry["visible"] = menu.visible;
    if (menu.order) {
      entry["order"] = *menu.order;
    }
    entry["title"] = menu.title;
    entry["controls"] = menu.controls;
    json["menu"] = entry; // una clave que ya existe conserva su sitio
    return Pretty(json);
  }

  std::string SetCharacterCatalogInDescriptor(std::string_view bytes, const CharacterCatalogRef &reference) {
    Ordered json = Ordered::parse(bytes.begin(), bytes.end());
    Ordered entry = Ordered::object(); // mismo orden de campos que publica create
    entry["catalogId"] = reference.catalogId;
    entry["catalogVersion"] = reference.catalogVersion;
    entry["manifest"] = reference.manifest;
    json["characterCatalog"] = entry; // una clave que ya existe conserva su sitio; si no, va la última, como en create
    return Pretty(json);
  }

  std::string AddPartToDescriptor(std::string_view bytes, std::string_view part) {
    Ordered json = Ordered::parse(bytes.begin(), bytes.end());
    if (json.contains("parts")) {
      json["parts"].push_back(std::string(part));
      return Pretty(json);
    }
    // Sin "parts" se inserta antes de assets/menu para que el archivo siga el orden del contrato.
    Ordered rebuilt = Ordered::object();
    bool inserted = false;
    for (auto it = json.begin(); it != json.end(); ++it) {
      if (!inserted && (it.key() == "assets" || it.key() == "menu" || it.key() == "characterCatalog")) {
        rebuilt["parts"] = Ordered::array({std::string(part)});
        inserted = true;
      }
      rebuilt[it.key()] = it.value();
    }
    if (!inserted) {
      rebuilt["parts"] = Ordered::array({std::string(part)});
    }
    return Pretty(rebuilt);
  }
} // namespace AeProject
