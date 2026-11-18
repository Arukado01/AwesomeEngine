#include "Editor/LayoutStore.h"

#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    constexpr const char *SESSION_FILE = "session.json";
    constexpr const char *LAYOUT_FOLDER = "layouts";
    constexpr const char *LAYOUT_EXTENSION = ".json";
    constexpr std::size_t MAX_STEM_LENGTH = 40; // deja margen a las rutas largas de Windows
    constexpr int MAX_SAME_STEM = 999; // distribuciones cuyos nombres dan el mismo nombre de archivo
    constexpr unsigned MAX_WINDOW_SIDE = 16384; // por encima no es una ventana: el dato está corrupto

    // Letra base de cada carácter de U+00C0 a U+00FF; '-' donde no hay una (×, Þ, ÷, þ).
    constexpr std::string_view LATIN1_BASE = "aaaaaaaceeeeiiiidnooooo-ouuuuy-saaaaaaaceeeeiiiidnooooo-ouuuuy-y";

    std::string Name(const std::filesystem::path &file) { return AeProject::Text::PathToUtf8(file); }

    nlohmann::json ToJson(const Layout &layout) {
      nlohmann::json panels = nlohmann::json::object();
      for (const auto &[id, open] : layout.panels) {
        panels[id] = open;
      }
      nlohmann::json data = nlohmann::json::object();
      data["name"] = layout.name;
      data["workspace"] = layout.workspace;
      data["panels"] = std::move(panels);
      data["imgui"] = layout.imgui;
      if (!layout.monitors.empty()) {
        nlohmann::json monitors = nlohmann::json::array();
        for (const PanelAnchor &anchor : layout.monitors) {
          monitors.push_back({{"panel", anchor.panel}, {"monitor", anchor.monitor}, {"x", anchor.x}, {"y", anchor.y}});
        }
        data["monitors"] = std::move(monitors); // solo si algún panel vivía fuera: las distribuciones de siempre no cambian
      }
      return data;
    }

    // Devuelve el campo y la causa del primer problema; vacío si la distribución se leyó entera.
    std::string FromJson(const nlohmann::json &data, Layout &layout) {
      if (!data.is_object()) {
        return "expected a JSON object";
      }
      Layout read;
      if (const auto name = data.find("name"); name != data.end()) {
        if (!name->is_string()) {
          return "field 'name': expected text";
        }
        read.name = name->get<std::string>();
      }
      if (const auto workspace = data.find("workspace"); workspace != data.end()) {
        if (!workspace->is_string()) {
          return "field 'workspace': expected text";
        }
        read.workspace = workspace->get<std::string>();
      }
      const auto panels = data.find("panels");
      if (panels == data.end() || !panels->is_object()) {
        return "field 'panels': expected an object of panel id and open state";
      }
      for (const auto &[id, open] : panels->items()) {
        if (!open.is_boolean()) {
          return "field 'panels." + id + "': expected true or false";
        }
        read.panels[id] = open.get<bool>();
      }
      const auto imgui = data.find("imgui");
      if (imgui == data.end() || !imgui->is_string()) {
        return "field 'imgui': expected text";
      }
      read.imgui = imgui->get<std::string>();
      // Opcional: las distribuciones anteriores a 4E.4 no lo traen y sus paneles se recolocan solo si quedan fuera de todo monitor.
      if (const auto monitors = data.find("monitors"); monitors != data.end()) {
        if (!monitors->is_array()) {
          return "field 'monitors': expected a list of panels and their monitor";
        }
        for (std::size_t index = 0; index < monitors->size(); ++index) {
          const nlohmann::json &item = (*monitors)[index];
          const bool valid = item.is_object() && item.contains("panel") && item["panel"].is_string() && item.contains("monitor") &&
                             item["monitor"].is_string() && item.contains("x") && item["x"].is_number_integer() && item.contains("y") &&
                             item["y"].is_number_integer();
          if (!valid) {
            return "field 'monitors[" + std::to_string(index) + "]': expected panel, monitor, x and y";
          }
          read.monitors.push_back({item["panel"].get<std::string>(), item["monitor"].get<std::string>(), item["x"].get<int>(), item["y"].get<int>()});
        }
      }
      layout = std::move(read);
      return {};
    }

    // Un lado de la ventana guardado en la sesión; 0 si falta o no es creíble.
    unsigned WindowSide(const nlohmann::json &window, const char *field) {
      const auto value = window.find(field);
      if (value == window.end() || !value->is_number_unsigned()) {
        return 0;
      }
      const auto side = value->get<unsigned long long>();
      return side <= MAX_WINDOW_SIDE ? static_cast<unsigned>(side) : 0u;
    }
  } // namespace

  LayoutNameProblem CheckLayoutName(std::string_view name) {
    if (name.empty()) {
      return LayoutNameProblem::Empty;
    }
    if (!AeProject::Text::IsValidUtf8(name) || name.front() == ' ' || name.back() == ' ') {
      return LayoutNameProblem::InvalidCharacter;
    }
    if (std::ranges::any_of(name, [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7F; })) {
      return LayoutNameProblem::InvalidCharacter; // tabuladores, saltos de línea y demás caracteres de control
    }
    if (AeProject::Text::CodePoints(name) > MAX_LAYOUT_NAME_LENGTH) {
      return LayoutNameProblem::TooLong;
    }
    return LayoutNameProblem::None;
  }

  std::string LayoutFileStem(std::string_view name) {
    std::string stem;
    const auto separate = [&stem] {
      if (!stem.empty() && stem.back() != '-') {
        stem += '-'; // todo lo que no es letra ni dígito se resume en un guion
      }
    };
    for (std::size_t i = 0; i < name.size() && stem.size() < MAX_STEM_LENGTH; ++i) {
      const auto byte = static_cast<unsigned char>(name[i]);
      if (byte >= 'A' && byte <= 'Z') {
        stem += static_cast<char>(byte - 'A' + 'a');
      } else if ((byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9')) {
        stem += static_cast<char>(byte);
      } else if (byte == 0xC3 && i + 1 < name.size() && (static_cast<unsigned char>(name[i + 1]) & 0xC0) == 0x80) {
        // U+00C0 a U+00FF en UTF-8 es 0xC3 seguido de 0x80..0xBF: las vocales con tilde y la eñe pasan a su letra base.
        const char base = LATIN1_BASE[static_cast<unsigned char>(name[++i]) - 0x80];
        if (base == '-') {
          separate();
        } else {
          stem += base;
        }
      } else {
        separate();
      }
    }
    while (!stem.empty() && stem.back() == '-') {
      stem.pop_back();
    }
    if (stem.empty() || AeProject::Text::IsWindowsDeviceName(stem)) {
      stem = "layout" + (stem.empty() ? std::string() : "-" + stem); // CON, NUL...: Windows no deja crear esos archivos
    }
    return stem;
  }

  LayoutStore::LayoutStore(std::filesystem::path home, std::filesystem::path sessionFile)
      : home_(std::move(home)), session_(sessionFile.empty() ? home_ / SESSION_FILE : std::move(sessionFile), SESSION_SCHEMA_VERSION) {}

  std::vector<LayoutEntry> LayoutStore::List() const {
    std::vector<LayoutEntry> entries;
    std::error_code ec;
    // No se entra en subcarpetas ni se siguen enlaces: solo los archivos que el propio editor deja aquí.
    for (std::filesystem::directory_iterator it(Folder(), ec), end; !ec && it != end; it.increment(ec)) {
      std::error_code status;
      if (!it->is_regular_file(status) || it->is_symlink(status) || it->path().extension() != LAYOUT_EXTENSION) {
        continue;
      }
      LayoutEntry entry;
      entry.file = it->path();
      Document document(entry.file, LAYOUT_SCHEMA_VERSION);
      nlohmann::json data;
      const DocumentResult result = document.Load(data);
      if (result.status == DocumentStatus::Missing) {
        continue; // archivo vacío: no hay distribución que ofrecer
      }
      entry.status = result.status;
      entry.message = result.message;
      if (result) {
        Layout layout;
        std::string problem = FromJson(data, layout);
        if (problem.empty() && CheckLayoutName(layout.name) != LayoutNameProblem::None) {
          problem = "field 'name': missing or not an accepted layout name";
        }
        if (problem.empty()) {
          entry.name = std::move(layout.name);
        } else {
          entry.status = DocumentStatus::Damaged;
          entry.message = Name(entry.file) + ": " + problem;
        }
      }
      entries.push_back(std::move(entry));
    }
    std::ranges::sort(entries, [](const LayoutEntry &a, const LayoutEntry &b) {
      const bool aUsable = a.status == DocumentStatus::Ok, bUsable = b.status == DocumentStatus::Ok;
      if (aUsable != bUsable) {
        return aUsable; // las que se pueden cargar, primero
      }
      return aUsable ? a.name < b.name : a.file < b.file;
    });
    return entries;
  }

  bool LayoutStore::Exists(std::string_view name) const {
    const std::vector<LayoutEntry> entries = List();
    return std::ranges::any_of(entries, [name](const LayoutEntry &entry) { return entry.status == DocumentStatus::Ok && entry.name == name; });
  }

  DocumentResult LayoutStore::Save(const Layout &layout) {
    if (CheckLayoutName(layout.name) != LayoutNameProblem::None) {
      return {DocumentStatus::Invalid, "layout name not accepted"};
    }
    std::filesystem::path target;
    for (const LayoutEntry &entry : List()) {
      if (entry.status == DocumentStatus::Ok && entry.name == layout.name) {
        target = entry.file; // la misma distribución: se sustituye su archivo
        break;
      }
    }
    if (target.empty()) {
      // Nombre de archivo libre: nunca se reutiliza el de otra distribución ni el de un archivo dañado.
      const std::string stem = LayoutFileStem(layout.name);
      for (int number = 1; number <= MAX_SAME_STEM && target.empty(); ++number) {
        const std::filesystem::path candidate = Folder() / (stem + (number == 1 ? "" : "-" + std::to_string(number)) + LAYOUT_EXTENSION);
        std::error_code ec;
        if (!std::filesystem::exists(std::filesystem::symlink_status(candidate, ec))) {
          target = candidate;
        }
      }
      if (target.empty()) {
        return {DocumentStatus::IoError, Name(Folder()) + ": no free file name for the layout '" + layout.name + "'"};
      }
    }
    Document document(target, LAYOUT_SCHEMA_VERSION);
    return document.Save(ToJson(layout));
  }

  DocumentResult LayoutStore::Load(std::string_view name, Layout &layout) const {
    for (const LayoutEntry &entry : List()) {
      if (entry.status != DocumentStatus::Ok || entry.name != name) {
        continue;
      }
      Document document(entry.file, LAYOUT_SCHEMA_VERSION);
      nlohmann::json data;
      DocumentResult result = document.Load(data);
      if (!result) {
        return result;
      }
      if (const std::string problem = FromJson(data, layout); !problem.empty()) {
        return {DocumentStatus::Damaged, Name(entry.file) + ": " + problem};
      }
      return result;
    }
    return {DocumentStatus::Missing, "no layout named '" + std::string(name) + "'"};
  }

  DocumentResult LayoutStore::LoadSession(Session &session) {
    nlohmann::json data;
    DocumentResult result = session_.Load(data);
    if (!result) {
      return result;
    }
    Session read;
    const auto layout = data.find("layout");
    const std::string problem = layout == data.end() ? std::string("field 'layout': missing") : FromJson(*layout, read.layout);
    if (!problem.empty()) {
      session_.Reject(); // JSON válido con otra forma: al guardar se aparta, no se pisa
      return {DocumentStatus::Damaged, Name(session_.File()) + ": " + problem};
    }
    if (const auto window = data.find("window"); window != data.end() && window->is_object()) {
      read.window.width = WindowSide(*window, "width");
      read.window.height = WindowSide(*window, "height");
      const auto maximized = window->find("maximized");
      read.window.maximized = maximized != window->end() && maximized->is_boolean() && maximized->get<bool>();
    }
    if (const auto scene = data.find("scene"); scene != data.end() && scene->is_string()) {
      read.scene = scene->get<std::string>(); // si ya no existe, el motor arranca en el menú
    }
    session = std::move(read);
    return result;
  }

  DocumentResult LayoutStore::SaveSession(const Session &session) {
    nlohmann::json data = nlohmann::json::object();
    data["layout"] = ToJson(session.layout);
    data["window"] = {{"width", session.window.width}, {"height", session.window.height}, {"maximized", session.window.maximized}};
    if (!session.scene.empty()) {
      data["scene"] = session.scene; // solo el editor de una raíz: el gestor no tiene juego
    }
    return session_.Save(std::move(data));
  }
} // namespace AeEditor
