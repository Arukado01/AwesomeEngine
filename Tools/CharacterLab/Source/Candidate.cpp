#include "CharacterLab/Candidate.h"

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
  } // namespace

  fs::path PreviewFolder(const fs::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "preview";
  }

  CandidateCheck CheckCandidate(const fs::path &root, const AeProject::CharacterCatalogRef &reference, const ImportSheet &sheet, std::string_view name,
                                const fs::path &png, const fs::path &folder) {
    CandidateCheck check;
    check.content = folder / "Content";
    // El manifiesto vive en Characters/<dueño>/<versión>/ y sus páginas en Textures/<dueño>/<versión>/ (03 y 05 §4).
    const std::vector<std::string> steps = Split(reference.manifest, '/');
    if (steps.size() != 4 || steps[0] != "Characters" || steps[1].empty() || steps[2].empty() || steps[3].empty()) {
      Fail(check, "the catalog manifest '" + reference.manifest + "' is not Characters/<owner>/<version>/<file>.json");
      return check;
    }
    const std::string owner = steps[1];
    const std::string version = steps[2];
    const fs::path versionFolder = check.content / "Characters" / AeProject::Text::PathFromUtf8(owner) / AeProject::Text::PathFromUtf8(version);
    const std::string pageId = "characterlab." + Lower(name);
    const std::string texture = owner + "/" + version + "/characterlab-" + Lower(name) + ".png";

    // La pieza primero: si la hoja no se puede escribir, no hace falta copiar nada.
    std::optional<PreparedPart> part = sheet.BuildPart(pageId, check.problems);
    if (!part) {
      return check;
    }
    check.regions = part->regions;

    try {
      if (!AeProject::Files::RemoveTree(folder)) {
        Fail(check, AeProject::Text::PathToUtf8(folder) + ": the previous preview could not be removed");
        return check;
      }
      const fs::path characters = root / "Content" / "Characters";
      if (!fs::is_directory(characters)) {
        Fail(check, AeProject::Text::PathToUtf8(characters) + ": does not exist");
        return check;
      }
      CopyTree(characters, check.content / "Characters");
      for (const fs::directory_entry &entry : fs::directory_iterator(characters)) {
        const fs::path textures = root / "Content" / "Textures" / entry.path().filename();
        if (entry.is_directory() && !AeProject::Files::IsLink(entry.path()) && fs::is_directory(textures) && !AeProject::Files::IsLink(textures)) {
          CopyTree(textures, check.content / "Textures" / entry.path().filename());
        }
      }

      // Manifiesto del candidato: el del proyecto con la pieza, su página y la definición de vista previa al final de sus listas.
      const fs::path manifestFile = check.content / AeProject::Text::PathFromUtf8(reference.manifest);
      const std::optional<std::string> manifestBytes = AeProject::Files::Read(manifestFile);
      if (!manifestBytes) {
        Fail(check, reference.manifest + ": does not exist in the root's Content/");
        return check;
      }
      OrderedJson manifest = OrderedJson::parse(*manifestBytes, nullptr, false);
      if (manifest.is_discarded() || !manifest.is_object()) {
        Fail(check, reference.manifest + ": is not a JSON object");
        return check;
      }
      for (const char *list : {"parts", "pages", "definitions"}) {
        if (!manifest.contains(list) || !manifest[list].is_array()) {
          Fail(check, reference.manifest + ": needs a list of " + list + " to add the prepared part");
          return check;
        }
      }
      const fs::path partFile = versionFolder / AeProject::Text::PathFromUtf8(std::string(PART_FILE));
      const fs::path definitionFile = versionFolder / AeProject::Text::PathFromUtf8(std::string(DEFINITION_FILE));
      const fs::path pageFile = check.content / "Textures" / AeProject::Text::PathFromUtf8(texture);
      for (const fs::path &file : {partFile, definitionFile, pageFile}) {
        if (fs::exists(file)) {
          Fail(check, AeProject::Text::PathToUtf8(file.lexically_relative(check.content)) + ": the catalog already has this file; CharacterLab reserves its name");
          return check;
        }
      }
      manifest["parts"].push_back(std::string(PART_FILE));
      manifest["definitions"].push_back(std::string(DEFINITION_FILE));
      manifest["pages"].push_back(OrderedJson{{"pageId", pageId},
                                              {"texture", texture},
                                              {"width", sheet.Image().Width()},
                                              {"height", sheet.Image().Height()},
                                              {"sha256", sheet.Sha256()}});

      // Definición de vista previa: un solo slot, obligatorio, con la pieza como reserva y el rig elegido.
      const PartSpec &spec = sheet.Part();
      OrderedJson slot;
      slot["slot"] = spec.slot;
      slot["required"] = true;
      slot["fallback"] = spec.id;
      slot["accepts"] = OrderedJson::array({spec.id});
      OrderedJson definition;
      definition["definitionId"] = std::string(PREVIEW_DEFINITION);
      definition["familyId"] = spec.family;
      definition["slots"] = OrderedJson::array({std::move(slot)});
      definition["representations"] = OrderedJson{{"2d", spec.rig}};

      AeProject::Files::Write(partFile, part->bytes);
      AeProject::Files::Write(definitionFile, definition.dump(2) + "\n");
      fs::create_directories(pageFile.parent_path());
      fs::copy_file(png, pageFile); // los bytes del PNG importado: su huella es la de la hoja
      AeProject::Files::Write(manifestFile, manifest.dump(2) + "\n");
    } catch (const std::exception &cause) {
      Fail(check, AeProject::Text::PathToUtf8(folder) + ": the candidate could not be written: " + cause.what());
      return check;
    }

    // El mismo servicio que el juego: si el Character System no lo valida entero, no hay vista previa.
    CharacterProblems problems;
    CharacterCatalogReference catalogReference{reference.catalogId, reference.catalogVersion, reference.manifest};
    try {
      check.catalog = CharacterCatalog2D::Load(check.content, catalogReference, problems);
    } catch (const std::exception &cause) {
      check.catalog.reset();
      Fail(check, std::string("the Character System could not read the candidate: ") + cause.what());
    }
    for (const CharacterProblem &problem : problems) {
      check.problems.push_back(DescribeCharacterProblem(problem));
    }
    if (check.catalog) {
      const std::string identity = check.catalog->Identity();
      const auto &pages = check.catalog->Pages();
      const auto found = std::ranges::find_if(pages, [&](const CharacterPage2D &page) { return page.id == pageId && page.catalog == identity; });
      check.page = static_cast<std::size_t>(found - pages.begin());
    }
    return check;
  }
} // namespace AeCharacterLab
