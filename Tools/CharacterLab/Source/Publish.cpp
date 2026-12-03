#include "CharacterLab/Publish.h"
#include "CharacterLab/DrawingFile.h"

#include "Graphics/Characters/CharacterCatalog2D.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Publisher.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <map>
#include <numeric>
#include <system_error>
#include <utility>

namespace AeCharacterLab {
  namespace {
    namespace fs = std::filesystem;
    using OrderedJson = nlohmann::ordered_json;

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

    bool Same(const AeProject::CharacterCatalogRef &a, const AeProject::CharacterCatalogRef &b) {
      return a.catalogId == b.catalogId && a.catalogVersion == b.catalogVersion && a.manifest == b.manifest;
    }

    std::string Identity(const AeProject::CharacterCatalogRef &reference) { return reference.catalogId + "@" + reference.catalogVersion; }

    CharacterCatalogReference Engine(const AeProject::CharacterCatalogRef &reference) {
      return {reference.catalogId, reference.catalogVersion, reference.manifest};
    }

    fs::path Under(const fs::path &base, std::string_view relative) { return base / AeProject::Text::PathFromUtf8(relative); }

    // Existe algo con ese nombre, aunque sea un enlace roto.
    bool Present(const fs::path &path) {
      std::error_code error;
      return fs::exists(fs::symlink_status(path, error));
    }

    // Un texto de un objeto JSON; vacío si no lo tiene o no es un texto.
    std::string Text(const OrderedJson &object, const char *key) {
      if (!object.is_object()) {
        return {};
      }
      const auto found = object.find(key);
      return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();
    }

    // La carpeta de una versión, relativa a Content/: Characters/<dueño>/<versión> o Textures/<dueño>/<versión>.
    std::string VersionFolder(std::string_view area, std::string_view owner, std::string_view version) {
      return std::string(area) + "/" + std::string(owner) + "/" + std::string(version);
    }

    std::string PartFile(std::string_view part) { return "parts/" + std::string(part) + ".json"; }

    std::string MigrationFile(std::string_view from, std::string_view to) { return "migrations/" + std::string(from) + "-" + std::string(to) + ".json"; }

    // Un archivo nuevo de la versión y sus bytes, que viven en el plan.
    struct NewFile {
      std::string path; // relativo a Content/
      const std::string *bytes = nullptr;
    };

    std::vector<NewFile> NewFiles(const PublishPlan &plan) {
      const std::string folder = VersionFolder("Characters", plan.owner, plan.to.catalogVersion) + "/";
      return {{plan.to.manifest, &plan.manifestBytes},
              {folder + PartFile(plan.part), &plan.partBytes},
              {folder + MigrationFile(plan.from.catalogVersion, plan.to.catalogVersion), &plan.migrationBytes},
              {"Textures/" + plan.texture, &plan.pageBytes}};
    }

    // De dónde sale un archivo copiado: el mismo camino dentro de la carpeta de la versión de partida.
    std::string SourceOf(const PublishPlan &plan, const std::string &file) {
      for (const std::string_view area : {std::string_view("Characters"), std::string_view("Textures")}) {
        const std::string prefix = VersionFolder(area, plan.owner, plan.to.catalogVersion) + "/";
        if (file.starts_with(prefix)) {
          return VersionFolder(area, plan.owner, plan.from.catalogVersion) + "/" + file.substr(prefix.size());
        }
      }
      return file;
    }

    // Copia una carpeta entera sin seguir enlaces: nada se escribe a través de ellos en el Content/ de la raíz.
    void CopyTree(const fs::path &from, const fs::path &to) {
      fs::create_directories(to);
      fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::skip_symlinks);
    }

    // Los archivos de una carpeta con sus rutas relativas, en orden; vacía si no existe.
    std::vector<std::string> ListFiles(const fs::path &folder) {
      std::vector<std::string> files;
      std::error_code error;
      if (!fs::is_directory(folder, error)) {
        return files;
      }
      for (const fs::directory_entry &entry : fs::recursive_directory_iterator(folder, error)) {
        std::error_code kind;
        if (entry.is_regular_file(kind)) {
          files.push_back(AeProject::Text::PathToUtf8(entry.path().lexically_relative(folder)));
        }
      }
      std::ranges::sort(files);
      return files;
    }

