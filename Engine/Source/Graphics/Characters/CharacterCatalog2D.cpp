#include "Graphics/Characters/CharacterCatalog2D.h"
#include "CharacterJson.h"
#include "Utils/Sha256.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <numbers>
#include <set>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;
using namespace CharacterJson;

namespace {
  constexpr std::size_t MAX_JSON_BYTES = 4 * 1024 * 1024; // un JSON de metadatos mayor es un error de datos
  constexpr std::uintmax_t MAX_PAGE_BYTES = 64 * 1024 * 1024; // una página mayor no cabe en el presupuesto de un juego 2D
  constexpr int MAX_PAGE_SIDE = 8192; // lado máximo de una página, el de las texturas de cualquier GPU actual
  constexpr int MAX_COORDINATE = 8192; // sockets, raíz y pivotes fuera de este margen son datos dañados
  constexpr std::size_t MAX_ENTRIES = 1024; // definiciones, piezas, rigs, clips o páginas de un catálogo
  constexpr std::size_t MAX_SOCKETS = 64;
  constexpr std::size_t MAX_LAYERS = 64;
  constexpr std::size_t MAX_FRAGMENTS = 64; // fragmentos de una pieza
  constexpr std::size_t MAX_POSTURES = 64; // órdenes por postura de un rig
  constexpr int MAX_FRAMES = 256; // cuadros de un clip
  constexpr double MAX_FPS = 240;
  constexpr int MAX_IMPORT_DEPTH = 8; // importaciones encadenadas
  constexpr std::size_t MAX_SOURCE_PATH = 1024; // ruta anotada de un archivo de origen de una plantilla
  constexpr double LIMIT_EPSILON = 1e-6; // grados de holgura al comparar con un límite: el mismo cuadro da lo mismo en Debug y en Release
  constexpr std::array<std::string_view, CHARACTER_VIEW_COUNT> VIEW_NAMES = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};

  // Huella SHA-256 escrita como la publica el catálogo: 64 dígitos hexadecimales en minúsculas.
  bool IsSha256Hex(std::string_view text) {
    return text.size() == 64 && std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
  }

  // Un ángulo legible en los diagnósticos, con un decimal.
  std::string Degrees(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", value);
    return text;
  }

  std::string PointText(CharacterPoint point) { return "[" + std::to_string(point.x) + ", " + std::to_string(point.y) + "]"; }

  // Ruta relativa con '/', sin "..", sin raíz ni unidad: queda dentro de su carpeta (04 §3.2).
  std::string RelativePathProblem(std::string_view path) {
    if (path.empty() || path.size() > 240) {
      return "must be a relative path of 1 to 240 characters";
    }
    if (path.find('\\') != std::string_view::npos) {
      return "must use '/' as separator";
    }
    if (path.front() == '/' || path.find(':') != std::string_view::npos) {
      return "must be relative, without a root or a drive";
    }
    std::size_t start = 0;
    while (start <= path.size()) {
      const std::size_t end = std::min(path.find('/', start), path.size());
      const std::string_view part = path.substr(start, end - start);
      if (part.empty() || part == "." || part == "..") {
        return "must not have empty, '.' or '..' components";
      }
      if (std::ranges::any_of(part, [](char c) { return static_cast<unsigned char>(c) < 32 || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|'; })) {
        return "has a character that a file name cannot have";
      }
      start = end + 1;
    }
    return "";
  }

  // Comprueba cada componente con su nombre exacto: en Windows "Parts" encontraría "parts" y fallaría en otro sistema.
  bool ExistsExactly(const fs::path &root, std::string_view relative) {
    fs::path folder = root;
    std::size_t start = 0;
    while (start < relative.size()) {
      const std::size_t end = std::min(relative.find('/', start), relative.size());
      const std::string name(relative.substr(start, end - start));
      bool found = false;
      std::error_code ec;
      for (fs::directory_iterator it(folder, ec), last; !ec && it != last; it.increment(ec)) {
        if (it->path().filename().u8string() == std::u8string(name.begin(), name.end())) {
          found = true;
          break;
        }
      }
      if (!found) {
        return false;
      }
      folder /= name;
      start = end + 1;
    }
    std::error_code ec;
    return fs::is_regular_file(folder, ec);
  }

  std::optional<std::string> ReadBytes(const fs::path &path, std::uintmax_t limit, std::string &error) {
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec) {
      error = "could not be read";
      return std::nullopt;
    }
    if (size > limit) {
      error = "is larger than " + std::to_string(limit) + " bytes";
      return std::nullopt;
    }
    std::ifstream in(path, std::ios::binary);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (!in || !in.read(bytes.data(), static_cast<std::streamsize>(size))) {
      error = "could not be read";
      return std::nullopt;
    }
    return bytes;
  }

  // Tamaño de un PNG por su cabecera IHDR, sin decodificar la imagen.
  std::optional<CharacterPoint> PngSize(std::string_view bytes) {
    static constexpr unsigned char SIGNATURE[] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (bytes.size() < 24 || !std::equal(std::begin(SIGNATURE), std::end(SIGNATURE), bytes.begin(), [](unsigned char a, char b) { return a == static_cast<unsigned char>(b); }) ||
        bytes.substr(12, 4) != "IHDR") {
      return std::nullopt;
    }
    const auto read = [bytes](std::size_t at) {
      std::uint32_t value = 0;
      for (std::size_t i = 0; i < 4; ++i) {
        value = (value << 8) | static_cast<unsigned char>(bytes[at + i]);
      }
      return value;
    };
    const std::uint32_t width = read(16);
    const std::uint32_t height = read(20);
    if (width == 0 || height == 0 || width > static_cast<std::uint32_t>(MAX_PAGE_SIDE) || height > static_cast<std::uint32_t>(MAX_PAGE_SIDE)) {
      return std::nullopt;
    }
    return CharacterPoint{static_cast<int>(width), static_cast<int>(height)};
  }

  // Pone el catálogo y el archivo a los problemas que se añadieron sin ellos.
  void Stamp(CharacterProblems &problems, std::size_t from, const std::string &catalog, const std::string &file) {
    for (std::size_t i = from; i < problems.size(); ++i) {
      if (problems[i].catalog.empty()) {
        problems[i].catalog = catalog;
      }
      if (problems[i].file.empty()) {
        problems[i].file = file;
      }
    }
  }

  std::optional<CharacterPoint> ReadPoint(const Json &value, int minimum, int maximum, const std::string &file, const std::string &field,
                                          CharacterProblems &problems) {
    if (!value.is_array() || value.size() != 2) {
      Report(problems, "invalid-type", "", file, field, "", "must be a pair [x, y] of integers");
      return std::nullopt;
    }
    const std::optional<int> x = ReadInt(value[0], minimum, maximum, file, field + "[0]", problems);
    const std::optional<int> y = ReadInt(value[1], minimum, maximum, file, field + "[1]", problems);
    if (!x || !y) {
      return std::nullopt;
    }
    return CharacterPoint{*x, *y};
  }

  std::optional<std::vector<std::string>> ReadPaths(const Json &object, std::string_view key, const std::string &file, CharacterProblems &problems,
                                                    bool required = true) {
    const Json *value = Field(object, key, required, file, "", problems);
    if (!value) {
      return required ? std::nullopt : std::optional(std::vector<std::string>{});
    }
    if (!value->is_array() || value->size() > MAX_ENTRIES) {
      Report(problems, "invalid-type", "", file, std::string(key), "", "must be a list of at most 1024 relative paths");
      return std::nullopt;
    }
    std::vector<std::string> paths;
    bool valid = true;
    for (std::size_t i = 0; i < value->size(); ++i) {
      const std::string field = Index(std::string(key), i);
      const Json &item = (*value)[i];
      const std::string cause = item.is_string() ? RelativePathProblem(item.get_ref<const std::string &>()) : "must be a relative path";
      if (!cause.empty()) {
        Report(problems, "invalid-path", "", file, field, item.is_string() ? item.get<std::string>() : "", cause);
        valid = false;
      } else if (Contains(paths, item.get_ref<const std::string &>())) {
        Report(problems, "duplicate-id", "", file, field, item.get<std::string>(), "the same file appears twice");
        valid = false;
      } else {
        paths.push_back(item.get<std::string>());
      }
    }
    return valid ? std::optional(std::move(paths)) : std::nullopt;
  }
} // namespace

std::string_view CharacterViewName(CharacterView view) { return VIEW_NAMES[static_cast<std::size_t>(view)]; }

std::optional<CharacterView> ParseCharacterView(std::string_view name) {
  const auto found = std::ranges::find(VIEW_NAMES, name);
  return found == VIEW_NAMES.end() ? std::nullopt : std::optional(static_cast<CharacterView>(found - VIEW_NAMES.begin()));
}

CharacterView MirrorCharacterView(CharacterView view) {
  // El espejo horizontal refleja el ángulo desde N: la vista 8 - i, salvo N (0) y S (4).
  const std::size_t index = static_cast<std::size_t>(view);
  return static_cast<CharacterView>((CHARACTER_VIEW_COUNT - index) % CHARACTER_VIEW_COUNT);
}

bool CharacterFragment2D::AppliesTo(std::string_view variant) const { return variants.empty() || Contains(variants, variant); }

const std::vector<std::size_t> *CharacterFragment2D::Frames(std::string_view action, CharacterView view) const {
  const auto found = poses.find(action);
  if (found == poses.end()) {
    return nullptr;
  }
  const std::vector<std::size_t> &frames = found->second[static_cast<std::size_t>(view)];
  return frames.empty() ? nullptr : &frames;
}

std::optional<std::size_t> CharacterRig2D::SocketIndex(std::string_view socket) const {
  const auto found = std::ranges::find(sockets, socket, &CharacterSocket2D::id);
  return found == sockets.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - sockets.begin()));
}

bool CharacterTrack2D::Admits(std::string_view action) const { return actions.empty() || Contains(actions, action); }

bool CharacterTrack2D::Draws(std::string_view layer) const { return Contains(layers, layer); }

const std::vector<std::string> *CharacterPosture2D::Order(CharacterView requested, CharacterView from) const {
  if (const auto &own = order[static_cast<std::size_t>(requested)]) {
    return &*own;
  }
  const auto &source = order[static_cast<std::size_t>(from)];
  return source ? &*source : nullptr;
}

std::optional<std::size_t> CharacterRig2D::TrackIndex(std::string_view track) const {
  const auto found = std::ranges::find(tracks, track, &CharacterTrack2D::id);
  return found == tracks.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - tracks.begin()));
}

std::optional<std::size_t> CharacterRig2D::TrackOfLayer(std::string_view layer) const {
  const auto found = std::ranges::find_if(tracks, [&](const CharacterTrack2D &track) { return track.Draws(layer); });
  return found == tracks.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - tracks.begin()));
}

const CharacterPoseFrames2D *CharacterRig2D::Pose(std::string_view action, CharacterView view) const {
  const auto found = poses.find(action);
  if (found == poses.end()) {
    return nullptr;
  }
  const CharacterPoseFrames2D &frames = found->second[static_cast<std::size_t>(view)];
  return frames.empty() ? nullptr : &frames;
}

std::vector<CharacterView> CharacterRig2D::Outputs() const {
  if (directions == 8) {
    return {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE, CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};
  }
  return {CharacterView::N, CharacterView::E, CharacterView::S, CharacterView::W};
}

const std::vector<std::string> *CharacterRig2D::Order(CharacterView requested, CharacterView from) const {
  if (const auto &own = order[static_cast<std::size_t>(requested)]) {
    return &*own;
  }
  const auto &source = order[static_cast<std::size_t>(from)];
  return source ? &*source : nullptr;
}

