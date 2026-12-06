#include "CharacterLab/Publish.h"
#include "CharacterLab/ClipTemplate.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/RigFile.h"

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
#include <array>
#include <cctype>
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

    // El manifiesto y el paso de migración siempre; la pieza y su atlas, o la definición que se sustituye, según lo que se publique.
    std::vector<NewFile> NewFiles(const PublishPlan &plan) {
      const std::string folder = VersionFolder("Characters", plan.owner, plan.to.catalogVersion) + "/";
      std::vector<NewFile> files;
      const auto add = [&files](std::string path, const std::string &bytes) {
        NewFile file;
        file.path = std::move(path);
        file.bytes = &bytes;
        files.push_back(std::move(file));
      };
      add(plan.to.manifest, plan.manifestBytes);
      if (!plan.part.empty()) {
        add(folder + (plan.partFile.empty() ? PartFile(plan.part) : plan.partFile), plan.partBytes);
      }
      if (!plan.definition.empty()) {
        add(folder + plan.definitionFile, plan.definitionBytes);
      }
      if (!plan.rig.empty()) {
        add(folder + plan.rigFile, plan.rigBytes);
      }
      if (!plan.rigTemplate.empty()) {
        add(folder + plan.templateFile, plan.templateBytes);
      }
      for (const CatalogFile &file : plan.files) {
        add(folder + file.path, file.bytes);
      }
      add(folder + MigrationFile(plan.from.catalogVersion, plan.to.catalogVersion), plan.migrationBytes);
      if (!plan.page.empty()) {
        add("Textures/" + plan.texture, plan.pageBytes);
      }
      return files;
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

    // Una lista del manifiesto que aún no existe nace detrás de la que le corresponde: el archivo se sigue leyendo en su orden de siempre.
    void EnsureList(OrderedJson &manifest, const std::string &list, const char *after) {
      if (manifest.contains(list) && manifest[list].is_array()) {
        return;
      }
      OrderedJson ordered = OrderedJson::object();
      for (const auto &item : manifest.items()) {
        if (item.key() == list) {
          continue;
        }
        ordered[item.key()] = item.value();
        if (item.key() == after) {
          ordered[list] = OrderedJson::array();
        }
      }
      if (!ordered.contains(list)) {
        ordered[list] = OrderedJson::array();
      }
      manifest = std::move(ordered);
    }

    // Lo que depende de la versión elegida: su referencia, la clave del atlas, el manifiesto, la migración y las listas de archivos.
    void Shape(PublishPlan &plan, const std::string &version, const OrderedJson &base, const std::string &manifestName,
               const std::vector<std::string> &characterFiles, const std::vector<std::string> &textureFiles) {
      const std::string characters = VersionFolder("Characters", plan.owner, version);
      const std::string textures = VersionFolder("Textures", plan.owner, version);
      plan.to = {plan.from.catalogId, version, characters + "/" + manifestName};
      // El manifiesto de partida con la versión nueva, sus páginas en su carpeta, la pieza si la hay y solo el paso que lleva a ella.
      OrderedJson manifest = base;
      manifest["catalogVersion"] = version;
      const std::size_t old = plan.owner.size() + plan.from.catalogVersion.size() + 2;
      for (OrderedJson &page : manifest["pages"]) {
        page["texture"] = plan.owner + "/" + version + "/" + Text(page, "texture").substr(old);
      }
      if (!plan.page.empty()) {
        // La página de una pieza editada se sustituye en su sitio; una página nueva va al final.
        plan.texture = plan.owner + "/" + version + "/" + plan.page + ".png";
        const OrderedJson entry{{"pageId", plan.page}, {"texture", plan.texture}, {"width", plan.width}, {"height", plan.height}, {"sha256", plan.pageSha256}};
        const auto same = std::ranges::find_if(manifest["pages"], [&](const OrderedJson &page) { return Text(page, "pageId") == plan.page; });
        if (same != manifest["pages"].end()) {
          *same = entry;
        } else {
          manifest["pages"].push_back(entry);
        }
      }
      if (!plan.part.empty() && !plan.edit) {
        if (!manifest.contains("parts")) {
          manifest["parts"] = OrderedJson::array();
        }
        manifest["parts"].push_back(PartFile(plan.part));
      }
      // Un rig nuevo se cita al final de rigs2d; uno editado sigue en su sitio, con su archivo sustituido.
      if (!plan.rig.empty() && !plan.rigEdit) {
        if (!manifest.contains("rigs2d")) {
          manifest["rigs2d"] = OrderedJson::array();
        }
        manifest["rigs2d"].push_back(plan.rigFile);
      }
      // Los clips nuevos de un rig (5E.2) se citan al final de clips2d; uno cambiado sigue en su sitio, con su archivo sustituido.
      for (const std::string &clip : plan.newClips) {
        if (!manifest.contains("clips2d") || !manifest["clips2d"].is_array()) {
          manifest["clips2d"] = OrderedJson::array();
        }
        manifest["clips2d"].push_back(clip);
      }
      // Una plantilla nueva se cita en rigTemplates (5D.4). Los catálogos de 5A a 5C no tienen esa lista: nace detrás de rigs2d.
      if (!plan.rigTemplate.empty()) {
        if (!manifest.contains("rigTemplates") || !manifest["rigTemplates"].is_array()) {
          OrderedJson ordered = OrderedJson::object();
          for (const auto &item : manifest.items()) {
            if (item.key() == "rigTemplates") {
              continue;
            }
            ordered[item.key()] = item.value();
            if (item.key() == "rigs2d") {
              ordered["rigTemplates"] = OrderedJson::array();
            }
          }
          if (!ordered.contains("rigTemplates")) {
            ordered["rigTemplates"] = OrderedJson::array();
          }
          manifest = std::move(ordered);
        }
        manifest["rigTemplates"].push_back(plan.templateFile);
      }
      // Lo que llega con la biblioteca (5E.3): una plantilla de clip, o de rig, en su lista, y las importaciones tal como quedan.
      for (const ManifestEntry &entry : plan.listed) {
        EnsureList(manifest, entry.list, entry.list == "clipTemplates" ? "clips2d" : "rigs2d");
        manifest[entry.list].push_back(entry.file);
      }
      if (!plan.imports.empty()) {
        manifest["imports"] = OrderedJson::parse(plan.imports, nullptr, false);
      }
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

    // La versión del plan, entera y con los demás catálogos, en .ae-characterlab/<ID>/publish/; devuelve por qué no se pudo, y checked, si no valida.
    std::string Stage(const fs::path &root, const PublishPlan &plan, CharacterProblems &checked) {
      const fs::path stage = PublishFolder(root, plan.project);
      if (!AeProject::Files::RemoveTree(stage)) {
        return AeProject::Text::PathToUtf8(stage) + ": the previous attempt could not be removed";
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
        return AeProject::Text::PathToUtf8(stage) + ": the staged version could not be prepared";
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
      CharacterProblems loading;
      if (!CharacterCatalog2D::Load(staged, Engine(plan.to), loading)) {
        if (loading.empty()) {
          loading.push_back(CharacterProblem{"invalid-catalog", Identity(plan.to), "", "", "", "does not validate"});
        }
        checked = std::move(loading);
      }
      return {};
    }

    // Lo común al empezar cualquier publicación: la versión de partida, su manifiesto y su catálogo, que tiene que validar.
    struct Base {
      std::shared_ptr<const CharacterCatalog2D> current;
      OrderedJson manifest;
      std::string manifestName;
    };

    // Toma la instantánea del descriptor, que tiene que apuntar a from, y comprueba la carpeta, el manifiesto y el catálogo de partida.
    std::optional<Base> Begin(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, PublishPlan &plan,
                              std::vector<std::string> &problems) {
      const std::size_t before = problems.size();
      const fs::path content = root / "Content";
      plan.project = project;
      plan.from = from;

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
      Base base;
      base.manifestName = steps[3];
      if (NextVersion(from.catalogVersion).empty()) {
        problems.push_back("'" + from.catalogVersion + "' is not an exact version like 1.0.0");
        return std::nullopt;
      }

      // El catálogo de partida tiene que validar.
      CharacterProblems loading;
      base.current = CharacterCatalog2D::Load(content, Engine(from), loading);
      if (!base.current) {
        problems.push_back("the catalog " + Identity(from) + " does not validate: " + Describe(loading));
        return std::nullopt;
      }

      // El manifiesto de partida: sus páginas tienen que vivir en la carpeta de su versión para llevarlas a la nueva.
      const std::optional<std::string> manifestBytes = AeProject::Files::Read(Under(content, from.manifest));
      base.manifest = manifestBytes ? OrderedJson::parse(*manifestBytes, nullptr, false) : OrderedJson();
      if (base.manifest.is_discarded() || !base.manifest.is_object() || !base.manifest.contains("pages") || !base.manifest["pages"].is_array()) {
        problems.push_back(from.manifest + ": is not a catalog manifest with a list of pages");
        return std::nullopt;
      }
      const std::string oldPrefix = plan.owner + "/" + from.catalogVersion + "/";
      for (const OrderedJson &page : base.manifest["pages"]) {
        if (!Text(page, "texture").starts_with(oldPrefix)) {
          problems.push_back(from.manifest + ": the page '" + Text(page, "pageId") + "' is not in Textures/" + oldPrefix +
                             "; CharacterLab only publishes catalogs whose pages live in the folder of their version");
        }
      }
      for (const char *list : {"parts", "migrations", "definitions"}) {
        if (base.manifest.contains(list) && !base.manifest[list].is_array()) {
          problems.push_back(from.manifest + ": '" + list + "' is not a list");
        }
      }
      if (problems.size() != before) {
        return std::nullopt;
      }
      return base;
    }

    // Lo común al terminar: lo que se copia (salvo manifiesto, pasos y lo sustituido) y la primera MINOR o PATCH libre o con estos bytes.
    std::optional<PublishPlan> Finish(const fs::path &content, PublishPlan plan, const Base &base, const std::vector<std::string> &replaced,
                                      const std::vector<std::string> &replacedTextures, std::vector<std::string> &problems) {
      const std::size_t before = problems.size();
      const AeProject::CharacterCatalogRef &from = plan.from;
      std::vector<std::string> oldSteps;
      if (base.manifest.contains("migrations")) {
        for (const OrderedJson &step : base.manifest["migrations"]) {
          if (step.is_string()) {
            oldSteps.push_back(step.get<std::string>());
          }
        }
      }
      std::vector<std::string> characterFiles;
      for (const std::string &name : ListFiles(Under(content, VersionFolder("Characters", plan.owner, from.catalogVersion)))) {
        if (name != base.manifestName && std::ranges::find(oldSteps, name) == oldSteps.end() && std::ranges::find(replaced, name) == replaced.end()) {
          characterFiles.push_back(name);
        }
      }
      std::vector<std::string> textureFiles;
      for (const std::string &name : ListFiles(Under(content, VersionFolder("Textures", plan.owner, from.catalogVersion)))) {
        if (std::ranges::find(replacedTextures, name) == replacedTextures.end()) {
          textureFiles.push_back(name);
        }
      }

      for (int step = 1; step <= MAX_SKIPPED_VERSIONS + 1; ++step) {
        const std::string version = plan.patch ? NextPatch(from.catalogVersion, step) : NextVersion(from.catalogVersion, step);
        if (version.empty()) {
          break;
        }
        Shape(plan, version, base.manifest, base.manifestName, characterFiles, textureFiles);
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

    // Los textos de una lista de un registro; lo que no es texto no cuenta.
    std::vector<std::string> ListOf(const OrderedJson &json, const char *key) {
      std::vector<std::string> values;
      if (json.contains(key) && json[key].is_array()) {
        for (const OrderedJson &value : json[key]) {
          if (value.is_string()) {
            values.push_back(value.get<std::string>());
          }
        }
      }
      return values;
    }

    // El registro publicado de una pieza local: el archivo de la lista del manifiesto que la declara, y su JSON.
    bool FindPartRecord(const fs::path &content, const PublishPlan &plan, const Base &base, std::string_view part, std::string &file, OrderedJson &record) {
      const std::string folder = VersionFolder("Characters", plan.owner, plan.from.catalogVersion) + "/";
      for (const std::string &entry : ListOf(base.manifest, "parts")) {
        const std::optional<std::string> bytes = AeProject::Files::Read(Under(content, folder + entry));
        OrderedJson json = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
        if (json.is_object() && Text(json, "partId") == part) {
          file = entry;
          record = std::move(json);
          return true;
        }
      }
      return false;
    }

    // El contrato de una pieza editada (04 §6.3 y §10): mismo slot, nada publicado se quita ni deja de ocultarse; añadir es MINOR, si no, PATCH.
    bool Contract(const OrderedJson &before, const OrderedJson &after, PublishPlan &plan, std::vector<std::string> &problems) {
      const std::size_t start = problems.size();
      if (Text(after, "slot") != Text(before, "slot")) {
        problems.push_back("the part '" + plan.part + "' is published in the slot '" + Text(before, "slot") + "'; a part keeps its slot (give it a new ID to change it)");
      }
      plan.added.clear();
      for (const char *list : {"variants", "channels"}) {
        const std::string kind = std::string_view(list) == "variants" ? "variant" : "channel";
        const std::vector<std::string> old = ListOf(before, list);
        const std::vector<std::string> now = ListOf(after, list);
        for (const std::string &value : old) {
          if (std::ranges::find(now, value) == now.end()) {
            problems.push_back("the part '" + plan.part + "' publishes the " + kind + " '" + value + "'; removing it is a MAJOR change");
          }
        }
        for (const std::string &value : now) {
          if (std::ranges::find(old, value) == old.end()) {
            plan.added.push_back(value);
          }
        }
      }
      const bool hideable = before.value("visibilityEditable", false);
      const bool stillHideable = after.value("visibilityEditable", false);
      if (hideable && !stillHideable) {
        problems.push_back("the part '" + plan.part + "' can be hidden in saved appearances; making it always visible is a MAJOR change");
      }
      plan.patch = plan.added.empty() && hideable == stillHideable;
      return problems.size() == start;
    }

    // Antes de confirmar, el Character System valida la versión entera fuera de Content/, con su cobertura (04 §4); luego se borra.
    std::optional<PublishPlan> Checked(const fs::path &root, std::string_view project, std::optional<PublishPlan> planned, std::string_view what,
                                       std::vector<std::string> &problems) {
      if (!planned) {
        return std::nullopt;
      }
      CharacterProblems checked;
      const std::string failure = Stage(root, *planned, checked);
      (void)AeProject::Files::RemoveTree(PublishFolder(root, project));
      if (!failure.empty()) {
        problems.push_back(failure);
        return std::nullopt;
      }
      if (!checked.empty()) {
        problems.push_back("the new version " + Identity(planned->to) + " does not validate " + std::string(what) + "; nothing was written to Content/:");
        for (const CharacterProblem &problem : checked) {
          problems.push_back(DescribeCharacterProblem(problem));
        }
        return std::nullopt;
      }
      return planned;
    }

    // Las mismas claves y valores, en cualquier orden.
    bool SameJson(const OrderedJson &a, const OrderedJson &b) { return nlohmann::json::parse(a.dump()) == nlohmann::json::parse(b.dump()); }

    // Un par [x, y] de enteros de un registro; vacío si no lo es.
    std::optional<CharacterPoint> PointOf(const OrderedJson &object, const char *key) {
      if (!object.is_object() || !object.contains(key)) {
        return std::nullopt;
      }
      const OrderedJson &value = object[key];
      if (!value.is_array() || value.size() != 2 || !value[0].is_number_integer() || !value[1].is_number_integer()) {
        return std::nullopt;
      }
      return CharacterPoint{value[0].get<int>(), value[1].get<int>()};
    }

    // Las uniones (04 §18) que la mesa no edita: al rehacer la pieza desde la hoja (5C.3), cada cuadro conserva las de la región que dibujaba
    // antes, a la misma distancia de su pivote, que es lo que el rig comprueba. El recorte de la mesa puede mover los dos a la vez.
    void KeepEnds(const OrderedJson &oldArt, OrderedJson &newArt) {
      if (!oldArt.is_object() || !oldArt.contains("regions") || !oldArt["regions"].is_object() || !oldArt.contains("fragments") || !oldArt["fragments"].is_array() ||
          !newArt.is_object() || !newArt.contains("regions") || !newArt["regions"].is_object() || !newArt.contains("fragments") || !newArt["fragments"].is_array()) {
        return;
      }
      const OrderedJson &oldRegions = oldArt["regions"];
      OrderedJson &regions = newArt["regions"];
      for (const OrderedJson &fragment : newArt["fragments"]) {
        // El fragmento publicado: el del mismo ID o, si la mesa lo separa por variante («torso.worn»), el que lleva su nombre base.
        const std::string id = Text(fragment, "fragmentId");
        const OrderedJson *old = nullptr;
        for (const OrderedJson &candidate : oldArt["fragments"]) {
          const std::string oldId = Text(candidate, "fragmentId");
          if (oldId == id) {
            old = &candidate;
            break;
          }
          if (old == nullptr && !oldId.empty() && id.starts_with(oldId + ".")) {
            old = &candidate;
          }
        }
        if (old == nullptr || !fragment.contains("poses") || !fragment["poses"].is_object() || !old->contains("poses") || !(*old)["poses"].is_object()) {
          continue;
        }
        const OrderedJson &oldPoses = (*old)["poses"];
        for (const auto &action : fragment["poses"].items()) {
          if (!action.value().is_object() || !oldPoses.contains(action.key()) || !oldPoses[action.key()].is_object()) {
            continue;
          }
          const OrderedJson &oldViews = oldPoses[action.key()];
          for (const auto &view : action.value().items()) {
            if (!view.value().is_array() || !oldViews.contains(view.key()) || !oldViews[view.key()].is_array()) {
              continue;
            }
            const OrderedJson &oldFrames = oldViews[view.key()];
            for (std::size_t f = 0; f < view.value().size() && f < oldFrames.size(); ++f) {
              if (!view.value()[f].is_string() || !oldFrames[f].is_string()) {
                continue;
              }
              const std::string now = view.value()[f].get<std::string>();
              const std::string was = oldFrames[f].get<std::string>();
              if (!regions.contains(now) || !oldRegions.contains(was) || !oldRegions[was].is_object() || !oldRegions[was].contains("ends") ||
                  !oldRegions[was]["ends"].is_object() || regions[now].contains("ends")) {
                continue;
              }
              const std::optional<CharacterPoint> oldPivot = PointOf(oldRegions[was], "pivot");
              const std::optional<CharacterPoint> pivot = PointOf(regions[now], "pivot");
              if (!oldPivot || !pivot) {
                continue;
              }
              OrderedJson ends = OrderedJson::object();
              for (const auto &end : oldRegions[was]["ends"].items()) {
                const OrderedJson &point = end.value();
                if (point.is_array() && point.size() == 2 && point[0].is_number_integer() && point[1].is_number_integer()) {
                  ends[end.key()] = OrderedJson::array({point[0].get<int>() + pivot->x - oldPivot->x, point[1].get<int>() + pivot->y - oldPivot->y});
                }
              }
              if (!ends.empty()) {
                regions[now]["ends"] = std::move(ends);
              }
            }
          }
        }
      }
    }

    std::optional<PublishPlan> Plan(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const ImportSheet &sheet,
                                    std::vector<std::string> &problems) {
      PublishPlan plan;
      plan.part = sheet.Part().id;
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      const std::shared_ptr<const CharacterCatalog2D> &current = base->current;

      // Una pieza que el catálogo ya tiene se edita con el mismo partId (5C.3): su registro se sustituye y, si su página es solo suya, también.
      std::string recordFile;
      OrderedJson record;
      std::vector<std::string> replacedTextures;
      std::string oldTexture;
      if (current->Model().FindPart(plan.part) != nullptr) {
        if (!FindPartRecord(content, plan, *base, plan.part, recordFile, record)) {
          problems.push_back("the catalog " + Identity(from) + " has the part '" + plan.part + "' but not its record: choose another ID");
          return std::nullopt;
        }
        plan.edit = true;
        const CharacterPart2D *art = current->FindArt(plan.part);
        if (art != nullptr && !art->regions.empty()) {
          const std::size_t page = art->regions.front().page;
          const bool single = std::ranges::all_of(art->regions, [&](const CharacterRegion2D &region) { return region.page == page; });
          const bool shared = std::ranges::any_of(current->Model().Parts(), [&](const CharacterPart &other) {
            const CharacterPart2D *otherArt = other.id == plan.part ? nullptr : current->FindArt(other.id);
            return otherArt != nullptr && std::ranges::any_of(otherArt->regions, [&](const CharacterRegion2D &region) { return region.page == page; });
          });
          const std::string prefix = plan.owner + "/" + from.catalogVersion + "/";
          if (single && !shared && page < current->Pages().size() && current->Pages()[page].catalog == current->Identity() &&
              current->Pages()[page].texture.starts_with(prefix)) {
            plan.page = current->Pages()[page].id;
            oldTexture = current->Pages()[page].texture;
            replacedTextures.push_back(oldTexture.substr(prefix.size()));
          }
        }
      }
      // Una página nueva lleva el ID de la pieza, o con «.art» si ese ya es de otra página del catálogo.
      if (plan.page.empty()) {
        const auto taken = [&](const std::string &id) {
          return std::ranges::any_of(current->Pages(), [&](const CharacterPage2D &page) { return page.catalog == current->Identity() && page.id == id; });
        };
        plan.page = taken(plan.part) ? plan.part + ".art" : plan.part;
        if (taken(plan.page)) {
          problems.push_back("the catalog already has pages named '" + plan.part + "' and '" + plan.page + "'");
          return std::nullopt;
        }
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
      const std::optional<std::string> png = PngBytes(atlas->page);
      if (!png) {
        problems.push_back("the atlas of the part could not be encoded as PNG");
        return std::nullopt;
      }
      if (plan.edit) {
        // Lo que la mesa no edita se conserva de la publicada: sus familias, si se puede ocultar, sus exclusiones y lo que tapa.
        if (const std::vector<std::string> families = ListOf(record, "families"); std::ranges::find(families, sheet.Part().family) != families.end()) {
          part["families"] = record["families"];
        }
        part["visibilityEditable"] = record.value("visibilityEditable", false);
        if (record.contains("excludes")) {
          part["excludes"] = record["excludes"];
        }
        const OrderedJson &oldArt = record.contains("representations") && record["representations"].contains("2d") ? record["representations"]["2d"] : OrderedJson();
        if (oldArt.is_object() && oldArt.contains("hides")) {
          part["representations"]["2d"]["hides"] = oldArt["hides"];
        }
        KeepEnds(oldArt, part["representations"]["2d"]);
        if (!Contract(record, part, plan, problems)) {
          return std::nullopt;
        }
        // Los mismos datos y el mismo atlas que la publicada: no hay nada que publicar.
        const std::optional<std::string> oldPage = oldTexture.empty() ? std::nullopt : AeProject::Files::Read(content / "Textures" / AeProject::Text::PathFromUtf8(oldTexture));
        if (SameJson(part, record) && oldPage == png) {
          problems.push_back("nothing changes in the part '" + plan.part + "': it is the published one");
          return std::nullopt;
        }
        plan.partFile = recordFile;
      }
      plan.partBytes = part.dump(2) + "\n";
      plan.pageBytes = *png;
      plan.pageSha256 = Sha256Hex(plan.pageBytes);
      plan.width = atlas->page.Width();
      plan.height = atlas->page.Height();
      plan.regions = prepared->regions;
      plan.blocks = atlas->blocks;
      if (!plan.edit) {
        return Finish(content, std::move(plan), *base, {}, {}, problems);
      }
      return Checked(root, project, Finish(content, std::move(plan), *base, {recordFile}, replacedTextures, problems), "with the edited part", problems);
    }

    std::optional<PublishPlan> PlanDefinition(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                              std::string_view definition, const std::vector<SlotChange> &slots, std::vector<std::string> &problems) {
      const std::size_t before = problems.size();
      PublishPlan plan;
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      if (base->current->Model().FindDefinition(definition) == nullptr) {
        problems.push_back("the catalog " + Identity(from) + " has no definition '" + std::string(definition) + "'");
        return std::nullopt;
      }
      // Su registro: el archivo de la lista del manifiesto que la declara, en la carpeta de la versión de partida.
      const std::string folder = VersionFolder("Characters", plan.owner, from.catalogVersion) + "/";
      std::string file;
      OrderedJson record;
      if (base->manifest.contains("definitions")) {
        for (const OrderedJson &entry : base->manifest["definitions"]) {
          if (!entry.is_string()) {
            continue;
          }
          const std::optional<std::string> bytes = AeProject::Files::Read(Under(content, folder + entry.get<std::string>()));
          OrderedJson json = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
          if (Text(json, "definitionId") == definition) {
            file = entry.get<std::string>();
            record = std::move(json);
            break;
          }
        }
      }
      if (file.empty() || !record.contains("slots") || !record["slots"].is_array()) {
        problems.push_back(from.manifest + ": no definition file with the slots of '" + std::string(definition) + "'");
        return std::nullopt;
      }
      // Cada slot pedido cambia sus piezas admitidas y, si se da, su reserva; lo demás del registro queda igual.
      bool changed = false;
      for (const SlotChange &change : slots) {
        const auto slot = std::ranges::find_if(record["slots"], [&](const OrderedJson &item) { return Text(item, "slot") == change.slot; });
        if (slot == record["slots"].end()) {
          problems.push_back("the definition '" + std::string(definition) + "' has no slot '" + change.slot + "'");
          continue;
        }
        // Una MINOR solo amplía (04 §6.3): lo que el slot ya admite sigue admitido; retirar una pieza es otra operación.
        if (slot->contains("accepts") && (*slot)["accepts"].is_array()) {
          for (const OrderedJson &old : (*slot)["accepts"]) {
            if (old.is_string() && std::ranges::find(change.accepts, old.get<std::string>()) == change.accepts.end()) {
              problems.push_back("the slot '" + change.slot + "' already accepts '" + old.get<std::string>() +
                                 "'; a MINOR version only adds parts (retiring a part is a MAJOR change)");
            }
          }
        }
        for (std::size_t i = 0; i < change.accepts.size(); ++i) {
          const std::string &accepted = change.accepts[i];
          if (std::find(change.accepts.begin(), change.accepts.begin() + static_cast<std::ptrdiff_t>(i), accepted) != change.accepts.begin() + static_cast<std::ptrdiff_t>(i)) {
            problems.push_back("the slot '" + change.slot + "' lists the part '" + accepted + "' twice");
          } else if (base->current->Model().FindPart(accepted) == nullptr) {
            problems.push_back("the catalog " + Identity(from) + " has no part '" + accepted + "' for the slot '" + change.slot + "'");
          }
        }
        OrderedJson accepts = OrderedJson::array();
        for (const std::string &accepted : change.accepts) {
          accepts.push_back(accepted);
        }
        if (!slot->contains("accepts") || (*slot)["accepts"] != accepts) {
          (*slot)["accepts"] = std::move(accepts);
          changed = true;
        }
        if (!change.fallback.empty() && Text(*slot, "fallback") != change.fallback) {
          (*slot)["fallback"] = change.fallback;
          changed = true;
        }
        // Adjunto obligatorio u opcional (04 §12.1, 5D.3): un slot obligatorio puede pasar a opcional, y pierde su reserva. Al revés, las
        // apariencias guardadas que lo dejan vacío dejarían de valer: es MAJOR.
        if (change.required && *change.required != slot->value("required", false)) {
          if (*change.required) {
            problems.push_back("the slot '" + change.slot + "' is optional; making it required is a MAJOR change (saved appearances may leave it empty)");
          } else {
            slot->erase("required");
            slot->erase("fallback");
            changed = true;
          }
        }
        // La reserva de un slot obligatorio tiene que ser una de sus piezas admitidas.
        const std::string fallback = Text(*slot, "fallback");
        if (slot->value("required", false) && std::ranges::find(change.accepts, fallback) == change.accepts.end()) {
          problems.push_back("the slot '" + change.slot + "' is required and its fallback '" + fallback + "' must be one of its accepted parts");
        }
      }
      if (problems.size() != before) {
        return std::nullopt;
      }
      if (!changed) {
        problems.push_back("nothing changes in the definition '" + std::string(definition) + "'");
        return std::nullopt;
      }
      plan.definition = definition;
      plan.definitionFile = file;
      plan.definitionBytes = record.dump(2) + "\n";
      plan.slots = slots;
      return Checked(root, project, Finish(content, std::move(plan), *base, {file}, {}, problems), "with these slots", problems);
    }

    std::optional<PublishPlan> PlanPart(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, std::string_view part,
                                        const PartChange &change, std::vector<std::string> &problems) {
      const std::size_t before = problems.size();
      PublishPlan plan;
      plan.part = part;
      plan.edit = true;
      if (!CharacterIds::Alias(part).empty()) {
        problems.push_back("'" + std::string(part) + "' comes from an imported catalog: edit it in that catalog");
        return std::nullopt;
      }
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      std::string file;
      OrderedJson record;
      if (!FindPartRecord(content, plan, *base, part, file, record)) {
        problems.push_back("the catalog " + Identity(from) + " has no part '" + std::string(part) + "'");
        return std::nullopt;
      }
      // Lo nuevo va detrás de lo publicado, con IDs válidos y sin repetir.
      OrderedJson edited = record;
      const auto append = [&](const char *list, const char *kind, const std::vector<std::string> &values) {
        if (!edited.contains(list) || !edited[list].is_array()) {
          edited[list] = OrderedJson::array();
        }
        for (const std::string &value : values) {
          const std::vector<std::string> present = ListOf(edited, list);
          if (!CharacterIds::IsLocal(value)) {
            problems.push_back("'" + value + "' is not a valid " + kind + " ID");
          } else if (std::ranges::find(present, value) != present.end()) {
            problems.push_back("the part '" + std::string(part) + "' already has the " + kind + " '" + value + "'");
          } else {
            edited[list].push_back(value);
          }
        }
      };
      append("variants", "variant", change.variants);
      append("channels", "channel", change.channels);
      if (change.visibilityEditable) {
        edited["visibilityEditable"] = *change.visibilityEditable;
      }
      // El canal de cada fragmento pedido: uno de los canales de la pieza, o ninguno.
      const std::vector<std::string> channels = ListOf(edited, "channels");
      for (const auto &[fragmentId, channel] : change.fragmentChannels) {
        OrderedJson *fragments = edited.contains("representations") && edited["representations"].contains("2d") ? &edited["representations"]["2d"]["fragments"] : nullptr;
        const auto found = fragments != nullptr && fragments->is_array()
                               ? std::ranges::find_if(*fragments, [&](const OrderedJson &fragment) { return Text(fragment, "fragmentId") == fragmentId; })
                               : OrderedJson::iterator();
        if (fragments == nullptr || !fragments->is_array() || found == fragments->end()) {
          problems.push_back("the part '" + std::string(part) + "' has no fragment '" + fragmentId + "'");
        } else if (!channel.empty() && std::ranges::find(channels, channel) == channels.end()) {
          problems.push_back("the channel '" + channel + "' is not one of the channels of '" + std::string(part) + "'");
        } else if (channel.empty()) {
          found->erase("channel");
        } else {
          (*found)["channel"] = channel;
        }
      }
      // La pieza sobre el rig (5D.3, 04 §12.1 y §18): socket y capa de cada fragmento, lo que tapa, el dibujo de cada cuadro y las uniones.
      const bool onRig = !change.fragmentSockets.empty() || !change.fragmentLayers.empty() || change.hides.has_value() || !change.poses.empty() || !change.ends.empty();
      OrderedJson *art = edited.contains("representations") && edited["representations"].is_object() && edited["representations"].contains("2d") &&
                                 edited["representations"]["2d"].is_object()
                             ? &edited["representations"]["2d"]
                             : nullptr;
      if (onRig && (art == nullptr || !art->contains("fragments") || !(*art)["fragments"].is_array() || !art->contains("regions") || !(*art)["regions"].is_object())) {
        problems.push_back("the part '" + std::string(part) + "' has no 2D art to place on a rig");
      } else if (onRig) {
        OrderedJson &fragments = (*art)["fragments"];
        OrderedJson &regions = (*art)["regions"];
        const auto fragmentOf = [&](const std::string &id) -> OrderedJson * {
          const auto found = std::ranges::find_if(fragments, [&](const OrderedJson &fragment) { return Text(fragment, "fragmentId") == id; });
          if (found == fragments.end()) {
            problems.push_back("the part '" + std::string(part) + "' has no fragment '" + id + "'");
            return nullptr;
          }
          return &*found;
        };
        // Reasignar una pieza no toca el rig: el fragmento pasa a otro socket u otra capa, que el rig tiene que tener.
        const auto bind = [&](const std::map<std::string, std::string> &values, const char *field) {
          for (const auto &[fragmentId, value] : values) {
            if (!CharacterIds::IsLocal(value)) {
              problems.push_back("'" + value + "' is not a valid " + field + " ID for the fragment '" + fragmentId + "'");
            } else if (OrderedJson *fragment = fragmentOf(fragmentId)) {
              (*fragment)[field] = value;
            }
          }
        };
        bind(change.fragmentSockets, "socket");
        bind(change.fragmentLayers, "layer");
        if (change.hides) {
          OrderedJson hides = OrderedJson::array();
          for (std::size_t i = 0; i < change.hides->size(); ++i) {
            const std::string &layer = (*change.hides)[i];
            const auto repeated = change.hides->begin() + static_cast<std::ptrdiff_t>(i);
            if (!CharacterIds::IsLocal(layer)) {
              problems.push_back("'" + layer + "' is not a valid layer ID to hide");
            } else if (std::find(change.hides->begin(), repeated, layer) != repeated) {
              problems.push_back("the part '" + std::string(part) + "' would hide the layer '" + layer + "' twice");
            } else {
              hides.push_back(layer);
            }
          }
          (*art)["hides"] = std::move(hides);
        }
        // Un dibujo por cuadro: cada cuadro elige una región que la pieza ya tiene; sin regiones, el fragmento deja esa vista de la acción.
        for (const PoseChange &pose : change.poses) {
          OrderedJson *fragment = fragmentOf(pose.fragment);
          if (fragment == nullptr) {
            continue;
          }
          const std::string view(CharacterViewName(pose.view));
          if (!CharacterIds::IsLocal(pose.action)) {
            problems.push_back("'" + pose.action + "' is not a valid action ID for the fragment '" + pose.fragment + "'");
            continue;
          }
          const auto unknown = std::ranges::find_if(pose.regions, [&](const std::string &region) { return !regions.contains(region); });
          if (unknown != pose.regions.end()) {
            problems.push_back("the part '" + std::string(part) + "' has no region '" + *unknown + "' for the fragment '" + pose.fragment + "' in action '" + pose.action +
                               "', view " + view);
            continue;
          }
          if (!fragment->contains("poses") || !(*fragment)["poses"].is_object()) {
            (*fragment)["poses"] = OrderedJson::object();
          }
          OrderedJson &poses = (*fragment)["poses"];
          if (pose.regions.empty()) {
            if (poses.contains(pose.action) && poses[pose.action].is_object()) {
              poses[pose.action].erase(view);
              if (poses[pose.action].empty()) {
                poses.erase(pose.action);
              }
            }
            continue;
          }
          if (!poses.contains(pose.action) || !poses[pose.action].is_object()) {
            poses[pose.action] = OrderedJson::object();
          }
          OrderedJson list = OrderedJson::array();
          for (const std::string &region : pose.regions) {
            list.push_back(region);
          }
          poses[pose.action][view] = std::move(list);
        }
        // Uniones: el punto de la región que debe tocar otro socket; el Character System lo comprueba en cada cuadro que la usa.
        for (const EndChange &end : change.ends) {
          if (!regions.contains(end.region) || !regions[end.region].is_object()) {
            problems.push_back("the part '" + std::string(part) + "' has no region '" + end.region + "'");
            continue;
          }
          if (!CharacterIds::IsLocal(end.socket)) {
            problems.push_back("'" + end.socket + "' is not a valid socket ID for a union of the region '" + end.region + "'");
            continue;
          }
          OrderedJson &region = regions[end.region];
          if (!end.point) {
            if (region.contains("ends") && region["ends"].is_object()) {
              region["ends"].erase(end.socket);
              if (region["ends"].empty()) {
                region.erase("ends");
              }
            }
            continue;
          }
          if (!region.contains("ends") || !region["ends"].is_object()) {
            region["ends"] = OrderedJson::object();
          }
          region["ends"][end.socket] = OrderedJson::array({end.point->x, end.point->y});
        }
      }
      // Para qué proyección está dibujada (5E.4, 04 §11.2): la dice, o deja de decirla.
      if (change.projection) {
        if (art == nullptr) {
          problems.push_back("the part '" + std::string(part) + "' has no 2D art to declare a projection for");
        } else if (change.projection->empty()) {
          art->erase("projection");
        } else if (*change.projection != "topdown" && *change.projection != "isometric" && *change.projection != "side-scroller") {
          problems.push_back("the projection of a part is topdown, isometric or side-scroller");
        } else {
          (*art)["projection"] = *change.projection;
        }
      }
      if (problems.size() != before) {
        return std::nullopt;
      }
      if (SameJson(edited, record)) {
        problems.push_back("nothing changes in the part '" + std::string(part) + "'");
        return std::nullopt;
      }
      if (!Contract(record, edited, plan, problems)) {
        return std::nullopt;
      }
      plan.partFile = file;
      plan.partBytes = edited.dump(2) + "\n";
      return Checked(root, project, Finish(content, std::move(plan), *base, {file}, {}, problems), "with the edited part", problems);
    }

    // El contrato de un rig publicado que se edita (04 §12.2 y §6.3): la cabecera y el árbol no cambian y nada se quita; añadir es MINOR, si no, PATCH.
    bool RigContract(const RigDraft &before, const RigDraft &after, PublishPlan &plan, std::vector<std::string> &problems) {
      const std::size_t start = problems.size();
      const auto major = [&](const std::string &what) {
        problems.push_back("the rig '" + before.id + "' is published: " + what + " is a MAJOR change (04 §12.2), outside F5D; give the rig a new ID instead");
      };
      if (after.revision != before.revision || after.scale != before.scale || after.projection != before.projection || after.directions != before.directions ||
          after.canvas != before.canvas || after.root != before.root || after.templateId != before.templateId) {
        major("changing its revision, scale, projection, directions, canvas, feet or template");
      }
      plan.added.clear();
      for (const RigSocket &socket : before.sockets) {
        const std::optional<std::size_t> now = after.SocketIndex(socket.id);
        if (!now) {
          major("removing the socket '" + socket.id + "'");
        } else if (after.sockets[*now].parent != socket.parent) {
          major("moving the socket '" + socket.id + "' to another parent");
        }
      }
      for (const RigSocket &socket : after.sockets) {
        if (!before.SocketIndex(socket.id)) {
          plan.added.push_back("socket " + socket.id);
        }
      }
      for (const std::string &layer : before.layers) {
        if (std::ranges::find(after.layers, layer) == after.layers.end()) {
          major("removing the layer '" + layer + "'");
        }
      }
      for (const std::string &layer : after.layers) {
        if (std::ranges::find(before.layers, layer) == before.layers.end()) {
          plan.added.push_back("layer " + layer);
        }
      }
      for (const auto &[action, clip] : before.actions) {
        const auto now = after.actions.find(action);
        if (now == after.actions.end()) {
          major("removing the action '" + action + "'");
        } else if (now->second != clip) {
          major("playing another clip in the action '" + action + "'");
        }
      }
      for (const auto &[action, clip] : after.actions) {
        if (!before.actions.contains(action)) {
          plan.added.push_back("action " + action);
        }
      }
      for (const auto &[action, views] : after.poses) {
        for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
          const CharacterView view = static_cast<CharacterView>(v);
          if (!views[v].empty() && before.Pose(action, view) == nullptr) {
            plan.added.push_back("view " + action + " " + std::string(CharacterViewName(view)));
          }
        }
      }
      for (const auto &[action, views] : before.poses) {
        for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
          const CharacterView view = static_cast<CharacterView>(v);
          if (!views[v].empty() && after.Pose(action, view) == nullptr) {
            major("removing the view " + std::string(CharacterViewName(view)) + " of '" + action + "'");
          }
        }
      }
      plan.patch = plan.added.empty();
      return problems.size() == start;
    }

    std::optional<PublishPlan> PlanRig(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const RigDraft &rig,
                                       std::vector<std::string> &problems) {
      PublishPlan plan;
      plan.rig = rig.id;
      std::string fileProblem;
      if (!ValidRigFileName(rig.id, fileProblem)) {
        problems.push_back(fileProblem);
        return std::nullopt;
      }
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      // Lo que cambia con el rig (5E.2): su archivo, sus clips en edición y las piezas que siguen a sus cuadros.
      std::string changeProblem;
      std::optional<RigChanges> changes = PlanRigChanges(Under(content, VersionFolder("Characters", plan.owner, from.catalogVersion)), base->manifest, rig, changeProblem);
      if (!changes) {
        problems.push_back(changeProblem);
        return std::nullopt;
      }
      std::vector<std::string> replaced;
      if (base->current->FindRig(rig.id) != nullptr) {
        // El rig ya está publicado: se sustituye su archivo y se compara con lo publicado.
        std::string file;
        std::string problem;
        const std::optional<OrderedJson> published = PublishedRig(content, from, rig.id, file, problem);
        if (!published) {
          problems.push_back(problem);
          return std::nullopt;
        }
        const std::optional<RigDraft> before = ReadRig(*published, problem);
        if (!before) {
          problems.push_back("the published rig '" + rig.id + "' cannot be compared: " + problem);
          return std::nullopt;
        }
        // Lo que solo es del borrador no cuenta: un clip en edición igual al publicado no cambia nada.
        if (RigJson(*before) == RigJson(rig) && changes->files.empty()) {
          problems.push_back("nothing changes in the rig '" + rig.id + "'");
          return std::nullopt;
        }
        if (!RigContract(*before, rig, plan, problems)) {
          return std::nullopt;
        }
        plan.rigEdit = true;
        plan.rigFile = file;
        replaced.push_back(file);
      } else {
        plan.rigFile = "rigs/" + rig.id + ".json";
        plan.patch = false;
      }
      plan.rigBytes = RigBytes(rig);
      // Un clip nuevo amplía el catálogo, y uno con otros cuadros cambia lo que dibujan sus piezas: es MINOR aunque el rig no gane nada más.
      // Cambiar su frecuencia, su modo o sus marcas corrige contenido: PATCH.
      for (const std::string &clip : changes->newClips) {
        plan.added.push_back("clip " + clip.substr(clip.find('/') + 1, clip.rfind('.') - clip.find('/') - 1));
        plan.patch = false;
      }
      for (const std::string &clip : changes->reframed) {
        plan.added.push_back("frames of the clip " + clip);
        plan.patch = false;
      }
      for (const CatalogFile &file : changes->files) {
        if (file.replaces) {
          replaced.push_back(file.path);
        }
      }
      plan.files = std::move(changes->files);
      plan.newClips = std::move(changes->newClips);
      plan.notes = std::move(changes->notes);
      // El impacto: las definiciones que lo usan se validan enteras con él antes de confirmar.
      for (const CharacterDefinition &definition : base->current->Model().Definitions()) {
        const auto used = definition.representations.find("2d");
        if (used != definition.representations.end() && used->second == rig.id) {
          plan.users.push_back(definition.id);
        }
      }
      return Checked(root, project, Finish(content, std::move(plan), *base, replaced, {}, problems), "with the rig", problems);
    }

    std::optional<PublishPlan> PlanTemplate(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const RigDraft &rig,
                                            std::string_view templateId, const std::vector<CharacterSource2D> &sources, std::vector<std::string> &problems) {
      PublishPlan plan;
      plan.rigTemplate = templateId;
      std::string fileProblem;
      if (!ValidRigFileName(templateId, fileProblem)) {
        problems.push_back(fileProblem);
        return std::nullopt;
      }
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      // El original permanece inmutable (04 §12.1): una plantilla publicada no se sustituye; otra plantilla lleva otro ID.
      if (base->current->FindRigTemplate(templateId) != nullptr) {
        problems.push_back("the catalog " + Identity(from) + " already publishes the rig template '" + std::string(templateId) +
                           "'; a published template does not change: give this one another ID");
        return std::nullopt;
      }
      plan.templateFile = "templates/" + std::string(templateId) + ".json";
      plan.templateBytes = TemplateBytes(rig, templateId, sources);
      plan.patch = false;
      return Checked(root, project, Finish(root / "Content", std::move(plan), *base, {}, {}, problems), "with the rig template", problems);
    }

    // El registro publicado de una definición: el archivo de la lista del manifiesto que la declara, y su JSON.
    bool FindDefinitionRecord(const fs::path &content, const PublishPlan &plan, const Base &base, std::string_view definition, std::string &file, OrderedJson &record) {
      const std::string folder = VersionFolder("Characters", plan.owner, plan.from.catalogVersion) + "/";
      for (const std::string &entry : ListOf(base.manifest, "definitions")) {
        const std::optional<std::string> bytes = AeProject::Files::Read(Under(content, folder + entry));
        OrderedJson json = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
        if (json.is_object() && Text(json, "definitionId") == definition) {
          file = entry;
          record = std::move(json);
          return true;
        }
      }
      return false;
    }

    std::optional<PublishPlan> PlanApply(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, std::string_view templateId,
                                         std::string_view definition, std::string_view rigId, std::vector<std::string> &problems) {
      PublishPlan plan;
      std::string fileProblem;
      if (!ValidRigFileName(rigId, fileProblem)) {
        problems.push_back(fileProblem);
        return std::nullopt;
      }
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      const CharacterCatalog2D &current = *base->current;
      const CharacterRigTemplate2D *found = current.FindRigTemplate(templateId);
      if (found == nullptr) {
        problems.push_back("the catalog " + Identity(from) + " publishes no rig template '" + std::string(templateId) + "'");
        return std::nullopt;
      }
      if (current.Model().FindDefinition(definition) == nullptr) {
        problems.push_back("the catalog " + Identity(from) + " has no definition '" + std::string(definition) + "'");
        return std::nullopt;
      }
      // Compatibles (04 §12.2): la misma revisión de rig y la misma escala de autoría que el rig que la definición ya usa.
      const CharacterRig2D *used = current.RigOf(definition);
      if (used != nullptr && used->id == rigId) {
        problems.push_back("the definition '" + std::string(definition) + "' already uses the rig '" + std::string(rigId) + "'");
        return std::nullopt;
      }
      if (used != nullptr && (used->revision != found->rig.revision || used->scale != found->rig.scale)) {
        problems.push_back("the definition '" + std::string(definition) + "' uses the rig '" + used->id + "' (revision " + std::to_string(used->revision) + ", scale " +
                           std::to_string(used->scale) + ") and the template '" + std::string(templateId) + "' has revision " + std::to_string(found->rig.revision) +
                           ", scale " + std::to_string(found->rig.scale) + ": a template applies to definitions with the same rig revision and scale");
        return std::nullopt;
      }
      // El rig derivado: uno nuevo con ese ID, que nace con todo lo de la plantilla, o el del catálogo que ya deriva de ella.
      if (const CharacterRig2D *existing = current.FindRig(rigId)) {
        if (existing->templateId != templateId) {
          problems.push_back("the catalog " + Identity(from) + " already has a rig '" + std::string(rigId) + "' that does not derive from the template '" +
                             std::string(templateId) + "': choose another ID");
          return std::nullopt;
        }
      } else {
        std::string file;
        std::string problem;
        const std::optional<OrderedJson> published = PublishedTemplate(content, from, templateId, file, problem);
        std::optional<RigDraft> derived = published ? ReadTemplate(*published, problem) : std::nullopt;
        if (!derived) {
          problems.push_back("the rig template '" + std::string(templateId) + "' cannot be derived: " + problem);
          return std::nullopt;
        }
        derived->id = rigId;
        derived->templateId = templateId;
        plan.rig = rigId;
        plan.rigFile = "rigs/" + std::string(rigId) + ".json";
        plan.rigBytes = RigBytes(*derived);
      }
      // La definición pasa al rig derivado; lo demás de su registro queda igual.
      std::string file;
      OrderedJson record;
      if (!FindDefinitionRecord(content, plan, *base, definition, file, record)) {
        problems.push_back(from.manifest + ": no definition file declares '" + std::string(definition) + "'");
        return std::nullopt;
      }
      if (!record.contains("representations") || !record["representations"].is_object()) {
        record["representations"] = OrderedJson::object();
      }
      record["representations"]["2d"] = std::string(rigId);
      plan.definition = definition;
      plan.definitionFile = file;
      plan.definitionBytes = record.dump(2) + "\n";
      plan.appliedTemplate = templateId;
      plan.appliedRig = rigId;
      plan.patch = false;
      return Checked(root, project, Finish(content, std::move(plan), *base, {file}, {}, problems), "with the template applied", problems);
    }

    // Un archivo que la versión gana, citado en una lista del manifiesto; false si ya hay otro con esa ruta.
    bool Listed(const fs::path &content, PublishPlan &plan, const char *list, const std::string &path, std::string bytes, std::vector<std::string> &problems) {
      if (fs::exists(Under(content, VersionFolder("Characters", plan.owner, plan.from.catalogVersion) + "/" + path))) {
        problems.push_back(path + ": the catalog " + Identity(plan.from) + " already has this file");
        return false;
      }
      CatalogFile file;
      file.path = path;
      file.bytes = std::move(bytes);
      plan.files.push_back(std::move(file));
      ManifestEntry entry;
      entry.list = list;
      entry.file = path;
      plan.listed.push_back(std::move(entry));
      return true;
    }

    // Una definición nueva (5E.4, 04 §11): otra variante de una familia, con su rig y sus slots. Su cobertura la valida el Character System.
    std::optional<PublishPlan> PlanNewDefinition(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, std::string_view definition,
                                                 std::string_view family, std::string_view rig, const std::vector<SlotChange> &slots, std::vector<std::string> &problems) {
      const std::size_t before = problems.size();
      PublishPlan plan;
      plan.newDefinition = definition;
      std::string reserved;
      if (!CharacterIds::IsLocal(definition) || !CharacterIds::IsLocal(family)) {
        problems.push_back("a definition ID uses lowercase ASCII letters, digits, '.', '_' or '-', starts with a letter and has at most 64 characters, and so does its family");
        return std::nullopt;
      }
      if (!ValidRigFileName(definition, reserved)) {
        problems.push_back(reserved); // un nombre que Windows reserva no puede ser el de su archivo
        return std::nullopt;
      }
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      if (base->current->Model().FindDefinition(definition) != nullptr) {
        problems.push_back("the catalog " + Identity(from) + " already has a definition '" + std::string(definition) + "'");
        return std::nullopt;
      }
      if (base->current->FindRig(rig) == nullptr) {
        problems.push_back("the catalog " + Identity(from) + " has no rig '" + std::string(rig) + "'");
        return std::nullopt;
      }
      if (slots.empty()) {
        problems.push_back("a definition needs at least one slot");
        return std::nullopt;
      }
      // Cada slot, con las piezas que admite, que el catálogo tiene que tener; uno obligatorio lleva su reserva, que es una de ellas.
      OrderedJson list = OrderedJson::array();
      for (std::size_t i = 0; i < slots.size(); ++i) {
        const SlotChange &slot = slots[i];
        if (!CharacterIds::IsLocal(slot.slot)) {
          problems.push_back("'" + slot.slot + "' is not a valid slot ID");
          continue;
        }
        if (std::find_if(slots.begin(), slots.begin() + static_cast<std::ptrdiff_t>(i), [&](const SlotChange &other) { return other.slot == slot.slot; }) !=
            slots.begin() + static_cast<std::ptrdiff_t>(i)) {
          problems.push_back("the slot '" + slot.slot + "' is listed twice");
          continue;
        }
        OrderedJson item = OrderedJson::object();
        item["slot"] = slot.slot;
        if (slot.required.value_or(false)) {
          item["required"] = true;
          item["fallback"] = slot.fallback;
          if (std::ranges::find(slot.accepts, slot.fallback) == slot.accepts.end()) {
            problems.push_back("the slot '" + slot.slot + "' is required and its fallback '" + slot.fallback + "' must be one of its accepted parts");
          }
        }
        OrderedJson accepts = OrderedJson::array();
        for (std::size_t a = 0; a < slot.accepts.size(); ++a) {
          const std::string &accepted = slot.accepts[a];
          if (std::find(slot.accepts.begin(), slot.accepts.begin() + static_cast<std::ptrdiff_t>(a), accepted) != slot.accepts.begin() + static_cast<std::ptrdiff_t>(a)) {
            problems.push_back("the slot '" + slot.slot + "' lists the part '" + accepted + "' twice");
          } else if (base->current->Model().FindPart(accepted) == nullptr) {
            problems.push_back("the catalog " + Identity(from) + " has no part '" + accepted + "' for the slot '" + slot.slot + "'");
          } else {
            accepts.push_back(accepted);
          }
        }
        item["accepts"] = std::move(accepts);
        list.push_back(std::move(item));
      }
      if (problems.size() != before) {
        return std::nullopt;
      }
      OrderedJson record = OrderedJson::object();
      record["definitionId"] = std::string(definition);
      record["familyId"] = std::string(family);
      record["slots"] = std::move(list);
      record["representations"]["2d"] = std::string(rig);
      if (!Listed(content, plan, "definitions", "definitions/" + std::string(definition) + ".json", record.dump(2) + "\n", problems)) {
        return std::nullopt;
      }
      plan.slots = slots;
      plan.patch = false;
      return Checked(root, project, Finish(content, std::move(plan), *base, {}, {}, problems), "with the new definition", problems);
    }

    std::optional<PublishPlan> PlanClipTemplates(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const RigDraft &rig,
                                                 const std::vector<ClipTemplateRequest> &requests, const std::vector<CharacterClip2D> &clips,
                                                 const std::vector<CharacterSource2D> &sources, std::vector<std::string> &problems) {
      PublishPlan plan;
      if (requests.empty() || requests.size() != clips.size()) {
        problems.push_back("choose at least one action to save as a clip template");
        return std::nullopt;
      }
      plan.clipTemplate = requests.front().templateId;
      plan.clipTemplates = requests.size();
      std::string problem;
      for (std::size_t i = 0; i < requests.size(); ++i) {
        const std::string &templateId = requests[i].templateId;
        if (!CharacterIds::IsLocal(templateId)) {
          problems.push_back("a clip template ID uses lowercase ASCII letters, digits, '.', '_' or '-', starts with a letter and has at most 64 characters");
          return std::nullopt;
        }
        if (!ValidRigFileName(templateId, problem)) {
          problems.push_back(problem); // un nombre que Windows reserva no puede ser el de su archivo
          return std::nullopt;
        }
        if (std::find_if(requests.begin(), requests.begin() + static_cast<std::ptrdiff_t>(i), [&](const ClipTemplateRequest &other) { return other.templateId == templateId; }) !=
            requests.begin() + static_cast<std::ptrdiff_t>(i)) {
          problems.push_back("the clip template '" + templateId + "' is listed twice");
          return std::nullopt;
        }
      }
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      for (std::size_t i = 0; i < requests.size(); ++i) {
        const std::string &templateId = requests[i].templateId;
        // Como la de rig (04 §13.2): una plantilla publicada no se sustituye; otra plantilla lleva otro ID.
        if (base->current->FindClipTemplate(templateId) != nullptr) {
          problems.push_back("the catalog " + Identity(from) + " already publishes the clip template '" + templateId +
                             "'; a published template does not change: give this one another ID");
          return std::nullopt;
        }
        std::optional<std::string> bytes = ClipTemplateBytes(rig, clips[i], requests[i].action, templateId, sources, problem);
        if (!bytes) {
          problems.push_back(problem);
          return std::nullopt;
        }
        if (!Listed(content, plan, "clipTemplates", "cliptemplates/" + templateId + ".json", std::move(*bytes), problems)) {
          return std::nullopt;
        }
      }
      plan.patch = false;
      return Checked(root, project, Finish(content, std::move(plan), *base, {}, {}, problems), requests.size() == 1 ? "with the clip template" : "with the clip templates",
                     problems);
    }

    // Un paquete compartido, cargado: tiene que validar y ser compartido.
    std::shared_ptr<const CharacterCatalog2D> LoadPackage(const fs::path &content, const AeProject::CharacterCatalogRef &package, std::vector<std::string> &problems) {
      CharacterProblems loading;
      std::shared_ptr<const CharacterCatalog2D> loaded = CharacterCatalog2D::Load(content, Engine(package), loading);
      if (!loaded) {
        problems.push_back("the package " + Identity(package) + " does not validate: " + Describe(loading));
        return nullptr;
      }
      if (!loaded->Shared()) {
        problems.push_back(Identity(package) + " is the catalog of a game, not a shared package");
        return nullptr;
      }
      return loaded;
    }

    std::optional<PublishPlan> PlanCopy(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                        const AeProject::CharacterCatalogRef &package, TemplateKind kind, std::string_view templateId, std::vector<std::string> &problems) {
      PublishPlan plan;
      plan.copiedTemplate = templateId;
      plan.package = Identity(package);
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      const bool rig = kind == TemplateKind::Rig;
      const char *list = rig ? "rigTemplates" : "clipTemplates";
      const char *what = rig ? "rig" : "clip";
      if (!LoadPackage(content, package, problems)) {
        return std::nullopt;
      }
      if (rig ? base->current->FindRigTemplate(templateId) != nullptr : base->current->FindClipTemplate(templateId) != nullptr) {
        problems.push_back("the catalog " + Identity(from) + " already publishes the " + what + " template '" + std::string(templateId) + "'");
        return std::nullopt;
      }
      // Su archivo en el paquete: el de su lista que declara ese ID.
      const std::optional<std::string> manifestBytes = AeProject::Files::Read(Under(content, package.manifest));
      const OrderedJson manifest = manifestBytes ? OrderedJson::parse(*manifestBytes, nullptr, false) : OrderedJson();
      const std::string folder = package.manifest.substr(0, package.manifest.rfind('/') + 1);
      std::string file;
      std::string bytes;
      OrderedJson record;
      for (const std::string &entry : ListOf(manifest, list)) {
        const std::optional<std::string> read = AeProject::Files::Read(Under(content, folder + entry));
        OrderedJson json = read ? OrderedJson::parse(*read, nullptr, false) : OrderedJson();
        if (json.is_object() && Text(json, "templateId") == templateId) {
          file = entry;
          bytes = *read;
          record = std::move(json);
          break;
        }
      }
      if (file.empty()) {
        problems.push_back("the package " + Identity(package) + " publishes no " + what + " template '" + std::string(templateId) + "'");
        return std::nullopt;
      }
      // La copia dice de dónde sale (04 §14.2): el archivo del paquete, con su huella, detrás de los orígenes que ya traía.
      if (!record.contains("sources") || !record["sources"].is_array()) {
        record["sources"] = OrderedJson::array();
      }
      OrderedJson source = OrderedJson::object();
      source["path"] = Identity(package) + "/" + file;
      source["sha256"] = Sha256Hex(bytes);
      record["sources"].push_back(std::move(source));
      if (!Listed(content, plan, list, std::string(rig ? "templates/" : "cliptemplates/") + std::string(templateId) + ".json", record.dump(2) + "\n", problems)) {
        return std::nullopt;
      }
      // Una plantilla de rig nombra el clip de cada acción: los que el catálogo no tiene llegan con ella, tal como los publica el paquete.
      if (rig && record.contains("actions") && record["actions"].is_object()) {
        for (const auto &action : record["actions"].items()) {
          const std::string clip = action.value().is_string() ? action.value().get<std::string>() : std::string();
          const std::string path = "clips/" + clip + ".json";
          if (clip.empty() || base->current->FindClip(clip) != nullptr || std::ranges::find(plan.newClips, path) != plan.newClips.end()) {
            continue;
          }
          std::optional<std::string> found;
          for (const std::string &entry : ListOf(manifest, "clips2d")) {
            const std::optional<std::string> read = AeProject::Files::Read(Under(content, folder + entry));
            const OrderedJson json = read ? OrderedJson::parse(*read, nullptr, false) : OrderedJson();
            if (json.is_object() && Text(json, "clipId") == clip) {
              found = read;
              break;
            }
          }
          if (!found) {
            continue; // el paquete no lo trae: la validación de abajo dice qué clip falta
          }
          if (fs::exists(Under(content, VersionFolder("Characters", plan.owner, plan.from.catalogVersion) + "/" + path))) {
            problems.push_back(path + ": the catalog " + Identity(plan.from) + " already has this file for another clip");
            return std::nullopt;
          }
          CatalogFile file;
          file.path = path;
          file.bytes = std::move(*found);
          plan.files.push_back(std::move(file));
          plan.newClips.push_back(path);
          plan.notes.push_back("clip " + clip + ": comes with the template");
        }
      }
      plan.patch = false;
      return Checked(root, project, Finish(content, std::move(plan), *base, {}, {}, problems), "with the copied template", problems);
    }

    std::optional<PublishPlan> PlanImport(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                          const AeProject::CharacterCatalogRef &package, std::string_view alias, std::string_view part, std::vector<std::string> &problems) {
      PublishPlan plan;
      plan.package = Identity(package);
      if (!CharacterIds::IsLocal(alias) || !CharacterIds::IsLocal(part)) {
        problems.push_back("choose a part of the package and the alias it is imported with: lowercase ASCII letters, digits, '.', '_' or '-'");
        return std::nullopt;
      }
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      const std::shared_ptr<const CharacterCatalog2D> loaded = LoadPackage(content, package, problems);
      if (!loaded) {
        return std::nullopt;
      }
      if (loaded->Model().FindPart(part) == nullptr || loaded->FindArt(part) == nullptr) {
        problems.push_back("the package " + Identity(package) + " has no part '" + std::string(part) + "'");
        return std::nullopt;
      }
      // La importación de ese paquete: se amplía con la pieza, o nace con su alias. Un alias es de un solo paquete.
      OrderedJson imports = base->manifest.contains("imports") && base->manifest["imports"].is_array() ? base->manifest["imports"] : OrderedJson::array();
      OrderedJson *declared = nullptr;
      for (OrderedJson &item : imports) {
        if (Text(item, "catalogId") == package.catalogId) {
          declared = &item;
        } else if (Text(item, "alias") == alias) {
          problems.push_back("the alias '" + std::string(alias) + "' already imports " + Text(item, "catalogId") + "@" + Text(item, "catalogVersion"));
          return std::nullopt;
        }
      }
      if (declared != nullptr) {
        if (Text(*declared, "catalogVersion") != package.catalogVersion) {
          problems.push_back("the catalog " + Identity(from) + " already imports " + package.catalogId + "@" + Text(*declared, "catalogVersion") +
                             "; update that import to " + package.catalogVersion + " first");
          return std::nullopt;
        }
        if (Text(*declared, "alias") != alias) {
          problems.push_back("the catalog " + Identity(from) + " already imports " + Identity(package) + " with the alias '" + Text(*declared, "alias") + "'");
          return std::nullopt;
        }
        const std::vector<std::string> exports = ListOf(*declared, "exports");
        if (std::ranges::find(exports, std::string(part)) != exports.end()) {
          problems.push_back("the catalog " + Identity(from) + " already imports '" + std::string(alias) + ":" + std::string(part) + "'");
          return std::nullopt;
        }
        (*declared)["exports"].push_back(std::string(part));
      } else {
        OrderedJson item = OrderedJson::object();
        item["alias"] = std::string(alias);
        item["catalogId"] = package.catalogId;
        item["catalogVersion"] = package.catalogVersion;
        item["manifest"] = package.manifest;
        item["exports"] = OrderedJson::array({std::string(part)});
        imports.push_back(std::move(item));
      }
      plan.imports = imports.dump();
      plan.imported = std::string(alias) + ":" + std::string(part);
      plan.patch = false;
      return Checked(root, project, Finish(content, std::move(plan), *base, {}, {}, problems), "with the imported part", problems);
    }

    std::optional<PublishPlan> PlanUpdate(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                          const AeProject::CharacterCatalogRef &package, std::vector<std::string> &problems) {
      PublishPlan plan;
      plan.package = Identity(package);
      const std::optional<Base> base = Begin(root, project, from, plan, problems);
      if (!base) {
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      const std::shared_ptr<const CharacterCatalog2D> loaded = LoadPackage(content, package, problems);
      if (!loaded) {
        return std::nullopt;
      }
      OrderedJson imports = base->manifest.contains("imports") && base->manifest["imports"].is_array() ? base->manifest["imports"] : OrderedJson::array();
      const auto declared = std::ranges::find_if(imports, [&](const OrderedJson &item) { return Text(item, "catalogId") == package.catalogId; });
      if (declared == imports.end()) {
        problems.push_back("the catalog " + Identity(from) + " does not import " + package.catalogId);
        return std::nullopt;
      }
      if (Text(*declared, "catalogVersion") == package.catalogVersion) {
        problems.push_back("the catalog " + Identity(from) + " already imports " + Identity(package));
        return std::nullopt;
      }
      // Una dependencia ausente bloquea al consumidor (04 §14.2): lo que toma del paquete tiene que seguir en esa versión.
      const std::string alias = Text(*declared, "alias");
      const std::size_t before = problems.size();
      for (const std::string &part : ListOf(*declared, "exports")) {
        if (loaded->Model().FindPart(part) == nullptr) {
          problems.push_back("the package " + Identity(package) + " no longer has the part '" + part + "', which the catalog imports as '" + alias + ":" + part + "'");
        }
      }
      if (problems.size() != before) {
        return std::nullopt;
      }
      (*declared)["catalogVersion"] = package.catalogVersion;
      (*declared)["manifest"] = package.manifest;
      plan.imports = imports.dump();
      plan.movedImport = alias;
      plan.patch = false;
      return Checked(root, project, Finish(content, std::move(plan), *base, {}, {}, problems), "with the updated import", problems);
    }

    // Los tres números de una versión exacta, para ordenarlas; vacío si no lo es.
    std::optional<std::array<long long, 3>> VersionNumbers(std::string_view version) {
      if (!CharacterIds::IsVersion(version)) {
        return std::nullopt;
      }
      const std::vector<std::string> numbers = Split(version, '.');
      try {
        return std::array<long long, 3>{std::stoll(numbers[0]), std::stoll(numbers[1]), std::stoll(numbers[2])};
      } catch (const std::exception &) {
        return std::nullopt;
      }
    }

    // Dónde se prepara un paquete antes de instalarlo: .ae-characterlab/<ID>/package/.
    fs::path PackageFolder(const fs::path &root, std::string_view project) {
      return root / "Games" / "Projects" / ".ae-characterlab" / AeProject::Text::PathFromUtf8(project) / "package";
    }

    // El paquete del plan, entero y solo, fuera de Content/, y lo que dice de él el Character System.
    std::string StagePackage(const fs::path &root, const PackagePlan &plan, CharacterProblems &checked) {
      const fs::path stage = PackageFolder(root, plan.project);
      if (!AeProject::Files::RemoveTree(stage)) {
        return AeProject::Text::PathToUtf8(stage) + ": the previous attempt could not be removed";
      }
      for (const CatalogFile &file : plan.files) {
        AeProject::Files::Write(Under(stage / "Content", file.path), file.bytes);
      }
      CharacterProblems loading;
      const std::shared_ptr<const CharacterCatalog2D> loaded = CharacterCatalog2D::Load(stage / "Content", Engine(plan.to), loading);
      if (!loaded || !loaded->Shared()) {
        if (loading.empty()) {
          loading.push_back(CharacterProblem{"invalid-catalog", Identity(plan.to), "", "", "", "does not validate as a shared package"});
        }
        checked = std::move(loading);
      }
      return {};
    }
  } // namespace

  bool PartChange::Empty() const {
    return variants.empty() && channels.empty() && !visibilityEditable && fragmentChannels.empty() && fragmentSockets.empty() && fragmentLayers.empty() && !hides &&
           poses.empty() && ends.empty() && !projection;
  }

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

  std::string NextPatch(std::string_view version, int step) {
    if (!CharacterIds::IsVersion(version) || step < 1) {
      return {};
    }
    const std::vector<std::string> numbers = Split(version, '.');
    try {
      return numbers[0] + "." + numbers[1] + "." + std::to_string(std::stoll(numbers[2]) + step);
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

  std::optional<PublishPlan> PlanDefinitionPublish(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                                   std::string_view definition, const std::vector<SlotChange> &slots, std::vector<std::string> &problems) {
    try {
      return PlanDefinition(root, project, from, definition, slots, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanDefinitionCreate(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, std::string_view definition,
                                                  std::string_view family, std::string_view rig, const std::vector<SlotChange> &slots, std::vector<std::string> &problems) {
    try {
      return PlanNewDefinition(root, project, from, definition, family, rig, slots, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanPartEdit(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, std::string_view part,
                                          const PartChange &change, std::vector<std::string> &problems) {
    try {
      return PlanPart(root, project, from, part, change, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanRigPublish(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const RigDraft &rig,
                                            std::vector<std::string> &problems) {
    try {
      return PlanRig(root, project, from, rig, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanTemplatePublish(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const RigDraft &rig,
                                                 std::string_view templateId, std::vector<std::string> &problems, const std::vector<CharacterSource2D> &sources) {
    try {
      return PlanTemplate(root, project, from, rig, templateId, sources, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanTemplateApply(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, std::string_view templateId,
                                               std::string_view definition, std::string_view rigId, std::vector<std::string> &problems) {
    try {
      return PlanApply(root, project, from, templateId, definition, rigId, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanClipTemplatePublish(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const RigDraft &rig,
                                                     const CharacterClip2D &clip, std::string_view action, std::string_view templateId, std::vector<std::string> &problems,
                                                     const std::vector<CharacterSource2D> &sources) {
    ClipTemplateRequest request;
    request.action = action;
    request.templateId = templateId;
    return PlanClipTemplatesPublish(root, project, from, rig, std::vector<ClipTemplateRequest>(1, request), std::vector<CharacterClip2D>(1, clip), problems, sources);
  }

  std::optional<PublishPlan> PlanClipTemplatesPublish(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, const RigDraft &rig,
                                                      const std::vector<ClipTemplateRequest> &requests, const std::vector<CharacterClip2D> &clips,
                                                      std::vector<std::string> &problems, const std::vector<CharacterSource2D> &sources) {
    try {
      return PlanClipTemplates(root, project, from, rig, requests, clips, sources, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanTemplateCopy(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                              const AeProject::CharacterCatalogRef &package, TemplateKind kind, std::string_view templateId, std::vector<std::string> &problems) {
    try {
      return PlanCopy(root, project, from, package, kind, templateId, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanPartImport(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                            const AeProject::CharacterCatalogRef &package, std::string_view alias, std::string_view part, std::vector<std::string> &problems) {
    try {
      return PlanImport(root, project, from, package, alias, part, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::optional<PublishPlan> PlanImportUpdate(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from,
                                              const AeProject::CharacterCatalogRef &package, std::vector<std::string> &problems) {
    try {
      return PlanUpdate(root, project, from, package, problems);
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the publication could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  std::vector<SharedPackage> SharedPackages(const fs::path &root) {
    // Cada manifiesto compartido de Characters/<dueño>/<versión>/; de cada catalogId, la versión más alta.
    std::map<std::string, AeProject::CharacterCatalogRef> latest;
    const fs::path characters = root / "Content" / "Characters";
    std::error_code error;
    for (const fs::directory_entry &owner : fs::directory_iterator(characters, error)) {
      std::error_code kind;
      if (!owner.is_directory(kind) || AeProject::Files::IsLink(owner.path())) {
        continue;
      }
      for (const fs::directory_entry &version : fs::directory_iterator(owner.path(), kind)) {
        const std::string number = AeProject::Text::PathToUtf8(version.path().filename());
        std::error_code inner;
        if (!version.is_directory(inner) || !VersionNumbers(number)) {
          continue;
        }
        for (const fs::directory_entry &file : fs::directory_iterator(version.path(), inner)) {
          std::error_code regular;
          if (!file.is_regular_file(regular) || file.path().extension() != ".json") {
            continue;
          }
          const std::optional<std::string> bytes = AeProject::Files::Read(file.path());
          const OrderedJson manifest = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
          if (!manifest.is_object() || !manifest.contains("shared") || !manifest["shared"].is_boolean() || !manifest["shared"].get<bool>() ||
              Text(manifest, "catalogId").empty() || Text(manifest, "catalogVersion") != number) {
            continue;
          }
          AeProject::CharacterCatalogRef reference;
          reference.catalogId = Text(manifest, "catalogId");
          reference.catalogVersion = number;
          reference.manifest = "Characters/" + AeProject::Text::PathToUtf8(owner.path().filename()) + "/" + number + "/" + AeProject::Text::PathToUtf8(file.path().filename());
          const auto known = latest.find(reference.catalogId);
          if (known == latest.end() || *VersionNumbers(known->second.catalogVersion) < *VersionNumbers(number)) {
            latest[reference.catalogId] = reference;
          }
        }
      }
    }
    std::vector<SharedPackage> packages;
    for (const auto &[id, reference] : latest) {
      SharedPackage package;
      package.reference = reference;
      CharacterProblems loading;
      package.catalog = CharacterCatalog2D::Load(root / "Content", Engine(reference), loading);
      for (const CharacterProblem &problem : loading) {
        package.problems.push_back(DescribeCharacterProblem(problem));
      }
      packages.push_back(std::move(package));
    }
    return packages;
  }

  std::optional<PackagePlan> PlanPackage(const fs::path &root, std::string_view project, const AeProject::CharacterCatalogRef &from, std::string_view packageId,
                                         std::string_view owner, const std::vector<std::string> &parts, const std::vector<std::string> &rigTemplates,
                                         const std::vector<std::string> &clipTemplates, std::vector<std::string> &problems) {
    try {
      PackagePlan plan;
      plan.project = project;
      plan.from = from;
      plan.owner = owner;
      plan.parts = parts;
      plan.rigTemplates = rigTemplates;
      plan.clipTemplates = clipTemplates;
      const std::size_t before = problems.size();
      std::string reserved;
      if (!CharacterIds::IsLocal(packageId) || !ValidRigFileName(packageId, reserved)) {
        problems.push_back("a package ID uses lowercase ASCII letters, digits, '.', '_' or '-', starts with a letter and has at most 64 characters");
        return std::nullopt;
      }
      // Su carpeta en Characters/ y en Textures/: letras y dígitos ASCII, empezando por una letra, como las de los catálogos de los juegos.
      const bool named = !owner.empty() && owner.size() <= 64 && std::isalpha(static_cast<unsigned char>(owner.front())) &&
                         std::ranges::all_of(owner, [](unsigned char c) { return c < 128 && std::isalnum(c); });
      if (!named || !ValidRigFileName(AeProject::Text::Lower(owner), reserved)) {
        problems.push_back("the folder of a package uses ASCII letters and digits, starts with a letter and has at most 64 characters");
        return std::nullopt;
      }
      if (parts.empty() && rigTemplates.empty() && clipTemplates.empty()) {
        problems.push_back("choose at least one part or template for the package");
        return std::nullopt;
      }
      const fs::path content = root / "Content";
      const std::vector<std::string> steps = Split(from.manifest, '/');
      if (steps.size() != 4 || steps[0] != "Characters") {
        problems.push_back("the catalog manifest '" + from.manifest + "' is not Characters/<owner>/" + from.catalogVersion + "/<file>.json");
        return std::nullopt;
      }
      if (AeProject::Text::Lower(steps[1]) == AeProject::Text::Lower(owner)) {
        problems.push_back("Characters/" + std::string(owner) + " is the folder of the catalog of the game: a package needs its own");
        return std::nullopt;
      }
      CharacterProblems loading;
      const std::shared_ptr<const CharacterCatalog2D> current = CharacterCatalog2D::Load(content, Engine(from), loading);
      if (!current) {
        problems.push_back("the catalog " + Identity(from) + " does not validate: " + Describe(loading));
        return std::nullopt;
      }
      const std::optional<std::string> manifestBytes = AeProject::Files::Read(Under(content, from.manifest));
      const OrderedJson source = manifestBytes ? OrderedJson::parse(*manifestBytes, nullptr, false) : OrderedJson();
      const std::string sourceFolder = "Characters/" + steps[1] + "/" + steps[2] + "/";

      // La versión: 1.0.0 la primera vez; con el paquete ya publicado, la MINOR siguiente a la más alta. La carpeta es de un solo paquete.
      std::string highest;
      std::error_code error;
      for (const fs::directory_entry &version : fs::directory_iterator(Under(content, "Characters/" + std::string(owner)), error)) {
        const std::string number = AeProject::Text::PathToUtf8(version.path().filename());
        if (!VersionNumbers(number)) {
          continue;
        }
        const std::optional<std::string> bytes = AeProject::Files::Read(version.path() / "catalog.json");
        const OrderedJson manifest = bytes ? OrderedJson::parse(*bytes, nullptr, false) : OrderedJson();
        if (Text(manifest, "catalogId") != packageId || !manifest.contains("shared") || !manifest["shared"].is_boolean() || !manifest["shared"].get<bool>()) {
          problems.push_back("Characters/" + std::string(owner) + "/" + number + " is not a version of the shared package '" + std::string(packageId) + "': choose another folder");
          return std::nullopt;
        }
        if (highest.empty() || *VersionNumbers(highest) < *VersionNumbers(number)) {
          highest = number;
        }
      }
      const std::string version = highest.empty() ? std::string("1.0.0") : NextVersion(highest);
      const std::string characters = "Characters/" + std::string(owner) + "/" + version + "/";
      const std::string textures = std::string(owner) + "/" + version + "/";
      plan.to = {std::string(packageId), version, characters + "catalog.json"};
      const auto add = [&plan](std::string path, std::string bytes) {
        CatalogFile file;
        file.path = std::move(path);
        file.bytes = std::move(bytes);
        plan.files.push_back(std::move(file));
      };
      // Un registro de una lista del manifiesto de partida, por su ID: sus bytes tal cual.
      const auto record = [&](const char *list, const char *key, const std::string &id, std::string &bytes, OrderedJson &json) {
        for (const std::string &entry : ListOf(source, list)) {
          const std::optional<std::string> read = AeProject::Files::Read(Under(content, sourceFolder + entry));
          OrderedJson parsed = read ? OrderedJson::parse(*read, nullptr, false) : OrderedJson();
          if (parsed.is_object() && Text(parsed, key) == id) {
            bytes = *read;
            json = std::move(parsed);
            return true;
          }
        }
        return false;
      };
      OrderedJson manifest = OrderedJson::object();
      manifest["schemaVersion"] = 1;
      manifest["catalogId"] = std::string(packageId);
      manifest["catalogVersion"] = version;
      manifest["shared"] = true;
      manifest["imports"] = OrderedJson::array();
      manifest["definitions"] = OrderedJson::array();
      manifest["parts"] = OrderedJson::array();
      manifest["rigs2d"] = OrderedJson::array();
      if (!rigTemplates.empty()) {
        manifest["rigTemplates"] = OrderedJson::array();
      }
      manifest["clips2d"] = OrderedJson::array();
      if (!clipTemplates.empty()) {
        manifest["clipTemplates"] = OrderedJson::array();
      }
      manifest["pages"] = OrderedJson::array();
      manifest["migrations"] = OrderedJson::array();
      // Las piezas, propias del proyecto, con su registro tal cual y las páginas enteras de sus dibujos.
      std::vector<std::string> pages;
      for (std::size_t i = 0; i < parts.size(); ++i) {
        const std::string &part = parts[i];
        std::string bytes;
        OrderedJson json;
        if (std::find(parts.begin(), parts.begin() + static_cast<std::ptrdiff_t>(i), part) != parts.begin() + static_cast<std::ptrdiff_t>(i)) {
          problems.push_back("the part '" + part + "' is listed twice");
        } else if (!CharacterIds::Alias(part).empty()) {
          problems.push_back("'" + part + "' comes from an imported catalog: a package only carries parts of this catalog");
        } else if (!record("parts", "partId", part, bytes, json)) {
          problems.push_back("the catalog " + Identity(from) + " has no part '" + part + "'");
        } else {
          add(characters + PartFile(part), std::move(bytes));
          manifest["parts"].push_back(PartFile(part));
          if (json.contains("representations") && json["representations"].is_object() && json["representations"].contains("2d") &&
              json["representations"]["2d"].is_object() && json["representations"]["2d"].contains("regions") && json["representations"]["2d"]["regions"].is_object()) {
            for (const auto &region : json["representations"]["2d"]["regions"].items()) {
              const std::string page = Text(region.value(), "page");
              if (!page.empty() && std::ranges::find(pages, page) == pages.end()) {
                pages.push_back(page);
              }
            }
          }
        }
      }
      for (const std::string &page : pages) {
        const OrderedJson *declared = nullptr;
        if (source.contains("pages") && source["pages"].is_array()) {
          for (const OrderedJson &item : source["pages"]) {
            if (Text(item, "pageId") == page) {
              declared = &item;
            }
          }
        }
        const std::optional<std::string> image = declared != nullptr ? AeProject::Files::Read(Under(content, "Textures/" + Text(*declared, "texture"))) : std::nullopt;
        if (!image) {
          problems.push_back("the page '" + page + "' of the catalog " + Identity(from) + " could not be read");
          continue;
        }
        OrderedJson item = *declared;
        item["texture"] = textures + page + ".png";
        manifest["pages"].push_back(std::move(item));
        add("Textures/" + textures + page + ".png", *image);
      }
      // Las plantillas, con su archivo tal cual.
      const auto templates = [&](const std::vector<std::string> &ids, const char *list, const char *folder, const char *what) {
        for (std::size_t i = 0; i < ids.size(); ++i) {
          std::string bytes;
          OrderedJson json;
          if (std::find(ids.begin(), ids.begin() + static_cast<std::ptrdiff_t>(i), ids[i]) != ids.begin() + static_cast<std::ptrdiff_t>(i)) {
            problems.push_back(std::string("the ") + what + " template '" + ids[i] + "' is listed twice");
          } else if (!record(list, "templateId", ids[i], bytes, json)) {
            problems.push_back("the catalog " + Identity(from) + " publishes no " + what + " template '" + ids[i] + "'");
          } else {
            add(characters + folder + ids[i] + ".json", std::move(bytes));
            manifest[list].push_back(std::string(folder) + ids[i] + ".json");
          }
        }
      };
      templates(rigTemplates, "rigTemplates", "templates/", "rig");
      templates(clipTemplates, "clipTemplates", "cliptemplates/", "clip");
      // Una plantilla de rig nombra el clip de cada acción, y el paquete tiene que validar solo: esos clips viajan con ella, tal cual.
      for (const std::string &id : rigTemplates) {
        std::string bytes;
        OrderedJson json;
        if (!record("rigTemplates", "templateId", id, bytes, json) || !json.contains("actions") || !json["actions"].is_object()) {
          continue;
        }
        for (const auto &action : json["actions"].items()) {
          const std::string clip = action.value().is_string() ? action.value().get<std::string>() : std::string();
          std::string clipBytes;
          OrderedJson clipJson;
          if (clip.empty() || std::ranges::find(plan.clips, clip) != plan.clips.end() || !record("clips2d", "clipId", clip, clipBytes, clipJson)) {
            continue;
          }
          plan.clips.push_back(clip);
          add(characters + "clips/" + clip + ".json", std::move(clipBytes));
          manifest["clips2d"].push_back("clips/" + clip + ".json");
        }
      }
      if (problems.size() != before) {
        return std::nullopt;
      }
      add(plan.to.manifest, manifest.dump(2) + "\n");
      // Antes de confirmar, el Character System lo valida solo, fuera de Content/: un paquete no depende de ningún juego.
      CharacterProblems checked;
      const std::string failure = StagePackage(root, plan, checked);
      (void)AeProject::Files::RemoveTree(PackageFolder(root, project));
      if (!failure.empty()) {
        problems.push_back(failure);
        return std::nullopt;
      }
      if (!checked.empty()) {
        problems.push_back("the package " + Identity(plan.to) + " does not validate; nothing was written to Content/:");
        for (const CharacterProblem &problem : checked) {
          problems.push_back(DescribeCharacterProblem(problem));
        }
        return std::nullopt;
      }
      return plan;
    } catch (const AeProject::Failure &failure) {
      problems.push_back(Describe(failure));
    } catch (const std::exception &cause) {
      problems.push_back(std::string("the package could not be prepared: ") + cause.what());
    }
    return std::nullopt;
  }

  PublishResult PublishPackage(const fs::path &root, const PackagePlan &plan) {
    PublishResult result;
    const fs::path stage = PackageFolder(root, plan.project);
    const fs::path staged = stage / "Content";
    try {
      // 1. El paquete, entero, fuera de Content/, y validado por el Character System.
      CharacterProblems checked;
      if (const std::string failure = StagePackage(root, plan, checked); !failure.empty()) {
        result.message = failure;
        return result;
      }
      if (!checked.empty()) {
        result.message = "the package " + Identity(plan.to) + " does not validate; nothing was installed: " + Describe(checked);
        return result;
      }
      // 2. Instalarlo bajo el bloqueo de autoría: sus páginas y después sus registros, cada carpeta entera. Una versión publicada nunca
      // se sobrescribe: si ya está, tiene que ser igual byte a byte.
      const std::string charactersFolder = VersionFolder("Characters", plan.owner, plan.to.catalogVersion);
      const std::string texturesFolder = VersionFolder("Textures", plan.owner, plan.to.catalogVersion);
      {
        const AeProject::Files::ExclusiveLock lock(AeProject::AuthoringLockPath(root), "characterlab package", AeProject::DEFAULT_LOCK_WAIT);
        std::vector<std::pair<fs::path, fs::path>> moves;
        if (Present(Under(staged, texturesFolder))) {
          moves.emplace_back(Under(staged, texturesFolder), Under(root / "Content", texturesFolder));
        }
        moves.emplace_back(Under(staged, charactersFolder), Under(root / "Content", charactersFolder));
        for (const auto &[from, to] : moves) {
          if (Present(to) && (AeProject::Files::IsLink(to) || !SameTree(from, to))) {
            result.retry = true;
            result.message = AeProject::Text::PathToUtf8(to.lexically_relative(root)) +
                             " appeared with other contents; a published version is never overwritten; nothing was installed; prepare the package again";
            return result;
          }
        }
        for (const auto &[from, to] : moves) {
          if (!Present(to)) {
            fs::create_directories(to.parent_path());
            AeProject::Files::MoveFolder(from, to);
          }
        }
      }
      result.installed = true;
      // 3. Releerlo donde lo leerá quien lo importe.
      CharacterProblems installed;
      if (!CharacterCatalog2D::Load(root / "Content", Engine(plan.to), installed)) {
        result.message = "the installed package " + Identity(plan.to) + " does not validate: " + Describe(installed);
        return result;
      }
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

  PublishResult Publish(const fs::path &root, const AeProject::Catalog &generator, const PublishPlan &plan, const PublishHook &hook) {
    PublishResult result;
    const fs::path stage = PublishFolder(root, plan.project);
    const fs::path staged = stage / "Content";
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

      // 1. La versión nueva, entera, fuera de Content/, y validada por el Character System.
      const std::string charactersFolder = VersionFolder("Characters", plan.owner, plan.to.catalogVersion);
      const std::string texturesFolder = VersionFolder("Textures", plan.owner, plan.to.catalogVersion);
      CharacterProblems checked;
      if (const std::string failure = Stage(root, plan, checked); !failure.empty()) {
        result.message = failure;
        return result;
      }
      if (!checked.empty()) {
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
            AeProject::Files::MoveFolder(from, to); // espera a que el antivirus suelte los archivos recién escritos (H-58)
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