    // Dos carpetas con los mismos archivos y los mismos bytes.
    bool SameTree(const fs::path &a, const fs::path &b) {
      const std::vector<std::string> left = ListFiles(a);
      if (left != ListFiles(b)) {
        return false;
      }
      return std::ranges::all_of(left, [&](const std::string &file) { return AeProject::Files::Read(Under(a, file)) == AeProject::Files::Read(Under(b, file)); });
    }

    std::string Describe(const AeProject::Failure &failure) {
      std::string text;
      for (const AeProject::Problem &problem : failure.Problems()) {
        text += (text.empty() ? "" : "; ") + AeProject::Format(problem);
      }
      return text.empty() ? failure.what() : text;
    }

    std::string Describe(const CharacterProblems &problems) {
      std::string text;
      for (std::size_t i = 0; i < std::min<std::size_t>(problems.size(), 3); ++i) {
        text += (text.empty() ? "" : "; ") + DescribeCharacterProblem(problems[i]);
      }
      if (problems.size() > 3) {
        text += "; and " + std::to_string(problems.size() - 3) + " more";
      }
      return text;
    }

    // El atlas de la pieza: un bloque por dibujo distinto, de los altos a los bajos, en filas con un píxel de separación.
    struct Atlas {
      Bitmap page;
      std::map<std::string, CellRect, std::less<>> rects; // región -> su rectángulo en el atlas
      std::size_t blocks = 0;
    };

    std::optional<Atlas> Pack(const Bitmap &sheet, const std::vector<PreparedRegion> &regions, std::vector<std::string> &problems) {
      struct Block {
        CellRect source;
        bool blank = false;
        std::vector<std::string> regions;
        CellRect placed;
      };
      std::vector<Block> blocks;
      std::map<std::string, std::size_t> byContent; // tamaño y píxeles -> bloque: dos regiones iguales comparten el suyo
      for (const PreparedRegion &region : regions) {
        const CellRect &rect = region.rect;
        std::string key = (region.blank ? "blank " : "art ") + std::to_string(rect.width) + "x" + std::to_string(rect.height) + ":";
        if (!region.blank) {
          key.reserve(key.size() + static_cast<std::size_t>(rect.width) * static_cast<std::size_t>(rect.height) * 4);
          for (int y = rect.y; y < rect.y + rect.height; ++y) {
            for (int x = rect.x; x < rect.x + rect.width; ++x) {
              const Rgba pixel = sheet.At(x, y);
              key += static_cast<char>(pixel.r);
              key += static_cast<char>(pixel.g);
              key += static_cast<char>(pixel.b);
              key += static_cast<char>(pixel.a);
            }
          }
        }
        const auto [found, added] = byContent.emplace(std::move(key), blocks.size());
        if (added) {
          blocks.push_back(Block{rect, region.blank, {}, {}});
        }
        blocks[found->second].regions.push_back(region.id);
      }
      if (blocks.empty()) {
        problems.push_back("the part has no region to publish");
        return std::nullopt;
      }
      // Orden fijo: más altos primero, luego más anchos y, a igualdad, la primera región; así el mismo borrador da el mismo atlas.
      std::vector<std::size_t> order(blocks.size());
      std::iota(order.begin(), order.end(), std::size_t{0});
      std::ranges::sort(order, [&](std::size_t a, std::size_t b) {
        const Block &l = blocks[a];
        const Block &r = blocks[b];
        if (l.source.height != r.source.height) {
          return l.source.height > r.source.height;
        }
        if (l.source.width != r.source.width) {
          return l.source.width > r.source.width;
        }
        return l.regions.front() < r.regions.front();
      });
      // Ancho: la potencia de dos que alcanza la raíz del área con su separación, para que el atlas salga más o menos cuadrado.
      long long area = 0;
      int widest = 1;
      for (const Block &block : blocks) {
        area += static_cast<long long>(block.source.width + 1) * (block.source.height + 1);
        widest = std::max(widest, block.source.width);
      }
      if (widest > MAX_ATLAS_SIDE) {
        problems.push_back("a region is " + std::to_string(widest) + " pixels wide; an atlas page has at most " + std::to_string(MAX_ATLAS_SIDE));
        return std::nullopt;
      }
      const long long target = std::max<long long>(widest, static_cast<long long>(std::ceil(std::sqrt(static_cast<double>(area)))));
      int width = 1;
      while (width < target && width < MAX_ATLAS_SIDE) {
        width *= 2;
      }
      int x = 0;
      int y = 0;
      int shelf = 0;
      for (const std::size_t index : order) {
        Block &block = blocks[index];
        if (x > 0 && x + block.source.width > width) {
          y += shelf + 1;
          x = 0;
          shelf = 0;
        }
        block.placed = {x, y, block.source.width, block.source.height};
        x += block.source.width + 1;
        shelf = std::max(shelf, block.source.height);
      }
      const int height = y + shelf;
      if (height > MAX_ATLAS_SIDE) {
        problems.push_back("the part needs an atlas taller than " + std::to_string(MAX_ATLAS_SIDE) + " pixels; split it into several parts");
        return std::nullopt;
      }
      Atlas atlas;
      atlas.page = Bitmap(width, height);
      for (const Block &block : blocks) {
        if (!block.blank) { // una oclusión intencional queda transparente, como la pinta el Character System
          for (int dy = 0; dy < block.source.height; ++dy) {
            for (int dx = 0; dx < block.source.width; ++dx) {
              atlas.page.Set(block.placed.x + dx, block.placed.y + dy, sheet.At(block.source.x + dx, block.source.y + dy));
            }
          }
        }
        for (const std::string &region : block.regions) {
          atlas.rects.emplace(region, block.placed);
        }
      }
      atlas.blocks = blocks.size();
      return atlas;
    }