const std::array<double, 2> *CharacterJoint2D::Range(CharacterView view) const {
  const auto &range = limits[static_cast<std::size_t>(view)];
  return range ? &*range : nullptr;
}

std::optional<double> CharacterJointBend(CharacterPoint from, CharacterPoint joint, CharacterPoint to) {
  // El hueso que llega y el que sale; con la y hacia abajo, un producto cruzado positivo gira como las agujas del reloj.
  const long long ax = static_cast<long long>(joint.x) - from.x;
  const long long ay = static_cast<long long>(joint.y) - from.y;
  const long long bx = static_cast<long long>(to.x) - joint.x;
  const long long by = static_cast<long long>(to.y) - joint.y;
  if ((ax == 0 && ay == 0) || (bx == 0 && by == 0)) {
    return std::nullopt;
  }
  const double cross = static_cast<double>(ax * by - ay * bx);
  const double dot = static_cast<double>(ax * bx + ay * by);
  return std::atan2(cross, dot) * 180.0 / std::numbers::pi;
}

const CharacterRig2D *CharacterCatalog2D::FindRig(std::string_view id) const {
  const auto found = std::ranges::find(rigs_, id, &CharacterRig2D::id);
  return found == rigs_.end() ? nullptr : &*found;
}

const CharacterRigTemplate2D *CharacterCatalog2D::FindRigTemplate(std::string_view id) const {
  const auto found = std::ranges::find_if(rigTemplates_, [id](const CharacterRigTemplate2D &item) { return item.rig.id == id; });
  return found == rigTemplates_.end() ? nullptr : &*found;
}

const CharacterRig2D *CharacterCatalog2D::RigOf(std::string_view definition) const {
  const CharacterDefinition *found = model_->FindDefinition(definition);
  if (!found) {
    return nullptr;
  }
  const auto rig = found->representations.find("2d");
  return rig == found->representations.end() ? nullptr : FindRig(rig->second);
}

const CharacterClip2D *CharacterCatalog2D::FindClip(std::string_view id) const {
  const auto found = std::ranges::find(clips_, id, &CharacterClip2D::id);
  return found == clips_.end() ? nullptr : &*found;
}

const CharacterClip2D *CharacterCatalog2D::ClipOf(const CharacterRig2D &rig, std::string_view action) const {
  const auto found = rig.actions.find(action);
  return found == rig.actions.end() ? nullptr : FindClip(found->second);
}

const CharacterPart2D *CharacterCatalog2D::FindArt(std::string_view part) const {
  const auto found = art_.find(part);
  return found == art_.end() ? nullptr : &found->second;
}

bool CharacterCatalog2D::Covers(const CharacterRig2D &rig, const CharacterClip2D &clip, const CharacterEquipped2D &part, std::string_view action,
                                CharacterView requested, CharacterView from, bool mirror, const CharacterTrack2D *track) {
  if (!part.art || (mirror && !clip.mirror)) {
    return false;
  }
  const std::vector<std::string> *order = rig.Order(requested, from);
  if (!order) {
    return false;
  }
  // Una capa se dibuja si está en el orden de la vista o en el de alguna postura: con cualquier postura hace falta su arte.
  const auto drawn = [&](std::string_view layer) {
    return Contains(*order, layer) || std::ranges::any_of(rig.postures, [&](const CharacterPosture2D &posture) {
             const std::vector<std::string> *other = posture.Order(requested, from);
             return other && Contains(*other, layer);
           });
  };
  for (const CharacterFragment2D &fragment : part.art->fragments) {
    // Un fragmento de otra variante, de otra pista o en una capa que esta vista no dibuja no necesita arte (oclusión autorada).
    if (!fragment.AppliesTo(part.variant) || (track && !track->Draws(fragment.layer)) || !drawn(fragment.layer)) {
      continue;
    }
    if (!mirror) {
      if (!fragment.Frames(action, from)) {
        return false;
      }
    } else if (!fragment.Frames(action, requested) && !(part.art->mirror && fragment.Frames(action, from))) {
      return false; // reflejada: hace falta su propio arte de la vista pedida o el permiso de espejo de la pieza
    }
  }
  return true;
}

std::optional<CharacterViewSource> CharacterCatalog2D::ResolveView(const CharacterRig2D &rig, std::string_view action, CharacterView requested,
                                                                   std::span<const CharacterEquipped2D> equipped, const CharacterTrack2D *track) const {
  const CharacterClip2D *clip = ClipOf(rig, action);
  if (!clip) {
    return std::nullopt;
  }
  std::vector<CharacterViewSource> candidates;
  if (rig.Pose(action, requested)) {
    candidates.push_back({requested, requested, false});
  }
  for (const CharacterFallback2D &fallback : rig.fallbacks) {
    if (fallback.view == requested && (fallback.actions.empty() || Contains(fallback.actions, action)) && rig.Pose(action, fallback.from)) {
      candidates.push_back({requested, fallback.from, fallback.mirror});
    }
  }
  for (const CharacterViewSource &candidate : candidates) {
    if (std::ranges::all_of(equipped, [&](const CharacterEquipped2D &part) { return Covers(rig, *clip, part, action, requested, candidate.from, candidate.mirror, track); })) {
      return candidate;
    }
  }
  return std::nullopt;
}

// Lee un catálogo y sus importaciones; cada uno se valida entero antes de devolverlo (04 §3.2).
class CharacterCatalogLoader {
public:
  CharacterCatalogLoader(fs::path content, CharacterProblems &problems) : content_(std::move(content)), problems_(problems) {}

  std::shared_ptr<CharacterCatalog2D> Load(const CharacterCatalogReference &reference, std::vector<std::string> &chain);

private:
  fs::path content_;
  CharacterProblems &problems_;

  struct Context {
    std::string identity; // "catalogId@versión" del que se lee
    std::string folder; // carpeta del manifiesto, relativa a Content/
    std::string owner; // carpeta de sus páginas bajo Textures/: la del manifiesto sin "Characters/"
  };

  std::optional<Json> ReadJson(const std::string &relative, const Context &context);
  bool ReadPages(const Json &manifest, const std::string &file, const Context &context, CharacterCatalog2D &catalog);
  std::optional<CharacterPart2D> ReadArt(const Json &json, const CharacterPart &part, const std::string &file, const Context &context,
                                         const CharacterCatalog2D &catalog);
  std::optional<CharacterRig2D> ReadRig(const Json &json, const std::string &file, const Context &context, const CharacterCatalog2D &catalog,
                                        bool asTemplate = false);
  std::optional<CharacterRigTemplate2D> ReadRigTemplate(const Json &json, const std::string &file, const Context &context, const CharacterCatalog2D &catalog);
  void ReadTracks(const Json &json, const std::string &file, CharacterRig2D &rig); // pistas y uniones (04 §17)
  void ReadJoints(const Json &json, const std::string &file, CharacterRig2D &rig); // articulaciones con su rango, comprobadas en cada cuadro (R46)
  void CheckTemplate(const CharacterRig2D &rig, const std::string &file, const Context &context, const CharacterCatalog2D &catalog);
  void CheckUnions(const CharacterRig2D &rig, const std::string &part, const CharacterPart2D &art, const std::string &partField, const Context &context);
  std::optional<CharacterClip2D> ReadClip(const Json &json, const std::string &file);
  bool Import(const Json &manifest, const std::string &file, const Context &context, std::vector<std::string> &chain, CharacterCatalog2D &catalog,
              std::vector<CharacterPart> &parts);
  void CheckDefinitions(const Context &context, const CharacterCatalog2D &catalog);
};

std::optional<Json> CharacterCatalogLoader::ReadJson(const std::string &relative, const Context &context) {
  if (!ExistsExactly(content_, relative)) {
    Report(problems_, "missing-file", context.identity, relative, "", "", "does not exist with that exact name under Content/");
    return std::nullopt;
  }
  std::string error;
  const std::optional<std::string> bytes = ReadBytes(content_ / fs::path(std::u8string(relative.begin(), relative.end())), MAX_JSON_BYTES, error);
  if (!bytes) {
    Report(problems_, "unreadable-file", context.identity, relative, "", "", error);
    return std::nullopt;
  }
  Json json = Json::parse(*bytes, nullptr, false);
  if (json.is_discarded()) {
    Report(problems_, "invalid-json", context.identity, relative, "", "", "is not valid JSON");
    return std::nullopt;
  }
  return json;
}

bool CharacterCatalogLoader::ReadPages(const Json &manifest, const std::string &file, const Context &context, CharacterCatalog2D &catalog) {
  const std::size_t before = problems_.size();
  const Json *pages = Field(manifest, "pages", true, file, "", problems_);
  if (pages && (!pages->is_array() || pages->size() > MAX_ENTRIES)) {
    Report(problems_, "invalid-type", "", file, "pages", "", "must be a list of at most 1024 pages");
  } else if (pages) {
    for (std::size_t i = 0; i < pages->size(); ++i) {
      const Json &item = (*pages)[i];
      const std::string prefix = Index("pages", i);
      if (!item.is_object()) {
        Report(problems_, "invalid-type", "", file, prefix, "", "must be an object with pageId, texture, width, height and sha256");
        continue;
      }
      RejectUnknown(item, {"pageId", "texture", "width", "height", "sha256"}, file, prefix, problems_);
      CharacterPage2D page;
      page.catalog = context.identity;
      page.id = ReadId(item, "pageId", true, false, file, prefix, problems_).value_or("");
      page.texture = ReadString(item, "texture", true, file, prefix, problems_).value_or("");
      page.sha256 = ReadString(item, "sha256", true, file, prefix, problems_).value_or("");
      const Json *width = Field(item, "width", true, file, prefix, problems_);
      const Json *height = Field(item, "height", true, file, prefix, problems_);
      page.size.x = width ? ReadInt(*width, 1, MAX_PAGE_SIDE, file, Join(prefix, "width"), problems_).value_or(0) : 0;
      page.size.y = height ? ReadInt(*height, 1, MAX_PAGE_SIDE, file, Join(prefix, "height"), problems_).value_or(0) : 0;
      if (!page.id.empty() && std::ranges::any_of(catalog.pages_, [&](const CharacterPage2D &other) { return other.catalog == page.catalog && other.id == page.id; })) {
        Report(problems_, "duplicate-id", "", file, Join(prefix, "pageId"), page.id, "two pages use the same ID");
      }
      if (!IsSha256Hex(page.sha256)) {
        Report(problems_, "invalid-hash", "", file, Join(prefix, "sha256"), page.id, "must be the SHA-256 of the file in 64 lowercase hexadecimal digits");
      }
      // La clave pertenece al catálogo: su carpeta lleva la versión, así dos revisiones nunca comparten textura (04 §3.2).
      if (const std::string cause = RelativePathProblem(page.texture); !cause.empty()) {
        Report(problems_, "invalid-path", "", file, Join(prefix, "texture"), page.texture, cause);
      } else if (!page.texture.starts_with(context.owner + "/")) {
        Report(problems_, "foreign-texture", "", file, Join(prefix, "texture"), page.texture,
               "must be inside Textures/" + context.owner + "/, the folder of this catalog and version");
      } else if (!ExistsExactly(content_ / "Textures", page.texture)) {
        Report(problems_, "missing-page", "", file, Join(prefix, "texture"), page.texture, "Textures/" + page.texture + " does not exist with that exact name");
      } else {
        std::string error;
        const fs::path path = content_ / "Textures" / fs::path(std::u8string(page.texture.begin(), page.texture.end()));
        const std::optional<std::string> bytes = ReadBytes(path, MAX_PAGE_BYTES, error);
        const std::optional<CharacterPoint> size = bytes ? PngSize(*bytes) : std::nullopt;
        if (!bytes) {
          Report(problems_, "missing-page", "", file, Join(prefix, "texture"), page.texture, "Textures/" + page.texture + " " + error);
        } else if (!size) {
          Report(problems_, "invalid-page", "", file, Join(prefix, "texture"), page.texture, "is not a PNG image of at most 8192x8192");
        } else {
          if (*size != page.size) {
            Report(problems_, "page-size-mismatch", "", file, prefix, page.id,
                   "declares " + std::to_string(page.size.x) + "x" + std::to_string(page.size.y) + " but the image is " + std::to_string(size->x) + "x" +
                       std::to_string(size->y));
          }
          if (const std::string found = Sha256Hex(*bytes); found != page.sha256) {
            Report(problems_, "page-hash-mismatch", "", file, Join(prefix, "sha256"), page.id,
                   "the file changed after publishing: its SHA-256 is " + found);
          }
        }
      }
      catalog.pages_.push_back(std::move(page));
    }
  }
  Stamp(problems_, before, context.identity, file);
  return problems_.size() == before;
}

