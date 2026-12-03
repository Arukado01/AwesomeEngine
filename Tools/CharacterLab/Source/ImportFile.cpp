#include "CharacterLab/ImportFile.h"
#include "CharacterLab/DrawingFile.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <exception>
#include <initializer_list>
#include <limits>
#include <utility>

namespace AeCharacterLab {
  namespace {
    using Json = nlohmann::json;
    using OrderedJson = nlohmann::ordered_json;

    std::string Lower(std::string_view text) {
      std::string lower(text);
      std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return lower;
    }

    // Campos exactos de un objeto: ni falta ninguno ni sobra otro.
    bool ExactFields(const Json &object, std::initializer_list<std::string_view> fields, const std::string &where, std::string &problem) {
      if (!object.is_object()) {
        problem = where + "must be an object";
        return false;
      }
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

    bool AsInt(const Json &item, const std::string &where, int &value, std::string &problem) {
      if (!item.is_number_integer() || item.get<long long>() < std::numeric_limits<int>::min() || item.get<long long>() > std::numeric_limits<int>::max()) {
        problem = where + "must be an integer";
        return false;
      }
      value = static_cast<int>(item.get<long long>());
      return true;
    }

    bool ReadInt(const Json &object, std::string_view field, const std::string &where, int &value, std::string &problem) {
      return AsInt(object.at(std::string(field)), where + "field '" + std::string(field) + "' ", value, problem);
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

    bool ReadString(const Json &object, std::string_view field, const std::string &where, std::string &value, std::string &problem) {
      const Json &item = object.at(std::string(field));
      if (!item.is_string()) {
        problem = where + "field '" + std::string(field) + "' must be text";
        return false;
      }
      value = item.get<std::string>();
      return true;
    }

    bool ReadStrings(const Json &object, std::string_view field, const std::string &where, std::vector<std::string> &values, std::string &problem) {
      const Json &item = object.at(std::string(field));
      if (!item.is_array() || !std::ranges::all_of(item, [](const Json &value) { return value.is_string(); })) {
        problem = where + "field '" + std::string(field) + "' must be a list of texts";
        return false;
      }
      values = item.get<std::vector<std::string>>();
      return true;
    }

    // Una lista de enteros de tamaño fijo: [x, y] o [x, y, ancho, alto].
    bool ReadInts(const Json &item, std::size_t count, const std::string &where, std::vector<int> &values, std::string &problem) {
      if (!item.is_array() || item.size() != count) {
        problem = where + "must be a list of " + std::to_string(count) + " integers";
        return false;
      }
      values.assign(count, 0);
      for (std::size_t i = 0; i < count; ++i) {
        if (!AsInt(item[i], where, values[i], problem)) {
          return false;
        }
      }
      return true;
    }

    OrderedJson FieldsJson(const std::vector<LayoutField> &fields) {
      OrderedJson list = OrderedJson::array();
      for (const LayoutField &field : fields) {
        OrderedJson entry;
        entry["name"] = field.name;
        entry["count"] = field.count;
        entry["role"] = std::string(FieldRoleName(field.role));
        entry["values"] = field.values;
        entry["pick"] = field.pick;
        list.push_back(std::move(entry));
      }
      return list;
    }

    bool ReadFields(const Json &item, const std::string &where, std::vector<LayoutField> &fields, std::string &problem) {
      if (!item.is_array() || item.size() > MAX_LAYOUT_FIELDS) {
        problem = where + "must be a list of at most 6 fields";
        return false;
      }
      for (std::size_t i = 0; i < item.size(); ++i) {
        const std::string at = where + "field " + std::to_string(i) + ": ";
        const Json &entry = item[i];
        if (!ExactFields(entry, {"name", "count", "role", "values", "pick"}, at, problem)) {
          return false;
        }
        LayoutField field;
        std::string role;
        if (!ReadString(entry, "name", at, field.name, problem) || !ReadInt(entry, "count", at, field.count, problem) ||
            !ReadString(entry, "role", at, role, problem) || !ReadStrings(entry, "values", at, field.values, problem) ||
            !ReadInt(entry, "pick", at, field.pick, problem)) {
          return false;
        }
        const std::optional<FieldRole> parsed = ParseFieldRole(role);
        if (!parsed) {
          problem = at + "'" + role + "' is not a role (frame, action, view, variant, fragment, pick or ignore)";
          return false;
        }
        field.role = *parsed;
        fields.push_back(std::move(field));
      }
      return true;
    }
  } // namespace

  std::filesystem::path ImportsFolder(const std::filesystem::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "imports";
  }

  std::optional<std::string> WriteImport(const ImportSheet &sheet, std::string &problem) {
    OrderedJson head;
    head["format"] = std::string(IMPORT_FORMAT);
    head["schemaVersion"] = IMPORT_SCHEMA;
    head["source"] = OrderedJson{{"name", sheet.Source()}, {"width", sheet.Image().Width()}, {"height", sheet.Image().Height()}, {"sha256", sheet.Sha256()}};
    head["cut"] = std::string(CutModeName(sheet.Mode()));
    const GridSpec &grid = sheet.Grid();
    head["grid"] = OrderedJson{{"origin", {grid.originX, grid.originY}},
                               {"cell", {grid.cellWidth, grid.cellHeight}},
                               {"spacing", {grid.spacingX, grid.spacingY}},
                               {"columns", grid.columns},
                               {"rows", grid.rows}};
    head["pivot"] = {sheet.DefaultPivot().x, sheet.DefaultPivot().y};
    head["trim"] = sheet.Trim();
    const PartSpec &part = sheet.Part();
    OrderedJson fragments = OrderedJson::array();
    for (const FragmentSpec &fragment : part.fragments) {
      fragments.push_back(OrderedJson{{"fragmentId", fragment.id}, {"layer", fragment.layer}, {"socket", fragment.socket}, {"channel", fragment.channel}});
    }
    OrderedJson partJson;
    partJson["partId"] = part.id;
    partJson["slot"] = part.slot;
    partJson["family"] = part.family;
    partJson["rig"] = part.rig;
    partJson["variants"] = part.variants;
    partJson["channels"] = part.channels;
    partJson["mirror"] = part.mirror;
    partJson["fragments"] = std::move(fragments);
    head["part"] = std::move(partJson);
    head["layout"] = OrderedJson{{"columns", FieldsJson(sheet.Layout().columns)}, {"rows", FieldsJson(sheet.Layout().rows)}};

    // Una celda por línea: una hoja de 2688 celdas se sigue leyendo y comparando a simple vista.
    std::string text = head.dump(2);
    if (text.size() < 2 || text.substr(text.size() - 2) != "\n}") {
      problem = "the draft header could not be written";
      return std::nullopt;
    }
    text.resize(text.size() - 2);
    text += ",\n  \"cells\": [";
    const std::vector<ImportCell> &cells = sheet.Cells();
    for (std::size_t i = 0; i < cells.size(); ++i) {
      const ImportCell &cell = cells[i];
      OrderedJson entry;
      entry["rect"] = {cell.rect.x, cell.rect.y, cell.rect.width, cell.rect.height};
      entry["grid"] = {cell.column, cell.row};
      entry["kept"] = cell.kept;
      entry["blank"] = cell.blank;
      entry["pivot"] = cell.pivot ? OrderedJson{cell.pivot->x, cell.pivot->y} : OrderedJson(nullptr);
      entry["fragment"] = cell.label.fragment;
      entry["variant"] = cell.label.variant;
      entry["action"] = cell.label.action;
      entry["view"] = cell.label.view ? OrderedJson(std::string(CharacterViewName(*cell.label.view))) : OrderedJson(nullptr);
      entry["frame"] = cell.label.frame;
      text += (i == 0 ? "\n    " : ",\n    ") + entry.dump();
    }
    text += cells.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return text;
  }

  std::optional<ImportSheet> ReadImport(std::string_view bytes, Bitmap image, std::string_view sha256, std::string &problem) {
    Json json;
    try {
      json = Json::parse(bytes);
    } catch (const std::exception &cause) {
      problem = std::string("not valid JSON: ") + cause.what();
      return std::nullopt;
    }
    if (!ExactFields(json, {"format", "schemaVersion", "source", "cut", "grid", "pivot", "trim", "part", "layout", "cells"}, "", problem)) {
      return std::nullopt;
    }
    std::string format;
    int schema = 0;
    if (!ReadString(json, "format", "", format, problem) || !ReadInt(json, "schemaVersion", "", schema, problem)) {
      return std::nullopt;
    }
    if (format != IMPORT_FORMAT) {
      problem = "field 'format' must be '" + std::string(IMPORT_FORMAT) + "'";
      return std::nullopt;
    }
    if (schema != IMPORT_SCHEMA) {
      problem = "schemaVersion " + std::to_string(schema) + " is not supported; this CharacterLab reads version " + std::to_string(IMPORT_SCHEMA);
      return std::nullopt;
    }

    // Origen: el PNG de al lado es el mismo que se importó, byte a byte.
    const Json &source = json.at("source");
    std::string name, recorded;
    int width = 0, height = 0;
    if (!ExactFields(source, {"name", "width", "height", "sha256"}, "source: ", problem) || !ReadString(source, "name", "source: ", name, problem) ||
        !ReadInt(source, "width", "source: ", width, problem) || !ReadInt(source, "height", "source: ", height, problem) ||
        !ReadString(source, "sha256", "source: ", recorded, problem)) {
      return std::nullopt;
    }
    if (recorded != sha256) {
      problem = "the image next to the draft changed: its fingerprint is " + std::string(sha256) + ", the draft expects " + recorded;
      return std::nullopt;
    }
    if (width != image.Width() || height != image.Height()) {
      problem = "the draft describes a " + std::to_string(width) + "x" + std::to_string(height) + " image, but it is " + std::to_string(image.Width()) + "x" +
                std::to_string(image.Height());
      return std::nullopt;
    }

    std::string cut;
    if (!ReadString(json, "cut", "", cut, problem)) {
      return std::nullopt;
    }
    const std::optional<CutMode> mode = ParseCutMode(cut);
    if (!mode) {
      problem = "'" + cut + "' is not a way of cutting (whole, grid, manual or alpha)";
      return std::nullopt;
    }
    const Json &gridJson = json.at("grid");
    GridSpec grid;
    std::vector<int> origin, cell, spacing;
    if (!ExactFields(gridJson, {"origin", "cell", "spacing", "columns", "rows"}, "grid: ", problem) ||
        !ReadInts(gridJson.at("origin"), 2, "grid: field 'origin' ", origin, problem) || !ReadInts(gridJson.at("cell"), 2, "grid: field 'cell' ", cell, problem) ||
        !ReadInts(gridJson.at("spacing"), 2, "grid: field 'spacing' ", spacing, problem) || !ReadInt(gridJson, "columns", "grid: ", grid.columns, problem) ||
        !ReadInt(gridJson, "rows", "grid: ", grid.rows, problem)) {
      return std::nullopt;
    }
    grid.originX = origin[0];
    grid.originY = origin[1];
    grid.cellWidth = cell[0];
    grid.cellHeight = cell[1];
    grid.spacingX = spacing[0];
    grid.spacingY = spacing[1];
    std::vector<int> pivotValues;
    bool trim = true;
    if (!ReadInts(json.at("pivot"), 2, "field 'pivot' ", pivotValues, problem) || !ReadBool(json, "trim", "", trim, problem)) {
      return std::nullopt;
    }

    const Json &partJson = json.at("part");
    PartSpec part;
    if (!ExactFields(partJson, {"partId", "slot", "family", "rig", "variants", "channels", "mirror", "fragments"}, "part: ", problem) ||
        !ReadString(partJson, "partId", "part: ", part.id, problem) || !ReadString(partJson, "slot", "part: ", part.slot, problem) ||
        !ReadString(partJson, "family", "part: ", part.family, problem) || !ReadString(partJson, "rig", "part: ", part.rig, problem) ||
        !ReadStrings(partJson, "variants", "part: ", part.variants, problem) || !ReadStrings(partJson, "channels", "part: ", part.channels, problem) ||
        !ReadBool(partJson, "mirror", "part: ", part.mirror, problem)) {
      return std::nullopt;
    }
    const Json &fragments = partJson.at("fragments");
    if (!fragments.is_array()) {
      problem = "part: field 'fragments' must be a list";
      return std::nullopt;
    }
    for (std::size_t i = 0; i < fragments.size(); ++i) {
      const std::string at = "part: fragment " + std::to_string(i) + ": ";
      FragmentSpec fragment;
      if (!ExactFields(fragments[i], {"fragmentId", "layer", "socket", "channel"}, at, problem) ||
          !ReadString(fragments[i], "fragmentId", at, fragment.id, problem) || !ReadString(fragments[i], "layer", at, fragment.layer, problem) ||
          !ReadString(fragments[i], "socket", at, fragment.socket, problem) || !ReadString(fragments[i], "channel", at, fragment.channel, problem)) {
        return std::nullopt;
      }
      part.fragments.push_back(std::move(fragment));
    }

    const Json &layoutJson = json.at("layout");
    SheetLayout layout;
    if (!ExactFields(layoutJson, {"columns", "rows"}, "layout: ", problem) || !ReadFields(layoutJson.at("columns"), "layout: columns: ", layout.columns, problem) ||
        !ReadFields(layoutJson.at("rows"), "layout: rows: ", layout.rows, problem)) {
      return std::nullopt;
    }

    const Json &cellsJson = json.at("cells");
    if (!cellsJson.is_array() || cellsJson.size() > MAX_CELLS) {
      problem = "field 'cells' must be a list of at most " + std::to_string(MAX_CELLS) + " cells";
      return std::nullopt;
    }
    std::vector<ImportCell> cells;
    cells.reserve(cellsJson.size());
    for (std::size_t i = 0; i < cellsJson.size(); ++i) {
      const std::string at = "cell " + std::to_string(i) + ": ";
      const Json &entry = cellsJson[i];
      if (!ExactFields(entry, {"rect", "grid", "kept", "blank", "pivot", "fragment", "variant", "action", "view", "frame"}, at, problem)) {
        return std::nullopt;
      }
      ImportCell item;
      std::vector<int> rect, position;
      if (!ReadInts(entry.at("rect"), 4, at + "field 'rect' ", rect, problem) || !ReadInts(entry.at("grid"), 2, at + "field 'grid' ", position, problem) ||
          !ReadBool(entry, "kept", at, item.kept, problem) || !ReadBool(entry, "blank", at, item.blank, problem) ||
          !ReadString(entry, "fragment", at, item.label.fragment, problem) || !ReadString(entry, "variant", at, item.label.variant, problem) ||
          !ReadString(entry, "action", at, item.label.action, problem) || !ReadInt(entry, "frame", at, item.label.frame, problem)) {
        return std::nullopt;
      }
      item.rect = {rect[0], rect[1], rect[2], rect[3]};
      item.column = position[0];
      item.row = position[1];
      if (!entry.at("pivot").is_null()) {
        std::vector<int> pivot;
        if (!ReadInts(entry.at("pivot"), 2, at + "field 'pivot' ", pivot, problem)) {
          return std::nullopt;
        }
        item.pivot = Point{pivot[0], pivot[1]};
      }
      if (const Json &view = entry.at("view"); !view.is_null()) {
        item.label.view = view.is_string() ? ParseCharacterView(view.get<std::string>()) : std::nullopt;
        if (!item.label.view) {
          problem = at + "field 'view' must be null or a view (N, NE, E, SE, S, SW, W or NW)";
          return std::nullopt;
        }
      }
      cells.push_back(std::move(item));
    }
    return ImportSheet::Restore(std::move(image), std::move(name), std::string(sha256), *mode, grid, Point{pivotValues[0], pivotValues[1]}, trim,
                                std::move(cells), std::move(part), std::move(layout), problem);
  }

  std::vector<std::string> ListImports(const std::filesystem::path &folder) {
    std::vector<std::string> names;
    std::error_code error;
    for (const std::filesystem::directory_entry &entry : std::filesystem::directory_iterator(folder, error)) {
      std::error_code kind;
      if (!entry.is_regular_file(kind) || entry.path().extension() != ".json") {
        continue;
      }
      const std::string name = AeProject::Text::PathToUtf8(entry.path().stem());
      std::filesystem::path png = entry.path();
      png.replace_extension(".png");
      std::string ignored;
      std::error_code exists;
      if (ValidDrawingName(name, ignored) && std::filesystem::is_regular_file(png, exists)) {
        names.push_back(name);
      }
    }
    std::ranges::sort(names, [](const std::string &a, const std::string &b) {
      const std::string la = Lower(a);
      const std::string lb = Lower(b);
      return la != lb ? la < lb : a < b;
    });
    return names;
  }

  std::string SaveImport(const std::filesystem::path &folder, std::string_view name, const ImportSheet &sheet) {
    const std::filesystem::path file = folder / AeProject::Text::PathFromUtf8(std::string(name) + ".json");
    std::string problem;
    const std::optional<std::string> bytes = WriteImport(sheet, problem);
    if (!bytes) {
      return AeProject::Text::PathToUtf8(file) + ": " + problem;
    }
    return WriteAtomically(file, *bytes);
  }

  std::optional<ImportSheet> LoadImport(const std::filesystem::path &folder, std::string_view name, std::string &problem) {
    const std::filesystem::path json = folder / AeProject::Text::PathFromUtf8(std::string(name) + ".json");
    const std::filesystem::path png = folder / AeProject::Text::PathFromUtf8(std::string(name) + ".png");
    std::optional<std::string> pngBytes;
    std::optional<std::string> jsonBytes;
    try {
      pngBytes = AeProject::Files::Read(png);
      jsonBytes = AeProject::Files::Read(json);
    } catch (const std::exception &cause) {
      problem = AeProject::Text::PathToUtf8(folder) + ": " + cause.what();
      return std::nullopt;
    }
    if (!pngBytes || !jsonBytes) {
      problem = AeProject::Text::PathToUtf8(pngBytes ? json : png) + ": does not exist";
      return std::nullopt;
    }
    std::optional<Bitmap> image = ReadPngBytes(*pngBytes, problem);
    if (!image) {
      problem = AeProject::Text::PathToUtf8(png) + ": " + problem;
      return std::nullopt;
    }
    std::optional<ImportSheet> sheet = ReadImport(*jsonBytes, std::move(*image), Sha256Hex(*pngBytes), problem);
    if (!sheet) {
      problem = AeProject::Text::PathToUtf8(json) + ": " + problem;
    }
    return sheet;
  }
} // namespace AeCharacterLab