    // Lo que ya hay en Content/ con el nombre de la versión del plan.
    enum class Presence { Absent, Same, Different };

    Presence Existing(const fs::path &content, const PublishPlan &plan) {
      const std::vector<NewFile> created = NewFiles(plan);
      bool any = false;
      for (const std::string_view area : {std::string_view("Characters"), std::string_view("Textures")}) {
        const std::string folder = VersionFolder(area, plan.owner, plan.to.catalogVersion);
        const std::string prefix = folder + "/";
        const fs::path path = Under(content, folder);
        if (!Present(path)) {
          continue;
        }
        any = true;
        std::error_code error;
        if (AeProject::Files::IsLink(path) || !fs::is_directory(path, error)) {
          return Presence::Different;
        }
        // Los mismos nombres que el plan, ni uno más ni uno menos, y después los mismos bytes.
        std::vector<std::string> expected;
        for (const std::string &file : plan.copied) {
          if (file.starts_with(prefix)) {
            expected.push_back(file.substr(prefix.size()));
          }
        }
        for (const NewFile &file : created) {
          if (file.path.starts_with(prefix)) {
            expected.push_back(file.path.substr(prefix.size()));
          }
        }
        std::ranges::sort(expected);
        if (ListFiles(path) != expected) {
          return Presence::Different;
        }
        for (const std::string &file : plan.copied) {
          if (file.starts_with(prefix) && AeProject::Files::Read(Under(content, file)) != AeProject::Files::Read(Under(content, SourceOf(plan, file)))) {
            return Presence::Different;
          }
        }
        for (const NewFile &file : created) {
          if (file.path.starts_with(prefix) && AeProject::Files::Read(Under(content, file.path)) != *file.bytes) {
            return Presence::Different;
          }
        }
      }
      return any ? Presence::Same : Presence::Absent;
    }