std::optional<CharacterPart2D> CharacterCatalogLoader::ReadArt(const Json &json, const CharacterPart &part, const std::string &file,
                                                               const Context &context, const CharacterCatalog2D &catalog) {
  const std::size_t before = problems_.size();
  CharacterPart2D art;
  const Json *representations = json.contains("representations") ? &json.at("representations") : nullptr;
  if (!representations || !representations->contains("2d")) {
    return art; // sin arte 2D: la definición que la admita lo diagnostica (missing-representation)
  }
  const Json &block = representations->at("2d");
  const std::string prefix = "representations.2d";
  RejectUnknown(block, {"mirror", "hides", "regions", "fragments"}, file, prefix, problems_);
  art.mirror = ReadBool(block, "mirror", false, file, prefix, problems_).value_or(false);
  art.hides = ReadIds(block, "hides", false, false, MAX_LAYERS, file, prefix, problems_).value_or(std::vector<std::string>{});
  // Regiones con ID estable: reordenar el atlas cambia sus rectángulos, no los IDs que citan los cuadros (04 §6.3).
  std::map<std::string, std::size_t, std::less<>> regionIndex;
  if (const Json *regions = Field(block, "regions", true, file, prefix, problems_)) {
    if (!regions->is_object() || regions->size() > CHARACTER_MAX_REGIONS) {
      Report(problems_, "invalid-type", "", file, Join(prefix, "regions"), regions->is_object() ? std::to_string(regions->size()) : "",
             "must map at most " + std::to_string(CHARACTER_MAX_REGIONS) + " region IDs to their page, rect and pivot");
    } else {
      for (const auto &item : regions->items()) {
        const std::string field = Join(Join(prefix, "regions"), item.key());
        const Json &value = item.value();
        if (!CharacterIds::IsLocal(item.key()) || !value.is_object()) {
          Report(problems_, "invalid-id", "", file, field, item.key(), "must map a region ID to an object with page, rect and pivot");
          continue;
        }
        RejectUnknown(value, {"page", "rect", "pivot", "ends"}, file, field, problems_);
        const std::string page = ReadId(value, "page", true, false, file, field, problems_).value_or("");
        const auto found = std::ranges::find_if(catalog.pages_, [&](const CharacterPage2D &candidate) { return candidate.catalog == context.identity && candidate.id == page; });
        if (!page.empty() && found == catalog.pages_.end()) {
          Report(problems_, "unknown-page", "", file, Join(field, "page"), page, "names a page this catalog does not declare");
        }
        const Json *rect = Field(value, "rect", true, file, field, problems_);
        const Json *pivot = Field(value, "pivot", true, file, field, problems_);
        CharacterRegion2D region{item.key(), static_cast<std::size_t>(found - catalog.pages_.begin()), {}, {}, {}};
        if (rect && (!rect->is_array() || rect->size() != 4)) {
          Report(problems_, "invalid-type", "", file, Join(field, "rect"), "", "must be [left, top, width, height]");
        } else if (rect) {
          const auto left = ReadInt((*rect)[0], 0, MAX_PAGE_SIDE, file, Join(field, "rect") + "[0]", problems_);
          const auto top = ReadInt((*rect)[1], 0, MAX_PAGE_SIDE, file, Join(field, "rect") + "[1]", problems_);
          const auto width = ReadInt((*rect)[2], 1, MAX_PAGE_SIDE, file, Join(field, "rect") + "[2]", problems_);
          const auto height = ReadInt((*rect)[3], 1, MAX_PAGE_SIDE, file, Join(field, "rect") + "[3]", problems_);
          if (left && top && width && height) {
            region.rect = {*left, *top, *width, *height};
            if (found != catalog.pages_.end() && (*left + *width > found->size.x || *top + *height > found->size.y)) {
              Report(problems_, "region-outside-page", "", file, Join(field, "rect"), item.key(),
                     "goes outside the " + std::to_string(found->size.x) + "x" + std::to_string(found->size.y) + " page '" + page + "'");
            }
          }
        }
        if (pivot) {
          region.pivot = ReadPoint(*pivot, -MAX_COORDINATE, MAX_COORDINATE, file, Join(field, "pivot"), problems_).value_or(CharacterPoint{});
        }
        // Uniones (04 §18): el punto de la región que debe caer sobre otro socket del rig, como el extremo de un muslo en la rodilla.
        if (const Json *ends = Field(value, "ends", false, file, field, problems_)) {
          if (!ends->is_object() || ends->size() > MAX_SOCKETS) {
            Report(problems_, "invalid-type", "", file, Join(field, "ends"), "", "must map at most 64 rig sockets to the point of the region that touches them");
          } else {
            for (const auto &end : ends->items()) {
              const std::string endField = Join(Join(field, "ends"), end.key());
              if (!CharacterIds::IsLocal(end.key())) {
                Report(problems_, "invalid-id", "", file, endField, end.key(), "must name a socket of the rig");
              } else if (const auto point = ReadPoint(end.value(), -MAX_COORDINATE, MAX_COORDINATE, file, endField, problems_)) {
                region.ends.emplace_back(end.key(), *point);
              }
            }
          }
        }
        regionIndex.emplace(item.key(), art.regions.size());
        art.regions.push_back(std::move(region));
      }
    }
  }
  if (const Json *fragments = Field(block, "fragments", true, file, prefix, problems_)) {
    if (!fragments->is_array() || fragments->empty() || fragments->size() > MAX_FRAGMENTS) {
      Report(problems_, "invalid-type", "", file, Join(prefix, "fragments"), "", "must be a list of 1 to 64 fragments");
    } else {
      for (std::size_t i = 0; i < fragments->size(); ++i) {
        const Json &item = (*fragments)[i];
        const std::string field = Index(Join(prefix, "fragments"), i);
        if (!item.is_object()) {
          Report(problems_, "invalid-type", "", file, field, "", "must be an object");
          continue;
        }
        RejectUnknown(item, {"fragmentId", "layer", "socket", "channel", "variants", "poses"}, file, field, problems_);
        CharacterFragment2D fragment;
        fragment.id = ReadId(item, "fragmentId", true, false, file, field, problems_).value_or("");
        fragment.layer = ReadId(item, "layer", true, false, file, field, problems_).value_or("");
        fragment.socket = ReadId(item, "socket", true, false, file, field, problems_).value_or("");
        fragment.channel = ReadId(item, "channel", false, false, file, field, problems_).value_or("");
        fragment.variants = ReadIds(item, "variants", false, false, MAX_ENTRIES, file, field, problems_).value_or(std::vector<std::string>{});
        if (std::ranges::any_of(art.fragments, [&](const CharacterFragment2D &other) { return other.id == fragment.id; })) {
          Report(problems_, "duplicate-id", "", file, Join(field, "fragmentId"), fragment.id, "two fragments of the part use the same ID");
        }
        if (!fragment.channel.empty() && !part.HasChannel(fragment.channel)) {
          Report(problems_, "unknown-channel", "", file, Join(field, "channel"), fragment.channel, "the part has no such tintable channel");
        }
        for (const std::string &variant : fragment.variants) {
          if (!part.HasVariant(variant)) {
            Report(problems_, "unknown-variant", "", file, Join(field, "variants"), variant, "the part has no such variant");
          }
        }
        const Json *poses = Field(item, "poses", true, file, field, problems_);
        if (poses && !poses->is_object()) {
          Report(problems_, "invalid-type", "", file, Join(field, "poses"), "", "must map each action to the region of each frame by view");
        } else if (poses) {
          for (const auto &action : poses->items()) {
            const std::string actionField = Join(Join(field, "poses"), action.key());
            if (!CharacterIds::IsLocal(action.key()) || !action.value().is_object()) {
              Report(problems_, "invalid-id", "", file, actionField, action.key(), "must map an action ID to its views");
              continue;
            }
            auto &byView = fragment.poses[action.key()];
            for (const auto &view : action.value().items()) {
              const std::string viewField = Join(actionField, view.key());
              const std::optional<CharacterView> parsed = ParseCharacterView(view.key());
              if (!parsed || !view.value().is_array() || view.value().empty() || view.value().size() > static_cast<std::size_t>(MAX_FRAMES)) {
                Report(problems_, "invalid-pose", "", file, viewField, view.key(), "must map a view (N, NE, E, SE, S, SW, W or NW) to 1 to 256 region IDs");
                continue;
              }
              std::vector<std::size_t> frames;
              for (std::size_t f = 0; f < view.value().size(); ++f) {
                const Json &region = view.value()[f];
                const auto found = region.is_string() ? regionIndex.find(region.get_ref<const std::string &>()) : regionIndex.end();
                if (found == regionIndex.end()) {
                  Report(problems_, "unknown-region", "", file, Index(viewField, f), region.is_string() ? region.get<std::string>() : "",
                         "names a region this part does not declare");
                } else {
                  frames.push_back(found->second);
                }
              }
              byView[static_cast<std::size_t>(*parsed)] = std::move(frames);
            }
          }
        }
        art.fragments.push_back(std::move(fragment));
      }
    }
  }
  Stamp(problems_, before, context.identity, file);
  if (problems_.size() != before) {
    return std::nullopt;
  }
  return art;
}

