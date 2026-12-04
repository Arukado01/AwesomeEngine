#include "CharacterLab/Candidate.h"
#include "CharacterLab/Appearance.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <exception>
#include <system_error>
#include <utility>

namespace AeCharacterLab {
  namespace {
    namespace fs = std::filesystem;
    using OrderedJson = nlohmann::ordered_json;

    constexpr std::string_view PART_FILE = "parts/characterlab-part.json"; // relativos a la carpeta de la versión, como cita el manifiesto
    constexpr std::string_view DEFINITION_FILE = "definitions/characterlab-preview.json";

    std::string Lower(std::string_view text) {
      std::string lower(text);
      std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return lower;
    }

    std::vector<std::string> Split(std::string_view text, char separator) {
      std::vector<std::string> parts;
      std::size_t start = 0;
      for (std::size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == separator) {
          parts.emplace_back(text.substr(start, i - start));
          start = i + 1;
        }
      }
      return parts;
    }

    // Copia una carpeta entera sin seguir enlaces: el candidato nunca escribe a través de ellos en el catálogo activo.
    void CopyTree(const fs::path &from, const fs::path &to) {
      fs::create_directories(to);
      fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::skip_symlinks);
    }

    void Fail(CandidateCheck &check, std::string problem) { check.problems.push_back(std::move(problem)); }

    // Dónde va cada cosa del candidato: el manifiesto vive en Characters/<dueño>/<versión>/ y sus páginas en Textures/<dueño>/<versión>/.
    struct Layout {
      std::string owner;
      std::string version;
      std::string pageId;
      std::string texture;
    };

    // Un slot de la definición de vista previa: obligatorio, con su pieza como única admitida y como reserva.
    OrderedJson SlotJson(const std::string &slot, const std::string &part) {
      OrderedJson json;
      json["slot"] = slot;
      json["required"] = true;
      json["fallback"] = part;
      json["accepts"] = OrderedJson::array({part});
      return json;
    }

    // Escribe en content los catálogos de la raíz con la pieza, su página y la definición de vista previa con esos slots.
    // Vacío si se escribió; si no, la causa.
    std::string WriteCandidate(const fs::path &root, const fs::path &content, const AeProject::CharacterCatalogRef &reference, const Layout &layout,
                               const ImportSheet &sheet, const PreparedPart &part, const fs::path &png, OrderedJson slots) {
      const fs::path versionFolder = content / "Characters" / AeProject::Text::PathFromUtf8(layout.owner) / AeProject::Text::PathFromUtf8(layout.version);
      const fs::path characters = root / "Content" / "Characters";
      if (!fs::is_directory(characters)) {
        return AeProject::Text::PathToUtf8(characters) + ": does not exist";
      }
      CopyTree(characters, content / "Characters");
      for (const fs::directory_entry &entry : fs::directory_iterator(characters)) {
        const fs::path textures = root / "Content" / "Textures" / entry.path().filename();
        if (entry.is_directory() && !AeProject::Files::IsLink(entry.path()) && fs::is_directory(textures) && !AeProject::Files::IsLink(textures)) {
          CopyTree(textures, content / "Textures" / entry.path().filename());
        }
      }

      // Manifiesto del candidato: el del proyecto con la pieza, su página y la definición de vista previa al final de sus listas.
      const fs::path manifestFile = content / AeProject::Text::PathFromUtf8(reference.manifest);
      const std::optional<std::string> manifestBytes = AeProject::Files::Read(manifestFile);
      if (!manifestBytes) {
        return reference.manifest + ": does not exist in the root's Content/";
      }
      OrderedJson manifest = OrderedJson::parse(*manifestBytes, nullptr, false);
      if (manifest.is_discarded() || !manifest.is_object()) {
        return reference.manifest + ": is not a JSON object";
      }
      for (const char *list : {"parts", "pages", "definitions"}) {
        if (!manifest.contains(list) || !manifest[list].is_array()) {
          return reference.manifest + ": needs a list of " + list + " to add the prepared part";
        }
      }
      const fs::path partFile = versionFolder / AeProject::Text::PathFromUtf8(std::string(PART_FILE));
      const fs::path definitionFile = versionFolder / AeProject::Text::PathFromUtf8(std::string(DEFINITION_FILE));
      const fs::path pageFile = content / "Textures" / AeProject::Text::PathFromUtf8(layout.texture);
      for (const fs::path &file : {partFile, definitionFile, pageFile}) {
        if (fs::exists(file)) {
          return AeProject::Text::PathToUtf8(file.lexically_relative(content)) + ": the catalog already has this file; CharacterLab reserves its name";
        }
      }
      // Una hoja que edita una pieza publicada (5C.3) la sustituye en el candidato: el registro con su partId sale del manifiesto.
      const PartSpec &spec = sheet.Part();
      OrderedJson parts = OrderedJson::array();
      for (const OrderedJson &entry : manifest["parts"]) {
        const std::optional<std::string> bytes = entry.is_string() ? AeProject::Files::Read(versionFolder / AeProject::Text::PathFromUtf8(entry.get<std::string>())) : std::nullopt;
        const OrderedJson record = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
        if (!(record.is_object() && record.contains("partId") && record["partId"] == spec.id)) {
          parts.push_back(entry);
        }
      }
      manifest["parts"] = std::move(parts);
      manifest["parts"].push_back(std::string(PART_FILE));
      manifest["definitions"].push_back(std::string(DEFINITION_FILE));
      manifest["pages"].push_back(OrderedJson{{"pageId", layout.pageId},
                                              {"texture", layout.texture},
                                              {"width", sheet.Image().Width()},
                                              {"height", sheet.Image().Height()},
                                              {"sha256", sheet.Sha256()}});

      // Definición de vista previa: los slots pedidos y el rig elegido.
      OrderedJson definition;
      definition["definitionId"] = std::string(PREVIEW_DEFINITION);
      definition["familyId"] = spec.family;
      definition["slots"] = std::move(slots);
      definition["representations"] = OrderedJson{{"2d", spec.rig}};

      AeProject::Files::Write(partFile, part.bytes);
      AeProject::Files::Write(definitionFile, definition.dump(2) + "\n");
      fs::create_directories(pageFile.parent_path());
      fs::copy_file(png, pageFile); // los bytes del PNG importado: su huella es la de la hoja
      AeProject::Files::Write(manifestFile, manifest.dump(2) + "\n");
      return {};
    }

    // El mismo servicio que el juego: si el Character System no lo valida entero, no hay catálogo. Deja en page la página de la hoja.
    std::shared_ptr<const CharacterCatalog2D> LoadCandidate(const fs::path &content, const AeProject::CharacterCatalogRef &reference,
                                                            const std::string &pageId, std::size_t &page, std::vector<std::string> &problems) {
      CharacterProblems found;
      CharacterCatalogReference catalogReference{reference.catalogId, reference.catalogVersion, reference.manifest};
      std::shared_ptr<const CharacterCatalog2D> catalog;
      try {
        catalog = CharacterCatalog2D::Load(content, catalogReference, found);
      } catch (const std::exception &cause) {
        catalog.reset();
        problems.push_back(std::string("the Character System could not read the candidate: ") + cause.what());
      }
      for (const CharacterProblem &problem : found) {
        problems.push_back(DescribeCharacterProblem(problem));
      }
      if (catalog) {
        const std::string identity = catalog->Identity();
        const auto &pages = catalog->Pages();
        const auto at = std::ranges::find_if(pages, [&](const CharacterPage2D &candidate) { return candidate.id == pageId && candidate.catalog == identity; });
        page = static_cast<std::size_t>(at - pages.begin());
      }
      return catalog;
    }
  } // namespace

  fs::path PreviewFolder(const fs::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "preview";
  }

  std::vector<CandidateSlot> AssemblySlots(const CharacterCatalog2D &catalog, const PartSpec &part) {
    // La definición activa: la primera que usa el rig de la pieza en 2D y tiene su slot.
    const CharacterDefinition *active = nullptr;
    for (const CharacterDefinition &definition : catalog.Model().Definitions()) {
      const auto representation = definition.representations.find("2d");
      if (representation != definition.representations.end() && representation->second == part.rig && definition.FindSlot(part.slot) != nullptr) {
        active = &definition;
        break;
      }
    }
    const CharacterRig2D *rig = catalog.FindRig(part.rig);
    if (active == nullptr || rig == nullptr) {
      return {};
    }
    std::vector<CandidateSlot> slots;
    bool others = false;
    for (const CharacterSlot &slot : active->slots) {
      if (slot.id == part.slot) {
        slots.push_back({slot.id, part.id});
        continue;
      }
      // La última del catálogo que ocupa el slot: la publicada más tarde, como la cabeza de la sesión anterior.
      std::string chosen;
      for (const CharacterPart &candidate : catalog.Model().Parts()) {
        const CharacterPart2D *art = catalog.FindArt(candidate.id);
        const bool fits = candidate.slot == slot.id && candidate.id != part.id && std::ranges::find(candidate.families, active->family) != candidate.families.end() &&
                          art != nullptr && DrawnForRig(*rig, *art); // cada fragmento en una capa y un socket del rig
        if (fits) {
          chosen = candidate.id;
        }
      }
      if (!chosen.empty()) {
        slots.push_back({slot.id, std::move(chosen)});
        others = true;
      }
    }
    return others ? slots : std::vector<CandidateSlot>{};
  }

  CandidateCheck CheckCandidate(const fs::path &root, const AeProject::CharacterCatalogRef &reference, const ImportSheet &sheet, std::string_view name,
                                const fs::path &png, const fs::path &folder, const std::vector<CandidateSlot> &slots) {
    CandidateCheck check;
    check.content = folder / "Content";
    // El manifiesto vive en Characters/<dueño>/<versión>/ y sus páginas en Textures/<dueño>/<versión>/ (03 y 05 §4).
    const std::vector<std::string> steps = Split(reference.manifest, '/');
    if (steps.size() != 4 || steps[0] != "Characters" || steps[1].empty() || steps[2].empty() || steps[3].empty()) {
      Fail(check, "the catalog manifest '" + reference.manifest + "' is not Characters/<owner>/<version>/<file>.json");
      return check;
    }
    Layout layout;
    layout.owner = steps[1];
    layout.version = steps[2];
    layout.pageId = "characterlab." + Lower(name);
    layout.texture = layout.owner + "/" + layout.version + "/characterlab-" + Lower(name) + ".png";

    // La pieza primero: si la hoja no se puede escribir, no hace falta copiar nada.
    std::optional<PreparedPart> part = sheet.BuildPart(layout.pageId, check.problems);
    if (!part) {
      return check;
    }
    check.regions = part->regions;

    // Definición de vista previa: un solo slot, obligatorio, con la pieza como reserva y el rig elegido.
    const PartSpec &spec = sheet.Part();
    try {
      if (!AeProject::Files::RemoveTree(folder)) {
        Fail(check, AeProject::Text::PathToUtf8(folder) + ": the previous preview could not be removed");
        return check;
      }
      if (std::string failure = WriteCandidate(root, check.content, reference, layout, sheet, *part, png, OrderedJson::array({SlotJson(spec.slot, spec.id)}));
          !failure.empty()) {
        Fail(check, std::move(failure));
        return check;
      }
    } catch (const std::exception &cause) {
      Fail(check, AeProject::Text::PathToUtf8(folder) + ": the candidate could not be written: " + cause.what());
      return check;
    }
    check.catalog = LoadCandidate(check.content, reference, layout.pageId, check.page, check.problems);
    if (!check.catalog || slots.empty()) {
      return check;
    }

    // Vista ensamblada (FAB-02): la misma pieza con las otras en los slots de la definición activa, en su orden.
    const fs::path assembly = folder / "assembly" / "Content";
    OrderedJson assembled = OrderedJson::array();
    for (const CandidateSlot &slot : slots) {
      assembled.push_back(SlotJson(slot.slot, slot.part));
    }
    try {
      if (std::string failure = WriteCandidate(root, assembly, reference, layout, sheet, *part, png, std::move(assembled)); !failure.empty()) {
        check.assemblyProblem = std::move(failure);
        return check;
      }
    } catch (const std::exception &cause) {
      check.assemblyProblem = AeProject::Text::PathToUtf8(assembly) + ": the assembled preview could not be written: " + cause.what();
      return check;
    }
    std::vector<std::string> problems;
    std::size_t page = 0;
    if (std::shared_ptr<const CharacterCatalog2D> catalog = LoadCandidate(assembly, reference, layout.pageId, page, problems)) {
      check.assembled = std::move(catalog);
      check.slots = slots;
      check.assembledPage = page;
      check.assembledContent = assembly;
    } else {
      check.assemblyProblem = problems.empty() ? std::string("the Character System did not accept the assembled preview") : problems.front();
    }
    return check;
  }
} // namespace AeCharacterLab