    // Lo que depende de la versión elegida: su referencia, la clave del atlas, el manifiesto, la migración y las listas de archivos.
    void Shape(PublishPlan &plan, const std::string &version, const OrderedJson &base, const std::string &manifestName,
               const std::vector<std::string> &characterFiles, const std::vector<std::string> &textureFiles) {
      const std::string characters = VersionFolder("Characters", plan.owner, version);
      const std::string textures = VersionFolder("Textures", plan.owner, version);
      plan.to = {plan.from.catalogId, version, characters + "/" + manifestName};
      plan.texture = plan.owner + "/" + version + "/" + plan.page + ".png";
      // El manifiesto de partida con su versión, sus páginas en la carpeta nueva, la pieza y su atlas, y solo el paso que lleva a la
      // nueva: un catálogo publica los pasos que terminan en él; los anteriores siguen en sus versiones.
      OrderedJson manifest = base;
      manifest["catalogVersion"] = version;
      const std::size_t old = plan.owner.size() + plan.from.catalogVersion.size() + 2;
      for (OrderedJson &page : manifest["pages"]) {
        page["texture"] = plan.owner + "/" + version + "/" + Text(page, "texture").substr(old);
      }
      if (!manifest.contains("parts")) {
        manifest["parts"] = OrderedJson::array();
      }
      manifest["parts"].push_back(PartFile(plan.part));
      manifest["pages"].push_back(OrderedJson{{"pageId", plan.page}, {"texture", plan.texture}, {"width", plan.width}, {"height", plan.height}, {"sha256", plan.pageSha256}});
      manifest["migrations"] = OrderedJson::array({MigrationFile(plan.from.catalogVersion, version)});
      plan.manifestBytes = manifest.dump(2) + "\n";
      // Paso identidad: ningún ID cambia, así que una apariencia guardada con la versión de partida pasa tal cual.
      OrderedJson migration;
      migration["schemaVersion"] = 1;
      migration["catalogId"] = plan.from.catalogId;
      migration["from"] = plan.from.catalogVersion;
      migration["to"] = version;
      migration["parts"] = OrderedJson::object();
      migration["reasons"] = OrderedJson::object();
      plan.migrationBytes = migration.dump(2) + "\n";
      plan.copied.clear();
      for (const std::string &file : characterFiles) {
        plan.copied.push_back(characters + "/" + file);
      }
      for (const std::string &file : textureFiles) {
        plan.copied.push_back(textures + "/" + file);
      }
      plan.created.clear();
      for (const NewFile &file : NewFiles(plan)) {
        plan.created.push_back(file.path);
      }
    }