std::optional<CharacterRig2D> CharacterCatalogLoader::ReadRig(const Json &json, const std::string &file, const Context &context,
                                                              const CharacterCatalog2D &catalog, bool asTemplate) {
  const std::size_t before = problems_.size();
  CharacterRig2D rig;
  if (!json.is_object()) {
    Report(problems_, "invalid-type", context.identity, file, "", "", asTemplate ? "a rig template must be a JSON object" : "a rig must be a JSON object");
    return std::nullopt;
  }
  // Una plantilla es un rig completo con su templateId y sus archivos de origen; un rig puede derivar de una, nunca una plantilla de otra.
  if (asTemplate) {
    RejectUnknown(json, {"templateId", "revision", "projection", "scale", "canvas", "root", "directions", "hysteresis", "sockets", "layers", "order", "actions", "poses",
                         "fallbacks", "tracks", "postures", "joints", "sources"},
                  file, "", problems_);
  } else {
    RejectUnknown(json, {"rigId", "revision", "projection", "scale", "canvas", "root", "directions", "hysteresis", "sockets", "layers", "order", "actions", "poses",
                         "fallbacks", "tracks", "postures", "joints", "template"},
                  file, "", problems_);
  }
  rig.id = ReadId(json, asTemplate ? "templateId" : "rigId", true, false, file, "", problems_).value_or("");
  if (!asTemplate) {
    rig.templateId = ReadId(json, "template", false, false, file, "", problems_).value_or("");
  }
  const auto number = [&](std::string_view key, int minimum, int maximum, int fallback) {
    const Json *value = Field(json, key, true, file, "", problems_);
    return value ? ReadInt(*value, minimum, maximum, file, std::string(key), problems_).value_or(fallback) : fallback;
  };
  rig.revision = number("revision", 1, 1000000, 1);
  rig.scale = number("scale", 1, 64, 1);
  rig.directions = number("directions", 4, 8, 4);
  if (rig.directions != 4 && rig.directions != 8) {
    Report(problems_, "out-of-range", "", file, "directions", std::to_string(rig.directions), "must be 4 or 8");
  }
  rig.projection = ReadString(json, "projection", true, file, "", problems_).value_or("");
  if (!rig.projection.empty() && rig.projection != "topdown" && rig.projection != "isometric" && rig.projection != "side-scroller") {
    Report(problems_, "invalid-projection", "", file, "projection", rig.projection, "must be topdown, isometric or side-scroller");
  }
  if (const Json *canvas = Field(json, "canvas", true, file, "", problems_)) {
    rig.canvas = ReadPoint(*canvas, 1, MAX_PAGE_SIDE, file, "canvas", problems_).value_or(CharacterPoint{});
  }
  if (const Json *root = Field(json, "root", true, file, "", problems_)) {
    rig.root = ReadPoint(*root, -MAX_COORDINATE, MAX_COORDINATE, file, "root", problems_).value_or(CharacterPoint{});
  }
  // La histéresis va de 0 a menos de medio paso: en el límite el selector ya no cuantiza (04 §4).
  if (const Json *hysteresis = Field(json, "hysteresis", false, file, "", problems_)) {
    const double halfStep = 180.0 / rig.directions;
    if (const auto value = ReadNumber(*hysteresis, 0, halfStep, file, "hysteresis", problems_)) {
      if (*value >= halfStep) {
        Report(problems_, "out-of-range", "", file, "hysteresis", hysteresis->dump(), "must be less than half a sector");
      }
      rig.hysteresis = static_cast<float>(*value);
    }
  }
  // Sockets: un solo padre cada uno y ningún ciclo, comprobado subiendo de cada socket a su raíz.
  if (const Json *sockets = Field(json, "sockets", true, file, "", problems_)) {
    if (!sockets->is_array() || sockets->empty() || sockets->size() > MAX_SOCKETS) {
      Report(problems_, "invalid-type", "", file, "sockets", "", "must be a list of 1 to 64 sockets");
    } else {
      for (std::size_t i = 0; i < sockets->size(); ++i) {
        const Json &item = (*sockets)[i];
        const std::string field = Index("sockets", i);
        if (!item.is_object()) {
          Report(problems_, "invalid-type", "", file, field, "", "must be an object with socketId and parent");
          continue;
        }
        RejectUnknown(item, {"socketId", "parent"}, file, field, problems_);
        CharacterSocket2D socket{ReadId(item, "socketId", true, false, file, field, problems_).value_or(""),
                                 ReadId(item, "parent", false, false, file, field, problems_).value_or("")};
        if (rig.SocketIndex(socket.id)) {
          Report(problems_, "duplicate-id", "", file, Join(field, "socketId"), socket.id, "two sockets use the same ID");
        }
        rig.sockets.push_back(std::move(socket));
      }
      for (const CharacterSocket2D &socket : rig.sockets) {
        std::set<std::string> seen{socket.id};
        for (std::string parent = socket.parent; !parent.empty();) {
          const std::optional<std::size_t> index = rig.SocketIndex(parent);
          if (!index) {
            Report(problems_, "unknown-socket", "", file, "sockets", parent, "the parent of '" + socket.id + "' does not exist");
            break;
          }
          if (!seen.insert(parent).second) {
            Report(problems_, "socket-cycle", "", file, "sockets", socket.id, "the sockets form a cycle through '" + parent + "'");
            break;
          }
          parent = rig.sockets[*index].parent;
        }
      }
    }
  }
  rig.layers = ReadIds(json, "layers", true, false, MAX_LAYERS, file, "", problems_).value_or(std::vector<std::string>{});
  // Un orden por vista, de atrás adelante, con capas del rig: el de cada vista y el de cada postura.
  const auto readOrder = [&](const Json &order, const std::string &field, std::array<std::optional<std::vector<std::string>>, CHARACTER_VIEW_COUNT> &into) {
    if (!order.is_object()) {
      Report(problems_, "invalid-type", "", file, field, "", "must map each view to its layers from back to front");
      return;
    }
    for (const auto &item : order.items()) {
      const std::optional<CharacterView> view = ParseCharacterView(item.key());
      const std::optional<std::vector<std::string>> layers = ReadIds(order, item.key(), true, false, MAX_LAYERS, file, field, problems_);
      if (!view) {
        Report(problems_, "invalid-view", "", file, Join(field, item.key()), item.key(), "is not a view (N, NE, E, SE, S, SW, W or NW)");
      } else if (layers) {
        for (const std::string &layer : *layers) {
          if (!Contains(rig.layers, layer)) {
            Report(problems_, "unknown-layer", "", file, Join(field, item.key()), layer, "is not a layer of the rig");
          }
        }
        into[static_cast<std::size_t>(*view)] = *layers;
      }
    }
  };
  if (const Json *order = Field(json, "order", true, file, "", problems_)) {
    readOrder(*order, "order", rig.order);
  }
  if (const Json *actions = Field(json, "actions", true, file, "", problems_)) {
    if (!actions->is_object() || actions->empty()) {
      Report(problems_, "invalid-type", "", file, "actions", "", "must map each action to its clip");
    } else {
      for (const auto &item : actions->items()) {
        if (!CharacterIds::IsLocal(item.key()) || !item.value().is_string() || !CharacterIds::IsLocal(item.value().get_ref<const std::string &>())) {
          Report(problems_, "invalid-id", "", file, Join("actions", item.key()), item.key(), "must map an action ID to a clip ID");
        } else if (!catalog.FindClip(item.value().get_ref<const std::string &>())) {
          Report(problems_, "unknown-clip", "", file, Join("actions", item.key()), item.value().get<std::string>(), "names a clip this catalog does not have");
        } else {
          rig.actions.emplace(item.key(), item.value().get<std::string>());
        }
      }
    }
  }
  // Poses: el mismo número de cuadros que su clip en todas las vistas de una acción, y todos los sockets en cada cuadro.
  if (const Json *poses = Field(json, "poses", true, file, "", problems_)) {
    if (!poses->is_object()) {
      Report(problems_, "invalid-type", "", file, "poses", "", "must map each action to its views");
    } else {
      for (const auto &action : poses->items()) {
        const std::string actionField = Join("poses", action.key());
        const CharacterClip2D *clip = rig.actions.contains(action.key()) ? catalog.FindClip(rig.actions.at(action.key())) : nullptr;
        if (!clip || !action.value().is_object()) {
          Report(problems_, "unknown-action", "", file, actionField, action.key(), "has no clip in the rig's actions");
          continue;
        }
        auto &byView = rig.poses[action.key()];
        for (const auto &view : action.value().items()) {
          const std::string viewField = Join(actionField, view.key());
          const std::optional<CharacterView> parsed = ParseCharacterView(view.key());
          if (!parsed || !view.value().is_array()) {
            Report(problems_, "invalid-pose", "", file, viewField, view.key(), "must map a view to the sockets of each frame");
            continue;
          }
          if (view.value().size() != static_cast<std::size_t>(clip->frames)) {
            Report(problems_, "frame-count-mismatch", "", file, viewField, action.key(),
                   "has " + std::to_string(view.value().size()) + " frames and the clip '" + clip->id + "' has " + std::to_string(clip->frames));
            continue;
          }
          if (!rig.order[static_cast<std::size_t>(*parsed)]) {
            Report(problems_, "missing-order", "", file, Join("order", view.key()), view.key(), "an authored view needs its layer order");
          }
          CharacterPoseFrames2D frames;
          for (std::size_t f = 0; f < view.value().size(); ++f) {
            const Json &frame = view.value()[f];
            const std::string frameField = Index(viewField, f);
            std::vector<CharacterPoint> points(rig.sockets.size());
            std::vector<bool> given(rig.sockets.size(), false);
            if (!frame.is_object()) {
              Report(problems_, "invalid-type", "", file, frameField, "", "must map each socket to its [x, y]");
              continue;
            }
            for (const auto &socket : frame.items()) {
              const std::optional<std::size_t> index = rig.SocketIndex(socket.key());
              if (!index) {
                Report(problems_, "unknown-socket", "", file, Join(frameField, socket.key()), socket.key(), "is not a socket of the rig");
              } else if (const auto point = ReadPoint(socket.value(), -MAX_COORDINATE, MAX_COORDINATE, file, Join(frameField, socket.key()), problems_)) {
                points[*index] = *point;
                given[*index] = true;
              }
            }
            for (std::size_t s = 0; s < rig.sockets.size(); ++s) {
              if (!given[s]) {
                Report(problems_, "missing-socket", "", file, frameField, rig.sockets[s].id,
                       "the pose of '" + action.key() + "' in view " + view.key() + ", frame " + std::to_string(f) + ", does not place this socket");
              }
            }
            frames.push_back(std::move(points));
          }
          byView[static_cast<std::size_t>(*parsed)] = std::move(frames);
        }
      }
    }
  }
  if (const Json *fallbacks = Field(json, "fallbacks", false, file, "", problems_)) {
    if (!fallbacks->is_array()) {
      Report(problems_, "invalid-type", "", file, "fallbacks", "", "must be a list of alternatives");
    } else {
      for (std::size_t i = 0; i < fallbacks->size(); ++i) {
        const Json &item = (*fallbacks)[i];
        const std::string field = Index("fallbacks", i);
        if (!item.is_object()) {
          Report(problems_, "invalid-type", "", file, field, "", "must be an object with view, from and operation");
          continue;
        }
        RejectUnknown(item, {"view", "from", "operation", "actions"}, file, field, problems_);
        const std::optional<CharacterView> view = ParseCharacterView(ReadString(item, "view", true, file, field, problems_).value_or(""));
        const std::optional<CharacterView> from = ParseCharacterView(ReadString(item, "from", true, file, field, problems_).value_or(""));
        const std::string operation = ReadString(item, "operation", true, file, field, problems_).value_or("");
        CharacterFallback2D fallback;
        fallback.actions = ReadIds(item, "actions", false, false, MAX_ENTRIES, file, field, problems_).value_or(std::vector<std::string>{});
        if (!view || !from || *view == *from) {
          Report(problems_, "invalid-fallback", "", file, field, "", "needs two different views (N, NE, E, SE, S, SW, W or NW)");
          continue;
        }
        if (operation != "use" && operation != "mirror") {
          Report(problems_, "invalid-fallback", "", file, Join(field, "operation"), operation, "must be use or mirror");
          continue;
        }
        // El espejo horizontal solo cambia E y W, NE y NW, SE y SW: el resto de parejas no se refleja.
        if (operation == "mirror" && MirrorCharacterView(*from) != *view) {
          Report(problems_, "invalid-fallback", "", file, field, std::string(CharacterViewName(*view)),
                 "a mirror turns " + std::string(CharacterViewName(*from)) + " into " + std::string(CharacterViewName(MirrorCharacterView(*from))) + ", not into " +
                     std::string(CharacterViewName(*view)));
          continue;
        }
        fallback.view = *view;
        fallback.from = *from;
        fallback.mirror = operation == "mirror";
        for (const std::string &action : fallback.actions) {
          if (!rig.actions.contains(action)) {
            Report(problems_, "unknown-action", "", file, Join(field, "actions"), action, "is not an action of the rig");
          }
        }
        rig.fallbacks.push_back(std::move(fallback));
      }
    }
  }
  ReadTracks(json, file, rig);
  if (const Json *postures = Field(json, "postures", false, file, "", problems_)) {
    if (!postures->is_array() || postures->size() > MAX_POSTURES) {
      Report(problems_, "invalid-type", "", file, "postures", "", "must be a list of at most 64 postures");
    } else {
      for (std::size_t i = 0; i < postures->size(); ++i) {
        const Json &item = (*postures)[i];
        const std::string field = Index("postures", i);
        if (!item.is_object()) {
          Report(problems_, "invalid-type", "", file, field, "", "must be an object with track, actions and order");
          continue;
        }
        RejectUnknown(item, {"track", "actions", "order"}, file, field, problems_);
        CharacterPosture2D posture;
        // Sin pista, decide la principal: también un rig sin pistas puede cambiar su orden con la acción.
        posture.track = ReadId(item, "track", false, false, file, field, problems_).value_or("");
        posture.actions = ReadIds(item, "actions", true, false, MAX_ENTRIES, file, field, problems_).value_or(std::vector<std::string>{});
        const std::optional<std::size_t> owner = posture.track.empty() ? std::optional<std::size_t>(0) : rig.TrackIndex(posture.track);
        if (!owner) {
          Report(problems_, "unknown-track", "", file, Join(field, "track"), posture.track, "is not a track of the rig");
        }
        if (posture.actions.empty() && item.contains("actions")) {
          Report(problems_, "invalid-type", "", file, Join(field, "actions"), "", "must list the actions that use this order");
        }
        for (const std::string &action : posture.actions) {
          if (!rig.actions.contains(action)) {
            Report(problems_, "unknown-action", "", file, Join(field, "actions"), action, "is not an action of the rig");
          } else if (owner && *owner < rig.tracks.size() && !rig.tracks[*owner].Admits(action)) {
            Report(problems_, "unknown-action", "", file, Join(field, "actions"), action, "the track '" + rig.tracks[*owner].id + "' does not play this action");
          }
        }
        if (const Json *order = Field(item, "order", true, file, field, problems_)) {
          readOrder(*order, Join(field, "order"), posture.order);
          if (order->is_object() && order->empty()) {
            Report(problems_, "invalid-type", "", file, Join(field, "order"), "", "must map at least one view to its layers");
          }
        }
        rig.postures.push_back(std::move(posture));
      }
    }
  }
  ReadJoints(json, file, rig);
  Stamp(problems_, before, context.identity, file);
  if (problems_.size() != before) {
    return std::nullopt;
  }
  return rig;
}

std::optional<CharacterRigTemplate2D> CharacterCatalogLoader::ReadRigTemplate(const Json &json, const std::string &file, const Context &context,
                                                                              const CharacterCatalog2D &catalog) {
  const std::size_t before = problems_.size();
  std::optional<CharacterRig2D> rig = ReadRig(json, file, context, catalog, true);
  CharacterRigTemplate2D result;
  // Los archivos de los que sale, con su huella: una plantilla de los paquetes base dice de qué cuadros salió (R37).
  if (const Json *sources = json.is_object() ? Field(json, "sources", false, file, "", problems_) : nullptr) {
    if (!sources->is_array() || sources->size() > MAX_ENTRIES) {
      Report(problems_, "invalid-type", "", file, "sources", "", "must be a list of at most 1024 files with path and sha256");
    } else {
      for (std::size_t i = 0; i < sources->size(); ++i) {
        const Json &item = (*sources)[i];
        const std::string field = Index("sources", i);
        if (!item.is_object()) {
          Report(problems_, "invalid-type", "", file, field, "", "must be an object with path and sha256");
          continue;
        }
        RejectUnknown(item, {"path", "sha256"}, file, field, problems_);
        CharacterSource2D source{ReadString(item, "path", true, file, field, problems_).value_or(""), ReadString(item, "sha256", true, file, field, problems_).value_or("")};
        if (item.contains("path") && (source.path.empty() || source.path.size() > MAX_SOURCE_PATH ||
                                      std::ranges::any_of(source.path, [](char c) { return static_cast<unsigned char>(c) < 32; }))) {
          Report(problems_, "invalid-path", "", file, Join(field, "path"), source.path, "must be a path of 1 to 1024 characters without control characters");
        }
        if (item.contains("sha256") && !IsSha256Hex(source.sha256)) {
          Report(problems_, "invalid-hash", "", file, Join(field, "sha256"), source.sha256, "must be the SHA-256 of the file in 64 lowercase hexadecimal digits");
        }
        result.sources.push_back(std::move(source));
      }
    }
  }
  Stamp(problems_, before, context.identity, file);
  if (!rig || problems_.size() != before) {
    return std::nullopt;
  }
  result.rig = std::move(*rig);
  return result;
}

void CharacterCatalogLoader::ReadJoints(const Json &json, const std::string &file, CharacterRig2D &rig) {
  const Json *joints = Field(json, "joints", false, file, "", problems_);
  if (!joints) {
    return;
  }
  if (!joints->is_array() || joints->size() > MAX_SOCKETS) {
    Report(problems_, "invalid-type", "", file, "joints", "", "must be a list of at most 64 joints");
    return;
  }
  for (std::size_t i = 0; i < joints->size(); ++i) {
    const Json &item = (*joints)[i];
    const std::string field = Index("joints", i);
    if (!item.is_object()) {
      Report(problems_, "invalid-type", "", file, field, "", "must be an object with socket, from, to and limits");
      continue;
    }
    RejectUnknown(item, {"socket", "from", "to", "track", "limits"}, file, field, problems_);
    CharacterJoint2D joint;
    joint.socket = ReadId(item, "socket", true, false, file, field, problems_).value_or("");
    joint.from = ReadId(item, "from", true, false, file, field, problems_).value_or("");
    joint.to = ReadId(item, "to", true, false, file, field, problems_).value_or("");
    joint.track = ReadId(item, "track", false, false, file, field, problems_).value_or("");
    // Los dos huesos están en el árbol: from es el padre de la articulación y to, uno de sus hijos.
    const std::optional<std::size_t> socket = rig.SocketIndex(joint.socket);
    const std::optional<std::size_t> from = rig.SocketIndex(joint.from);
    const std::optional<std::size_t> to = rig.SocketIndex(joint.to);
    bool bones = socket && from && to;
    const auto known = [&](const char *key, const std::string &name, const std::optional<std::size_t> &index) {
      if (!name.empty() && !index) {
        Report(problems_, "unknown-socket", "", file, Join(field, key), name, "is not a socket of the rig");
      }
    };
    known("socket", joint.socket, socket);
    known("from", joint.from, from);
    known("to", joint.to, to);
    if (socket && from && rig.sockets[*socket].parent != joint.from) {
      Report(problems_, "invalid-joint", "", file, Join(field, "from"), joint.from, "must be the parent of the joint '" + joint.socket + "'");
      bones = false;
    }
    if (socket && to && rig.sockets[*to].parent != joint.socket) {
      Report(problems_, "invalid-joint", "", file, Join(field, "to"), joint.to, "must be a child of the joint '" + joint.socket + "'");
      bones = false;
    }
    const std::optional<std::size_t> track = joint.track.empty() ? std::nullopt : rig.TrackIndex(joint.track);
    if (!joint.track.empty() && !track) {
      Report(problems_, "unknown-track", "", file, Join(field, "track"), joint.track, "is not a track of the rig");
      bones = false;
    }
    if (std::ranges::any_of(rig.joints, [&](const CharacterJoint2D &other) { return other.socket == joint.socket && other.to == joint.to; })) {
      Report(problems_, "duplicate-id", "", file, field, joint.socket, "the rig already limits the joint '" + joint.socket + "' toward '" + joint.to + "'");
    }
    // El rango de cada vista en grados, del mínimo al máximo; solo en vistas con poses dibujadas.
    if (const Json *limits = Field(item, "limits", true, file, field, problems_)) {
      if (!limits->is_object() || limits->empty()) {
        Report(problems_, "invalid-type", "", file, Join(field, "limits"), "", "must map at least one view to [minimum, maximum] in degrees");
      } else {
        for (const auto &entry : limits->items()) {
          const std::string limitField = Join(Join(field, "limits"), entry.key());
          const std::optional<CharacterView> view = ParseCharacterView(entry.key());
          if (!view) {
            Report(problems_, "invalid-view", "", file, limitField, entry.key(), "is not a view (N, NE, E, SE, S, SW, W or NW)");
            continue;
          }
          if (!entry.value().is_array() || entry.value().size() != 2) {
            Report(problems_, "invalid-type", "", file, limitField, "", "must be [minimum, maximum] in degrees");
            continue;
          }
          const std::optional<double> low = ReadNumber(entry.value()[0], -180, 180, file, limitField + "[0]", problems_);
          const std::optional<double> high = ReadNumber(entry.value()[1], -180, 180, file, limitField + "[1]", problems_);
          if (!low || !high) {
            continue;
          }
          if (*low > *high) {
            Report(problems_, "invalid-limits", "", file, limitField, entry.key(), "the minimum is greater than the maximum");
            continue;
          }
          // Una vista reflejada o sustituida sigue los límites de la vista de la que sale: un rango sin poses no limitaría nada.
          const std::size_t v = static_cast<std::size_t>(*view);
          if (std::ranges::none_of(rig.poses, [v](const auto &action) { return !action.second[v].empty(); })) {
            Report(problems_, "unused-limits", "", file, limitField, entry.key(),
                   "the rig has no authored pose in this view: a mirrored or substituted view follows the limits of the view it comes from");
            continue;
          }
          joint.limits[v] = std::array<double, 2>{*low, *high};
        }
      }
    }
    // Cada cuadro de las acciones que la comprueban, en cada vista con rango (R46).
    for (const auto &[action, views] : rig.poses) {
      if (!bones || (track && !rig.tracks[*track].Admits(action))) {
        continue;
      }
      for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
        const std::array<double, 2> *range = joint.Range(static_cast<CharacterView>(v));
        if (!range) {
          continue;
        }
        const std::string viewName(CharacterViewName(static_cast<CharacterView>(v)));
        for (std::size_t f = 0; f < views[v].size(); ++f) {
          const std::vector<CharacterPoint> &points = views[v][f];
          const std::string frameField = Index(Join(Join("poses", action), viewName), f);
          const std::string where = "in action '" + action + "', view " + viewName + ", frame " + std::to_string(f) + ", the joint '" + joint.socket + "' (" + joint.from + " -> " +
                                    joint.socket + " -> " + joint.to + ")";
          const std::optional<double> bend = CharacterJointBend(points[*from], points[*socket], points[*to]);
          if (!bend) {
            Report(problems_, "degenerate-joint", "", file, frameField, joint.socket, where + " has a bone without length, so its angle is undefined");
          } else if (*bend < (*range)[0] - LIMIT_EPSILON || *bend > (*range)[1] + LIMIT_EPSILON) {
            Report(problems_, "joint-out-of-range", "", file, frameField, joint.socket,
                   where + " bends " + Degrees(*bend) + " degrees, outside its range [" + Degrees((*range)[0]) + ", " + Degrees((*range)[1]) + "]");
          }
        }
      }
    }
    rig.joints.push_back(std::move(joint));
  }
}