    std::optional<PublishPlan> Plan(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const ImportSheet &sheet,
                                    std::vector<std::string> &problems) {
      const std::size_t before = problems.size();
      const fs::path content = root / "Content";
      PublishPlan plan;
      plan.project = project;
      plan.from = from;
      plan.part = sheet.Part().id;

      // La instantánea del borrador (04 §6.3): la huella de todos los bytes del descriptor, que tiene que apuntar a la versión de partida.
      const std::string file = AeProject::DescriptorPath(project);
      const std::optional<std::string> descriptorBytes = AeProject::Files::Read(Under(root, file));
      if (!descriptorBytes) {
        problems.push_back(file + ": does not exist");
        return std::nullopt;
      }
      plan.descriptorSha256 = Sha256Hex(*descriptorBytes);
      std::vector<AeProject::Problem> parsed;
      const std::optional<AeProject::Descriptor> descriptor = AeProject::ParseDescriptor(*descriptorBytes, file, parsed);
      if (!descriptor || !descriptor->characterCatalog || !Same(*descriptor->characterCatalog, from)) {
        problems.push_back(file + ": no longer points to " + Identity(from) + "; CharacterLab opens the current catalog when the editor reads it again");
        return std::nullopt;
      }

      // La versión de partida vive en Characters/<dueño>/<versión>/ y la nueva irá al lado, en su propia carpeta.
      const std::vector<std::string> steps = Split(from.manifest, '/');
      if (steps.size() != 4 || steps[0] != "Characters" || steps[1].empty() || steps[2] != from.catalogVersion || steps[3].empty()) {
        problems.push_back("the catalog manifest '" + from.manifest + "' is not Characters/<owner>/" + from.catalogVersion + "/<file>.json");
        return std::nullopt;
      }
      plan.owner = steps[1];
      const std::string &manifestName = steps[3];
      if (NextVersion(from.catalogVersion).empty()) {
        problems.push_back("'" + from.catalogVersion + "' is not an exact version like 1.0.0");
        return std::nullopt;
      }

      // El catálogo de partida tiene que validar y no tener ya la pieza: editar una pieza publicada es 5C.
      CharacterProblems loading;
      const std::shared_ptr<const CharacterCatalog2D> current = CharacterCatalog2D::Load(content, Engine(from), loading);
      if (!current) {
        problems.push_back("the catalog " + Identity(from) + " does not validate: " + Describe(loading));
        return std::nullopt;
      }
      if (current->Model().FindPart(plan.part) != nullptr) {
        problems.push_back("the catalog " + Identity(from) + " already has the part '" + plan.part + "'; choose another ID (editing a published part comes with 5C)");
        return std::nullopt;
      }
      // La página del atlas lleva el ID de la pieza, o con «.art» si ese ya es de otra página del catálogo.
      const auto taken = [&](const std::string &id) {
        return std::ranges::any_of(current->Pages(), [&](const CharacterPage2D &page) { return page.catalog == current->Identity() && page.id == id; });
      };
      plan.page = taken(plan.part) ? plan.part + ".art" : plan.part;
      if (taken(plan.page)) {
        problems.push_back("the catalog already has pages named '" + plan.part + "' and '" + plan.page + "'");
        return std::nullopt;
      }

      // La pieza, con sus regiones en un atlas propio en lugar de la hoja entera.
      const std::optional<PreparedPart> prepared = sheet.BuildPart(plan.page, problems);
      if (!prepared) {
        return std::nullopt;
      }
      const std::optional<Atlas> atlas = Pack(sheet.Image(), prepared->rects, problems);
      if (!atlas) {
        return std::nullopt;
      }
      OrderedJson part = OrderedJson::parse(prepared->bytes);
      OrderedJson &regions = part["representations"]["2d"]["regions"];
      for (auto region = regions.begin(); region != regions.end(); ++region) {
        const CellRect &rect = atlas->rects.at(region.key());
        (*region)["rect"] = OrderedJson::array({rect.x, rect.y, rect.width, rect.height});
      }
      plan.partBytes = part.dump(2) + "\n";
      const std::optional<std::string> png = PngBytes(atlas->page);
      if (!png) {
        problems.push_back("the atlas of the part could not be encoded as PNG");
        return std::nullopt;
      }
      plan.pageBytes = *png;
      plan.pageSha256 = Sha256Hex(plan.pageBytes);
      plan.width = atlas->page.Width();
      plan.height = atlas->page.Height();
      plan.regions = prepared->regions;
      plan.blocks = atlas->blocks;

      // El manifiesto de partida: sus páginas tienen que vivir en la carpeta de su versión para llevarlas a la nueva.
      const std::optional<std::string> manifestBytes = AeProject::Files::Read(Under(content, from.manifest));
      OrderedJson base = manifestBytes ? OrderedJson::parse(*manifestBytes, nullptr, false) : OrderedJson();
      if (base.is_discarded() || !base.is_object() || !base.contains("pages") || !base["pages"].is_array()) {
        problems.push_back(from.manifest + ": is not a catalog manifest with a list of pages");
        return std::nullopt;
      }
      const std::string oldPrefix = plan.owner + "/" + from.catalogVersion + "/";
      for (const OrderedJson &page : base["pages"]) {
        if (!Text(page, "texture").starts_with(oldPrefix)) {
          problems.push_back(from.manifest + ": the page '" + Text(page, "pageId") + "' is not in Textures/" + oldPrefix +
                             "; CharacterLab only publishes catalogs whose pages live in the folder of their version");
        }
      }
      for (const char *list : {"parts", "migrations"}) {
        if (base.contains(list) && !base[list].is_array()) {
          problems.push_back(from.manifest + ": '" + list + "' is not a list");
        }
      }
      if (problems.size() != before) {
        return std::nullopt;
      }

      // Lo que pasa de la versión de partida a la nueva: todo salvo su manifiesto, que se escribe de nuevo, y los pasos de migración
      // que llevan a ella, que se quedan donde están.
      std::vector<std::string> oldSteps;
      if (base.contains("migrations")) {
        for (const OrderedJson &step : base["migrations"]) {
          if (step.is_string()) {
            oldSteps.push_back(step.get<std::string>());
          }
        }
      }
      std::vector<std::string> characterFiles;
      for (const std::string &name : ListFiles(Under(content, VersionFolder("Characters", plan.owner, from.catalogVersion)))) {
        if (name != manifestName && std::ranges::find(oldSteps, name) == oldSteps.end()) {
          characterFiles.push_back(name);
        }
      }
      const std::vector<std::string> textureFiles = ListFiles(Under(content, VersionFolder("Textures", plan.owner, from.catalogVersion)));

      // La primera MINOR libre, o ya instalada con estos mismos bytes por un intento anterior; una ocupada por otra cosa no se toca.
      for (int step = 1; step <= MAX_SKIPPED_VERSIONS + 1; ++step) {
        const std::string version = NextVersion(from.catalogVersion, step);
        if (version.empty()) {
          break;
        }
        Shape(plan, version, base, manifestName, characterFiles, textureFiles);
        for (const std::string &created : plan.created) {
          if (std::ranges::find(plan.copied, created) != plan.copied.end()) {
            problems.push_back(SourceOf(plan, created) + ": the catalog " + Identity(from) + " already has this file");
          }
        }
        if (problems.size() != before) {
          return std::nullopt;
        }
        const Presence presence = Existing(content, plan);
        if (presence != Presence::Different) {
          plan.resumed = presence == Presence::Same;
          return plan;
        }
        plan.skipped.push_back(version);
      }
      problems.push_back("the next " + std::to_string(plan.skipped.size()) + " versions of " + from.catalogId +
                         " already exist in Content/ with other contents; a published version is never overwritten");
      return std::nullopt;
    }
  } // namespace

  std::string NextVersion(std::string_view version, int step) {
    if (!CharacterIds::IsVersion(version) || step < 1) {
      return {};
    }
    const std::vector<std::string> numbers = Split(version, '.');
    try {
      return numbers[0] + "." + std::to_string(std::stoll(numbers[1]) + step) + ".0";
    } catch (const std::exception &) {
      return {};
    }
  }

  fs::path PublishFolder(const fs::path &root, std::string_view project) {
    return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "publish";
  }

  std::optional<PublishPlan> PlanPublish(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const ImportSheet &sheet,
                                         std::vector<std::string> &problems) {
    try {
      return Plan(root, project, from, sheet, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  PublishResult Publish(const fs::path &root, const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook) {
    PublishResult result;
    const fs::path stage = PublishFolder(root, plan.project);
    const std::string file = AeProject::DescriptorPath(plan.project);
    try {
      // 0. El proyecto valida, con character-2d resuelta, y su descriptor tiene los mismos bytes que cuando se preparó el plan.
      std::vector<AeProject::Problem> projectProblems;
      const AeProject::ProjectSet set = AeProject::LoadProjects(generator, root, {}, AeProject::ResolveMode::Plan, projectProblems);
      const auto found = std::ranges::find_if(set.projects, [&](const AeProject::LoadedProject &loaded) { return loaded.descriptor.id == plan.project; });
      if (found == set.projects.end()) {
        const auto own = std::ranges::find_if(projectProblems, [&](const AeProject::Problem &problem) { return problem.file == file; });
        result.message = "the project " + plan.project + " does not validate; nothing was written";
        if (own != projectProblems.end()) {
          result.message += ": " + AeProject::Format(*own);
        } else if (!projectProblems.empty()) {
          result.message += ": " + AeProject::Format(projectProblems.front());
        }
        return result;
      }
      if (!found->resolution.Contains("character-2d")) {
        result.message = "the project " + plan.project + " needs the capability character-2d; CharacterLab does not change enable";
        return result;
      }
      if (found->sha256 != plan.descriptorSha256) {
        result.retry = true;
        result.message = file + " changed since the publication was prepared; nothing was written; validate and publish again";
        return result;
      }

      // 1. La versión nueva, entera, fuera de Content/: con los demás catálogos de la raíz, para que el Character System la valide.
      if (!AeProject::Files::RemoveTree(stage)) {
        result.message = AeProject::Text::PathToUtf8(stage) + ": the previous attempt could not be removed";
        return result;
      }
      const fs::path staged = stage / "Content";
      CopyTree(root / "Content" / "Characters", staged / "Characters");
      for (const fs::directory_entry &entry : fs::directory_iterator(root / "Content" / "Characters")) {
        const fs::path textures = root / "Content" / "Textures" / entry.path().filename();
        if (entry.is_directory() && !AeProject::Files::IsLink(entry.path()) && fs::is_directory(textures) && !AeProject::Files::IsLink(textures)) {
          CopyTree(textures, staged / "Textures" / entry.path().filename());
        }
      }
      // Las dos carpetas de la versión salen del plan: lo copiado, de la versión de partida, y lo nuevo, con sus bytes.
      const std::string charactersFolder = VersionFolder("Characters", plan.owner, plan.to.catalogVersion);
      const std::string texturesFolder = VersionFolder("Textures", plan.owner, plan.to.catalogVersion);
      if (!AeProject::Files::RemoveTree(Under(staged, charactersFolder)) || !AeProject::Files::RemoveTree(Under(staged, texturesFolder))) {
        result.message = AeProject::Text::PathToUtf8(stage) + ": the staged version could not be prepared";
        return result;
      }
      fs::create_directories(Under(staged, charactersFolder));
      fs::create_directories(Under(staged, texturesFolder));
      for (const std::string &copied : plan.copied) {
        const fs::path target = Under(staged, copied);
        fs::create_directories(target.parent_path());
        fs::copy_file(Under(staged, SourceOf(plan, copied)), target);
      }
      for (const NewFile &created : NewFiles(plan)) {
        AeProject::Files::Write(Under(staged, created.path), *created.bytes);
      }
      CharacterProblems checked;
      if (!CharacterCatalog2D::Load(staged, Engine(plan.to), checked)) {
        result.message = "the new version " + Identity(plan.to) + " does not validate; nothing was installed: " + Describe(checked);
        return result;
      }
      if (hook) {
        hook(PublishStep::Staged);
      }

      // 2. Instalarla bajo el bloqueo de autoría: primero las páginas y después los registros, cada carpeta entera y renombrada. Una
      // que ya existe tiene que ser igual byte a byte: una versión publicada nunca se sobrescribe.
      {
        const AeProject::Files::ExclusiveLock lock(AeProject::AuthoringLockPath(root), "characterlab publish", AeProject::DEFAULT_LOCK_WAIT);
        const std::pair<fs::path, fs::path> moves[] = {{Under(staged, texturesFolder), Under(root / "Content", texturesFolder)},
                                                       {Under(staged, charactersFolder), Under(root / "Content", charactersFolder)}};
        for (const auto &[from, to] : moves) {
          if (Present(to) && (AeProject::Files::IsLink(to) || !SameTree(from, to))) {
            result.retry = true;
            result.message = AeProject::Text::PathToUtf8(to.lexically_relative(root)) +
                             " appeared with other contents; a published version is never overwritten; nothing was installed; prepare the publication again";
            return result;
          }
        }
        for (const auto &[from, to] : moves) {
          if (!Present(to)) {
            fs::create_directories(to.parent_path());
            fs::rename(from, to);
          }
        }
      }
      result.installed = true;
      if (hook) {
        hook(PublishStep::Installed);
      }

      // 3. Releerla donde la leerá el juego, con el mismo servicio.
      CharacterProblems installed;
      if (!CharacterCatalog2D::Load(root / "Content", Engine(plan.to), installed)) {
        result.message = "the installed version " + Identity(plan.to) + " does not validate; the descriptor was not changed: " + Describe(installed);
        return result;
      }

      // 4. El descriptor: solo characterCatalog, y solo si nadie lo tocó desde el plan; CommitDescriptorEdit lo vuelve a cotejar bajo el
      // bloqueo y lo sustituye de forma atómica como último paso (05 §6).
      const AeProject::PreparedEdit edit = AeProject::PrepareDescriptorEdit(generator, root, plan.project, [&](std::string_view bytes) {
        if (Sha256Hex(bytes) != plan.descriptorSha256) {
          throw AeProject::Failure(AeProject::FailureKind::Conflict,
                                   {{file, "", "changed since the publication was prepared; the new version stays unused in Content/; validate and publish again"}});
        }
        return AeProject::SetCharacterCatalogInDescriptor(bytes, plan.to);
      });
      if (hook) {
        hook(PublishStep::Prepared);
      }
      (void)AeProject::CommitDescriptorEdit(edit);
      result.ok = true;
      (void)AeProject::Files::RemoveTree(stage);
    } catch (const AeProject::Failure &failure) {
      result.message = Describe(failure);
      result.retry = failure.Kind() == AeProject::FailureKind::Conflict;
    } catch (const std::exception &cause) {
      result.message = cause.what();
    }
    return result;
  }
} // namespace AeCharacterLab