void CharacterCatalogLoader::CheckTemplate(const CharacterRig2D &rig, const std::string &file, const Context &context, const CharacterCatalog2D &catalog) {
  if (rig.templateId.empty()) {
    return;
  }
  const CharacterRigTemplate2D *found = catalog.FindRigTemplate(rig.templateId);
  if (!found) {
    Report(problems_, "unknown-template", context.identity, file, "template", rig.templateId, "names a rig template this catalog does not publish");
    return;
  }
  // Compatibles (04 §12.2): la misma revisión y escala, el mismo árbol de sockets, y el mismo lienzo, raíz, proyección y direcciones.
  const CharacterRig2D &base = found->rig;
  const auto differs = [&](const std::string &field, const std::string &mine, const std::string &theirs) {
    Report(problems_, "incompatible-template", context.identity, file, field, rig.templateId,
           "the rig has " + field + " " + mine + " and its template '" + base.id + "' has " + theirs + ": a derived rig keeps the revision, scale, sockets, canvas, root, projection and directions of its template");
  };
  if (rig.revision != base.revision) {
    differs("revision", std::to_string(rig.revision), std::to_string(base.revision));
  }
  if (rig.scale != base.scale) {
    differs("scale", std::to_string(rig.scale), std::to_string(base.scale));
  }
  if (rig.projection != base.projection) {
    differs("projection", rig.projection, base.projection);
  }
  if (rig.directions != base.directions) {
    differs("directions", std::to_string(rig.directions), std::to_string(base.directions));
  }
  if (rig.canvas != base.canvas) {
    differs("canvas", PointText(rig.canvas), PointText(base.canvas));
  }
  if (rig.root != base.root) {
    differs("root", PointText(rig.root), PointText(base.root));
  }
  for (const CharacterSocket2D &socket : rig.sockets) {
    const std::optional<std::size_t> other = base.SocketIndex(socket.id);
    if (!other) {
      Report(problems_, "incompatible-template", context.identity, file, "sockets", socket.id,
             "the socket '" + socket.id + "' is not in the template '" + base.id + "': a derived rig keeps the socket tree of its template");
    } else if (base.sockets[*other].parent != socket.parent) {
      Report(problems_, "incompatible-template", context.identity, file, "sockets", socket.id,
             "the parent of '" + socket.id + "' is '" + socket.parent + "' here and '" + base.sockets[*other].parent + "' in the template '" + base.id + "'");
    }
  }
  for (const CharacterSocket2D &socket : base.sockets) {
    if (!rig.SocketIndex(socket.id)) {
      Report(problems_, "incompatible-template", context.identity, file, "sockets", socket.id,
             "the template '" + base.id + "' has the socket '" + socket.id + "' and the derived rig does not");
    }
  }
}

void CharacterCatalogLoader::ReadTracks(const Json &json, const std::string &file, CharacterRig2D &rig) {
  const Json *tracks = Field(json, "tracks", false, file, "", problems_);
  // Sin pistas, una sola con todas las capas y sin unión: así se comportan los rigs de 5A.
  if (!tracks) {
    rig.tracks.push_back(CharacterTrack2D{"", rig.layers, {}, "", ""});
    return;
  }
  if (!tracks->is_array() || tracks->empty() || tracks->size() > CHARACTER_MAX_TRACKS) {
    Report(problems_, "invalid-type", "", file, "tracks", "", "must be a list of 1 to " + std::to_string(CHARACTER_MAX_TRACKS) + " tracks");
    return;
  }
  for (std::size_t i = 0; i < tracks->size(); ++i) {
    const Json &item = (*tracks)[i];
    const std::string field = Index("tracks", i);
    if (!item.is_object()) {
      Report(problems_, "invalid-type", "", file, field, "", "must be an object with trackId and layers");
      continue;
    }
    RejectUnknown(item, {"trackId", "layers", "actions", "anchor"}, file, field, problems_);
    CharacterTrack2D track;
    track.id = ReadId(item, "trackId", true, false, file, field, problems_).value_or("");
    track.layers = ReadIds(item, "layers", true, false, MAX_LAYERS, file, field, problems_).value_or(std::vector<std::string>{});
    track.actions = ReadIds(item, "actions", false, false, MAX_ENTRIES, file, field, problems_).value_or(std::vector<std::string>{});
    if (!track.id.empty() && rig.TrackIndex(track.id)) {
      Report(problems_, "duplicate-id", "", file, Join(field, "trackId"), track.id, "two tracks use the same ID");
    }
    if (track.layers.empty() && item.contains("layers")) {
      Report(problems_, "invalid-type", "", file, Join(field, "layers"), "", "must list at least one layer");
    }
    for (const std::string &layer : track.layers) {
      if (!Contains(rig.layers, layer)) {
        Report(problems_, "unknown-layer", "", file, Join(field, "layers"), layer, "is not a layer of the rig");
      } else if (const std::optional<std::size_t> owner = rig.TrackOfLayer(layer)) {
        Report(problems_, "layer-in-two-tracks", "", file, Join(field, "layers"), layer, "is already drawn by the track '" + rig.tracks[*owner].id + "'");
      }
    }
    for (const std::string &action : track.actions) {
      if (!rig.actions.contains(action)) {
        Report(problems_, "unknown-action", "", file, Join(field, "actions"), action, "is not an action of the rig");
      }
    }
    if (const Json *anchor = Field(item, "anchor", false, file, field, problems_)) {
      const std::string anchorField = Join(field, "anchor");
      if (!anchor->is_object()) {
        Report(problems_, "invalid-type", "", file, anchorField, "", "must be an object with track and socket");
      } else {
        RejectUnknown(*anchor, {"track", "socket"}, file, anchorField, problems_);
        track.anchorTrack = ReadId(*anchor, "track", true, false, file, anchorField, problems_).value_or("");
        track.anchorSocket = ReadId(*anchor, "socket", true, false, file, anchorField, problems_).value_or("");
        if (!track.anchorSocket.empty() && !rig.SocketIndex(track.anchorSocket)) {
          Report(problems_, "unknown-socket", "", file, Join(anchorField, "socket"), track.anchorSocket, "is not a socket of the rig");
        }
      }
    }
    rig.tracks.push_back(std::move(track));
  }
  // Cada capa la dibuja una pista: una capa sin pista no se vería nunca.
  for (const std::string &layer : rig.layers) {
    if (!rig.TrackOfLayer(layer)) {
      Report(problems_, "layer-without-track", "", file, "tracks", layer, "no track draws this layer of the rig");
    }
  }
  // Uniones: a una pista que existe, nunca desde la primera, que pone al actor en sus pies, y sin ciclos.
  for (std::size_t i = 0; i < rig.tracks.size(); ++i) {
    const CharacterTrack2D &track = rig.tracks[i];
    const std::string field = Join(Index("tracks", i), "anchor");
    if (track.anchorTrack.empty()) {
      continue;
    }
    if (i == 0) {
      Report(problems_, "anchored-main-track", "", file, field, track.id, "the first track places the actor at its feet: it cannot be anchored to another");
      continue;
    }
    if (!rig.TrackIndex(track.anchorTrack)) {
      Report(problems_, "unknown-track", "", file, Join(field, "track"), track.anchorTrack, "is not a track of the rig");
      continue;
    }
    std::set<std::string> seen{track.id};
    for (std::string next = track.anchorTrack; !next.empty();) {
      if (!seen.insert(next).second) {
        Report(problems_, "anchor-cycle", "", file, field, track.id, "the anchors form a cycle through '" + next + "'");
        break;
      }
      const std::optional<std::size_t> index = rig.TrackIndex(next);
      next = index ? rig.tracks[*index].anchorTrack : std::string();
    }
  }
}

std::optional<CharacterClip2D> CharacterCatalogLoader::ReadClip(const Json &json, const std::string &file) {
  const std::size_t before = problems_.size();
  if (!json.is_object()) {
    Report(problems_, "invalid-type", "", file, "", "", "a clip must be a JSON object");
    return std::nullopt;
  }
  RejectUnknown(json, {"clipId", "frames", "fps", "mode", "mirror", "entryMarks", "marks"}, file, "", problems_);
  CharacterClip2D clip;
  clip.id = ReadId(json, "clipId", true, false, file, "", problems_).value_or("");
  if (const Json *frames = Field(json, "frames", true, file, "", problems_)) {
    clip.frames = ReadInt(*frames, 1, MAX_FRAMES, file, "frames", problems_).value_or(1);
  }
  if (const Json *fps = Field(json, "fps", true, file, "", problems_)) {
    const std::optional<double> value = ReadNumber(*fps, 0, MAX_FPS, file, "fps", problems_);
    if (value && *value <= 0) {
      Report(problems_, "out-of-range", "", file, "fps", fps->dump(), "must be greater than 0");
    }
    clip.fps = static_cast<float>(value.value_or(1));
  }
  const std::string mode = ReadString(json, "mode", true, file, "", problems_).value_or("loop");
  if (mode != "loop" && mode != "once") {
    Report(problems_, "invalid-mode", "", file, "mode", mode, "must be loop or once");
  }
  clip.loop = mode != "once";
  clip.mirror = ReadBool(json, "mirror", false, file, "", problems_).value_or(true);
  clip.entryMarks = ReadIds(json, "entryMarks", false, false, MAX_ENTRIES, file, "", problems_).value_or(std::vector<std::string>{});
  if (const Json *marks = Field(json, "marks", false, file, "", problems_)) {
    if (!marks->is_array()) {
      Report(problems_, "invalid-type", "", file, "marks", "", "must be a list of {frame, markId}");
    } else {
      for (std::size_t i = 0; i < marks->size(); ++i) {
        const Json &item = (*marks)[i];
        const std::string field = Index("marks", i);
        if (!item.is_object()) {
          Report(problems_, "invalid-type", "", file, field, "", "must be an object with frame and markId");
          continue;
        }
        RejectUnknown(item, {"frame", "markId"}, file, field, problems_);
        const Json *frame = Field(item, "frame", true, file, field, problems_);
        const std::optional<int> index = frame ? ReadInt(*frame, 0, clip.frames - 1, file, Join(field, "frame"), problems_) : std::nullopt;
        const std::optional<std::string> id = ReadId(item, "markId", true, false, file, field, problems_);
        if (index && id) {
          clip.marks.push_back({*index, *id});
        }
      }
    }
  }
  if (problems_.size() != before) {
    return std::nullopt;
  }
  return clip;
}

bool CharacterCatalogLoader::Import(const Json &manifest, const std::string &file, const Context &context, std::vector<std::string> &chain,
                                    CharacterCatalog2D &catalog, std::vector<CharacterPart> &parts) {
  const std::size_t before = problems_.size();
  const Json *imports = Field(manifest, "imports", true, file, "", problems_);
  if (imports && (!imports->is_array() || imports->size() > MAX_ENTRIES)) {
    Report(problems_, "invalid-type", context.identity, file, "imports", "", "must be a list of imports");
    return false;
  }
  if (!imports) {
    return false;
  }
  std::set<std::string> aliases;
  std::set<std::string> identities;
  for (std::size_t i = 0; i < imports->size(); ++i) {
    const Json &item = (*imports)[i];
    const std::string prefix = Index("imports", i);
    const std::size_t start = problems_.size();
    if (!item.is_object()) {
      Report(problems_, "invalid-type", "", file, prefix, "", "must be an object with alias, catalogId, catalogVersion, manifest and exports");
      continue;
    }
    RejectUnknown(item, {"alias", "catalogId", "catalogVersion", "manifest", "exports"}, file, prefix, problems_);
    const std::string alias = ReadId(item, "alias", true, false, file, prefix, problems_).value_or("");
    CharacterCatalogReference reference;
    reference.catalogId = ReadId(item, "catalogId", true, false, file, prefix, problems_).value_or("");
    reference.catalogVersion = ReadString(item, "catalogVersion", true, file, prefix, problems_).value_or("");
    reference.manifest = ReadString(item, "manifest", true, file, prefix, problems_).value_or("");
    const std::vector<std::string> exports = ReadIds(item, "exports", true, false, MAX_ENTRIES, file, prefix, problems_).value_or(std::vector<std::string>{});
    if (!CharacterIds::IsVersion(reference.catalogVersion)) {
      Report(problems_, "invalid-version", "", file, Join(prefix, "catalogVersion"), reference.catalogVersion, "must be an exact version like \"1.0.0\"");
    }
    if (!alias.empty() && !aliases.insert(alias).second) {
      Report(problems_, "duplicate-alias", "", file, Join(prefix, "alias"), alias, "two imports use the same alias");
    }
    if (!identities.insert(reference.catalogId + "@" + reference.catalogVersion).second) {
      Report(problems_, "duplicate-import", "", file, prefix, reference.catalogId, "the same catalog is imported twice");
    }
    if (exports.empty() && problems_.size() == start) {
      Report(problems_, "missing-field", "", file, Join(prefix, "exports"), alias, "must list the IDs this catalog may use from the import");
    }
    Stamp(problems_, start, context.identity, file);
    if (problems_.size() != start) {
      continue;
    }
    const std::shared_ptr<CharacterCatalog2D> imported = Load(reference, chain);
    if (!imported) {
      Report(problems_, "invalid-import", context.identity, file, prefix, reference.catalogId + "@" + reference.catalogVersion,
             "the imported catalog could not be loaded; its problems are listed above");
      continue;
    }
    // Un juego solo importa paquetes compartidos: así ningún juego depende del catálogo de otro, ni a través de un tercero.
    if (!imported->Shared()) {
      Report(problems_, "import-not-shared", context.identity, file, prefix, imported->Identity(), "only a shared package can be imported, not the catalog of a game");
      continue;
    }
    const std::size_t offset = catalog.pages_.size();
    for (const CharacterPage2D &page : imported->pages_) {
      catalog.pages_.push_back(page);
    }
    for (const std::string &id : exports) {
      const CharacterPart *part = imported->model_->FindPart(id);
      const CharacterPart2D *art = imported->FindArt(id);
      if (!part || !art) {
        Report(problems_, "unknown-export", context.identity, file, Join(prefix, "exports"), id,
               "is not a part of " + imported->Identity() + "; a package exports only its own parts");
        continue;
      }
      // Desde este catálogo, la pieza y sus exclusiones se nombran con el alias de la importación.
      CharacterPart qualified = *part;
      qualified.id = alias + ":" + id;
      for (std::string &excluded : qualified.excludes) {
        excluded = alias + ":" + excluded;
      }
      CharacterPart2D moved = *art;
      for (CharacterRegion2D &region : moved.regions) {
        region.page += offset;
      }
      catalog.art_.emplace(qualified.id, std::move(moved));
      parts.push_back(std::move(qualified));
    }
  }
  return problems_.size() == before;
}

void CharacterCatalogLoader::CheckUnions(const CharacterRig2D &rig, const std::string &part, const CharacterPart2D &art, const std::string &partField,
                                         const Context &context) {
  for (const CharacterRegion2D &region : art.regions) {
    for (const auto &[socket, point] : region.ends) {
      if (!rig.SocketIndex(socket)) {
        Report(problems_, "incompatible-rig", context.identity, "", partField + ".regions." + region.id + ".ends." + socket, socket, "the rig '" + rig.id + "' has no such socket");
      }
    }
  }
  for (const CharacterFragment2D &fragment : art.fragments) {
    const std::optional<std::size_t> own = rig.SocketIndex(fragment.socket);
    if (!own) {
      continue;
    }
    for (const auto &[action, views] : fragment.poses) {
      const auto posed = rig.poses.find(action);
      if (posed == rig.poses.end()) {
        continue;
      }
      for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
        const CharacterPoseFrames2D &frames = posed->second[v];
        if (views[v].empty() || frames.size() != views[v].size()) {
          continue;
        }
        const std::string viewName(CharacterViewName(static_cast<CharacterView>(v)));
        for (std::size_t f = 0; f < frames.size(); ++f) {
          const CharacterRegion2D &region = art.regions[views[v][f]];
          for (const auto &[socket, point] : region.ends) {
            const std::optional<std::size_t> target = rig.SocketIndex(socket);
            if (!target) {
              continue;
            }
            // Con el pivote de la región sobre su socket, el extremo cae donde lo pone el cuadro; debe tocar el otro socket.
            const int x = frames[f][*own].x + point.x - region.pivot.x;
            const int y = frames[f][*own].y + point.y - region.pivot.y;
            const int gap = std::max(std::abs(x - frames[f][*target].x), std::abs(y - frames[f][*target].y));
            if (gap > CHARACTER_UNION_TOLERANCE) {
              Report(problems_, "open-union", context.identity, "", partField + ".fragments." + fragment.id + ".poses." + action + "." + viewName + "[" + std::to_string(f) + "]",
                     part,
                     "in action '" + action + "', view " + viewName + ", frame " + std::to_string(f) + ", the region '" + region.id + "' of fragment '" + fragment.id + "' ends " +
                         std::to_string(gap) + " px from the socket '" + socket + "' of rig '" + rig.id + "' (at most " + std::to_string(CHARACTER_UNION_TOLERANCE) + ")");
            }
          }
        }
      }
    }
  }
}

void CharacterCatalogLoader::CheckDefinitions(const Context &context, const CharacterCatalog2D &catalog) {
  const CharacterModel &model = *catalog.model_;
  std::set<std::pair<std::string, std::string>> unions; // rig y pieza ya comprobados: una pieza admitida en dos definiciones se diagnostica una vez
  for (const CharacterDefinition &definition : model.Definitions()) {
    const std::string field = "definitions." + definition.id;
    const std::size_t start = problems_.size();
    model.Covers(definition.id, "2d", problems_);
    const CharacterRig2D *rig = catalog.RigOf(definition.id);
    if (definition.representations.contains("2d") && !rig) {
      Report(problems_, "unknown-rig", context.identity, "", field + ".representations.2d", definition.representations.at("2d"), "names a rig this catalog does not have");
    }
    if (!rig || problems_.size() != start) {
      continue;
    }
    // Cada pieza admitida encaja en el rig: sus capas y sus sockets existen y sus cuadros coinciden con los clips.
    std::vector<std::pair<const CharacterPart *, const CharacterPart2D *>> accepted;
    for (const CharacterSlot &slot : definition.slots) {
      for (const std::string &reference : slot.accepts) {
        const CharacterPart *part = model.FindPart(reference);
        const CharacterPart2D *art = catalog.FindArt(reference);
        if (!part || !art) {
          continue;
        }
        accepted.emplace_back(part, art);
        const std::string partField = "parts." + reference + ".representations.2d";
        for (const std::string &layer : art->hides) {
          if (!Contains(rig->layers, layer)) {
            Report(problems_, "incompatible-rig", context.identity, "", partField + ".hides", layer, "the rig '" + rig->id + "' has no such layer");
          }
        }
        for (const CharacterFragment2D &fragment : art->fragments) {
          if (!Contains(rig->layers, fragment.layer)) {
            Report(problems_, "incompatible-rig", context.identity, "", partField + ".fragments." + fragment.id + ".layer", fragment.layer,
                   "the rig '" + rig->id + "' has no such layer");
          }
          if (!rig->SocketIndex(fragment.socket)) {
            Report(problems_, "incompatible-rig", context.identity, "", partField + ".fragments." + fragment.id + ".socket", fragment.socket,
                   "the rig '" + rig->id + "' has no such socket");
          }
          for (const auto &[action, views] : fragment.poses) {
            const CharacterClip2D *clip = catalog.ClipOf(*rig, action);
            for (std::size_t v = 0; clip && v < CHARACTER_VIEW_COUNT; ++v) {
              if (!views[v].empty() && views[v].size() != static_cast<std::size_t>(clip->frames)) {
                Report(problems_, "frame-count-mismatch", context.identity, "",
                       partField + ".fragments." + fragment.id + ".poses." + action + "." + std::string(CharacterViewName(static_cast<CharacterView>(v))), action,
                       "has " + std::to_string(views[v].size()) + " frames and the clip '" + clip->id + "' of rig '" + rig->id + "' has " + std::to_string(clip->frames));
              }
            }
          }
        }
        // Uniones (04 §18): el punto de cada región que debe tocar otro socket cae a CHARACTER_UNION_TOLERANCE píxeles de él en cada cuadro.
        if (unions.emplace(rig->id, reference).second) {
          CheckUnions(*rig, reference, *art, partField, context);
        }
      }
    }
    // Prioridades de ocultación inequívocas: dos piezas que se pueden llevar juntas no se tapan la una a la otra.
    for (std::size_t a = 0; a < accepted.size(); ++a) {
      for (std::size_t b = a + 1; b < accepted.size(); ++b) {
        const auto &[first, firstArt] = accepted[a];
        const auto &[second, secondArt] = accepted[b];
        if (first->slot == second->slot || Contains(first->excludes, second->id) || Contains(second->excludes, first->id)) {
          continue;
        }
        const auto hidesSome = [](const CharacterPart2D &hider, const CharacterPart2D &hidden) {
          return std::ranges::any_of(hidden.fragments, [&](const CharacterFragment2D &fragment) { return Contains(hider.hides, fragment.layer); });
        };
        if (hidesSome(*firstArt, *secondArt) && hidesSome(*secondArt, *firstArt)) {
          Report(problems_, "ambiguous-occlusion", context.identity, "", field, first->id,
                 "'" + first->id + "' and '" + second->id + "' hide each other's layers: which one shows is undefined");
        }
      }
    }
    if (problems_.size() != start) {
      continue;
    }
    // Cobertura (04 §4): cada acción y salida del selector se resuelve con cualquier combinación; cada opción se resume en las alternativas que cubre.
    for (const auto &[action, clipId] : rig->actions) {
      const CharacterClip2D *clip = catalog.FindClip(clipId);
      for (const CharacterView requested : rig->Outputs()) {
        std::vector<CharacterViewSource> candidates;
        if (rig->Pose(action, requested)) {
          candidates.push_back({requested, requested, false});
        }
        for (const CharacterFallback2D &fallback : rig->fallbacks) {
          if (fallback.view != requested || (!fallback.actions.empty() && !Contains(fallback.actions, action))) {
            continue;
          }
          if (!rig->Pose(action, fallback.from)) {
            Report(problems_, "derived-fallback", context.identity, "", "rigs." + rig->id + ".fallbacks", std::string(CharacterViewName(requested)),
                   "the alternative for view " + std::string(CharacterViewName(requested)) + " in '" + action + "' starts from view " +
                       std::string(CharacterViewName(fallback.from)) + ", which has no authored pose: alternatives cannot chain");
            continue;
          }
          candidates.push_back({requested, fallback.from, fallback.mirror});
        }
        const std::string where = "definition '" + definition.id + "', rig '" + rig->id + "', action '" + action + "' (clip '" + clipId + "'), view " +
                                  std::string(CharacterViewName(requested));
        if (candidates.empty()) {
          Report(problems_, "missing-view", context.identity, "", field, definition.id, where + ": no authored pose and no alternative");
          continue;
        }
        if (candidates.size() > 16) {
          Report(problems_, "too-many", context.identity, "", "rigs." + rig->id + ".fallbacks", definition.id, where + ": more than 16 alternatives");
          continue;
        }
        const std::uint32_t all = (1u << candidates.size()) - 1;
        // Cada pista que hace la acción la cubre con los fragmentos de sus capas: piernas y torso se resuelven por separado (04 §17).
        for (const CharacterTrack2D &track : rig->tracks) {
          if (!track.Admits(action)) {
            continue;
          }
          const std::string at = track.id.empty() ? where : "definition '" + definition.id + "', rig '" + rig->id + "', track '" + track.id + "', action '" + action +
                                                                "' (clip '" + clipId + "'), view " + std::string(CharacterViewName(requested));
          // Estado: las alternativas que cubre todo lo elegido hasta ahora, con un ejemplo de cómo se llegó.
          std::map<std::uint32_t, std::vector<std::string>> states{{all, {}}};
          for (const CharacterSlot &slot : definition.slots) {
            std::map<std::uint32_t, std::vector<std::string>> next;
            const auto add = [&](std::uint32_t mask, const std::string &choice) {
              for (const auto &[state, example] : states) {
                if (!next.contains(state & mask)) {
                  std::vector<std::string> extended = example;
                  extended.push_back(choice);
                  next.emplace(state & mask, std::move(extended));
                }
              }
            };
            if (!slot.required) {
              add(all, slot.id + "=(empty)");
            }
            for (const std::string &reference : slot.accepts) {
              const CharacterPart *part = model.FindPart(reference);
              const CharacterPart2D *art = catalog.FindArt(reference);
              for (const std::string &variant : part ? part->variants : std::vector<std::string>{}) {
                std::uint32_t mask = 0;
                for (std::size_t c = 0; c < candidates.size(); ++c) {
                  if (CharacterCatalog2D::Covers(*rig, *clip, {art, variant}, action, requested, candidates[c].from, candidates[c].mirror, &track)) {
                    mask |= 1u << c;
                  }
                }
                add(mask, slot.id + "=" + reference + "/" + variant);
              }
            }
            states = std::move(next);
          }
          if (const auto failing = states.find(0); failing != states.end()) {
            std::string combination;
            for (const std::string &choice : failing->second) {
              combination += (combination.empty() ? "" : ", ") + choice;
            }
            Report(problems_, "missing-coverage", context.identity, "", field, definition.id,
                   at + ": the combination " + combination + " has no authored art, alternative or permitted mirror that all its parts cover");
          }
        }
      }
    }
  }
}

std::shared_ptr<CharacterCatalog2D> CharacterCatalogLoader::Load(const CharacterCatalogReference &reference, std::vector<std::string> &chain) {
  const std::size_t before = problems_.size();
  Context context;
  context.identity = reference.catalogId + "@" + reference.catalogVersion;
  const std::string &file = reference.manifest;
  // La carpeta del manifiesto es Characters/<dueño>/<versión>/: sus páginas van en Textures/<dueño>/<versión>/.
  if (const std::string cause = RelativePathProblem(file); !cause.empty() || !file.starts_with("Characters/") || !file.ends_with(".json")) {
    Report(problems_, "invalid-path", context.identity, file, "manifest", file,
           cause.empty() ? "must be a JSON file under Characters/<owner>/<version>/" : cause);
    return nullptr;
  }
  context.folder = file.substr(0, file.rfind('/'));
  context.owner = context.folder.substr(std::string("Characters/").size());
  if (context.owner.find('/') == std::string::npos || context.owner.substr(context.owner.rfind('/') + 1) != reference.catalogVersion) {
    Report(problems_, "invalid-path", context.identity, file, "manifest", file,
           "must live in Characters/<owner>/" + reference.catalogVersion + "/, the folder of its version");
    return nullptr;
  }
  if (std::ranges::find(chain, context.identity) != chain.end()) {
    std::string cycle;
    for (const std::string &link : chain) {
      cycle += link + " -> ";
    }
    Report(problems_, "import-cycle", context.identity, file, "imports", context.identity, "the imports form a cycle: " + cycle + context.identity);
    return nullptr;
  }
  if (chain.size() >= static_cast<std::size_t>(MAX_IMPORT_DEPTH)) {
    Report(problems_, "too-many", context.identity, file, "imports", context.identity, "imports are chained more than 8 levels deep");
    return nullptr;
  }
  const std::optional<Json> manifest = ReadJson(file, context);
  if (!manifest) {
    return nullptr;
  }
  if (!manifest->is_object()) {
    Report(problems_, "invalid-type", context.identity, file, "", "", "the manifest must be a JSON object");
    return nullptr;
  }
  const Json *schema = Field(*manifest, "schemaVersion", true, file, "", problems_);
  if (schema && (!schema->is_number_integer() || schema->get<long long>() != 1)) {
    Report(problems_, schema->is_number_integer() && schema->get<long long>() > 1 ? "future-schema" : "unknown-schema", context.identity, file,
           "schemaVersion", schema->dump(), "this engine reads catalog manifests of version 1");
  }
  RejectUnknown(*manifest,
                {"schemaVersion", "catalogId", "catalogVersion", "shared", "imports", "definitions", "parts", "rigs2d", "rigTemplates", "clips2d", "pages", "migrations"},
                file, "", problems_);
  // El manifiesto tiene la identidad y la versión exactas de la referencia (03 y 05 §4).
  const std::string catalogId = ReadString(*manifest, "catalogId", true, file, "", problems_).value_or("");
  const std::string catalogVersion = ReadString(*manifest, "catalogVersion", true, file, "", problems_).value_or("");
  if (catalogId != reference.catalogId || catalogVersion != reference.catalogVersion) {
    Report(problems_, "wrong-catalog", context.identity, file, "catalogId", catalogId + "@" + catalogVersion,
           "the manifest is " + catalogId + "@" + catalogVersion + ", not the requested " + context.identity);
  }
  Stamp(problems_, before, context.identity, file);
  if (problems_.size() != before) {
    return nullptr;
  }

  auto catalog = std::shared_ptr<CharacterCatalog2D>(new CharacterCatalog2D());
  catalog->reference_ = reference;
  catalog->shared_ = ReadBool(*manifest, "shared", false, file, "", problems_).value_or(false);
  ReadPages(*manifest, file, context, *catalog);

  chain.push_back(context.identity);
  std::vector<CharacterPart> parts;
  const bool imported = Import(*manifest, file, context, chain, *catalog, parts);
  chain.pop_back();
  if (!imported) {
    Stamp(problems_, before, context.identity, file);
    return nullptr;
  }

  const auto files = [&](std::string_view key, bool required = true) {
    const std::size_t start = problems_.size();
    std::vector<std::string> paths = ReadPaths(*manifest, key, file, problems_, required).value_or(std::vector<std::string>{});
    Stamp(problems_, start, context.identity, file);
    for (std::string &path : paths) {
      path = context.folder + "/" + path;
    }
    return paths;
  };
  for (const std::string &path : files("clips2d")) {
    if (const std::optional<Json> json = ReadJson(path, context)) {
      const std::size_t start = problems_.size();
      if (std::optional<CharacterClip2D> clip = ReadClip(*json, path)) {
        if (catalog->FindClip(clip->id)) {
          Report(problems_, "duplicate-id", "", path, "clipId", clip->id, "two clips use the same ID");
        } else {
          catalog->clips_.push_back(std::move(*clip));
        }
      }
      Stamp(problems_, start, context.identity, path);
    }
  }
  // Las plantillas de rig (04 §12.2) van antes que los rigs: un rig derivado se compara con la suya. La lista es opcional, como en los catálogos de 5A a 5C.
  for (const std::string &path : files("rigTemplates", false)) {
    if (const std::optional<Json> json = ReadJson(path, context)) {
      if (std::optional<CharacterRigTemplate2D> found = ReadRigTemplate(*json, path, context, *catalog)) {
        if (catalog->FindRigTemplate(found->rig.id)) {
          Report(problems_, "duplicate-id", context.identity, path, "templateId", found->rig.id, "two rig templates use the same ID");
        } else {
          catalog->rigTemplates_.push_back(std::move(*found));
        }
      }
    }
  }
  for (const std::string &path : files("rigs2d")) {
    if (const std::optional<Json> json = ReadJson(path, context)) {
      if (std::optional<CharacterRig2D> rig = ReadRig(*json, path, context, *catalog)) {
        if (catalog->FindRig(rig->id)) {
          Report(problems_, "duplicate-id", context.identity, path, "rigId", rig->id, "two rigs use the same ID");
        } else {
          CheckTemplate(*rig, path, context, *catalog);
          catalog->rigs_.push_back(std::move(*rig));
        }
      }
    }
  }
  std::vector<CharacterDefinition> definitions;
  for (const std::string &path : files("definitions")) {
    if (const std::optional<Json> json = ReadJson(path, context)) {
      const std::size_t start = problems_.size();
      if (std::optional<CharacterDefinition> definition = ReadCharacterDefinition(*json, path, problems_)) {
        definitions.push_back(std::move(*definition));
      }
      Stamp(problems_, start, context.identity, path);
    }
  }
  for (const std::string &path : files("parts")) {
    if (const std::optional<Json> json = ReadJson(path, context)) {
      const std::size_t start = problems_.size();
      std::optional<CharacterPart> part = ReadCharacterPart(*json, path, problems_);
      Stamp(problems_, start, context.identity, path);
      if (!part) {
        continue;
      }
      // Dentro de un paquete compartido, una exclusión nombra solo sus propias piezas: fuera se citan con el alias del importador.
      if (catalog->shared_) {
        for (const std::string &excluded : part->excludes) {
          if (!CharacterIds::Alias(excluded).empty()) {
            Report(problems_, "invalid-exclusion", context.identity, path, "excludes", excluded, "a shared package can only exclude its own parts");
          }
        }
      }
      if (std::optional<CharacterPart2D> art = ReadArt(*json, *part, path, context, *catalog)) {
        catalog->art_.emplace(part->id, std::move(*art));
        parts.push_back(std::move(*part));
      }
    }
  }
  for (const std::string &path : files("migrations")) {
    if (const std::optional<Json> json = ReadJson(path, context)) {
      const std::size_t start = problems_.size();
      if (std::optional<CharacterMigrationStep> step = ReadCharacterMigration(*json, path, problems_)) {
        if (step->catalogId != reference.catalogId || step->to != reference.catalogVersion) {
          Report(problems_, "invalid-migration", "", path, "to", step->catalogId + "@" + step->to,
                 "a catalog publishes the steps that lead to its own version, " + context.identity);
        } else {
          catalog->migrations_.push_back(std::move(*step));
        }
      }
      Stamp(problems_, start, context.identity, path);
    }
  }
  if (problems_.size() != before) {
    return nullptr;
  }
  // Una lista vacía vale solo si nada la necesita: una definición sin rig o un rig sin clips no llegan hasta aquí.
  std::optional<CharacterModel> model = CharacterModel::Create(reference.catalogId, reference.catalogVersion, std::move(definitions), std::move(parts), problems_);
  Stamp(problems_, before, context.identity, file);
  if (!model) {
    return nullptr;
  }
  catalog->model_ = std::move(model);
  CheckDefinitions(context, *catalog);
  Stamp(problems_, before, context.identity, file);
  if (problems_.size() != before) {
    return nullptr;
  }
  return catalog;
}

std::shared_ptr<const CharacterCatalog2D> CharacterCatalog2D::Load(const fs::path &content, const CharacterCatalogReference &reference, CharacterProblems &problems) {
  const std::size_t before = problems.size();
  if (!CharacterIds::IsLocal(reference.catalogId) || !CharacterIds::IsVersion(reference.catalogVersion)) {
    Report(problems, "invalid-reference", reference.catalogId + "@" + reference.catalogVersion, reference.manifest, "catalogId", reference.catalogId,
           "needs a catalog ID and an exact version like \"1.0.0\"");
    return nullptr;
  }
  CharacterCatalogLoader loader(content, problems);
  std::vector<std::string> chain;
  std::shared_ptr<CharacterCatalog2D> catalog = loader.Load(reference, chain);
  if (!catalog || problems.size() != before) {
    return nullptr;
  }
  return catalog;
}
