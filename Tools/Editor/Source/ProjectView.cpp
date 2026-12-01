#include "Editor/ProjectView.h"

#include "Editor/ProjectStore.h"
#include "Platform.h"
#include "ProjectGenerator/Diagnostics.h"
#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Project.h"
#include "ProjectGenerator/Publisher.h"
#include "ProjectGenerator/Templates.h"
#include "ProjectGenerator/Text.h"

#include <SFML/Audio/InputSoundFile.hpp>
#include <SFML/Graphics/Font.hpp>
#include <SFML/Graphics/Image.hpp>
#include <SFML/System/Time.hpp>

#include <algorithm>
#include <cctype>
#include <compare>
#include <fstream>
#include <map>
#include <set>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    namespace fs = std::filesystem;

    std::string Utf8(const fs::path &path) { return AeProject::Text::PathToUtf8(path); }

    std::string Lower(std::string text) {
      std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return text;
    }

    bool StartsWith(std::string_view text, std::string_view prefix) { return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0; }

    // Lo que el editor no muestra: la carpeta de compilación, el repositorio y los internos del generador (.ae-*).
    bool Skipped(const fs::path &relative) {
      const std::string first = Utf8(*relative.begin());
      if (first == "Build" || first == ".git") {
        return true;
      }
      for (const fs::path &part : relative) {
        if (StartsWith(Utf8(part), ".ae-")) {
          return true;
        }
      }
      return false;
    }

    struct ListedFile {
      std::string path; // relativa a la raíz, con '/'
      std::uintmax_t size = 0;
      long long written = 0; // última escritura, en unidades del sistema: solo sirve para comparar
      auto operator<=>(const ListedFile &) const = default;
    };

    struct Listing {
      std::vector<ListedFile> files;
      std::vector<std::string> links;
    };

    // Recorre una carpeta sin seguir enlaces ni puntos de montaje: se anotan y no se entra en ellos.
    // Cada carpeta se lee de una vez con su tipo, tamaño y fecha: el editor repite este recorrido cada dos segundos.
    void Walk(const fs::path &root, const fs::path &folder, Listing &listing) {
      for (const Platform::FolderEntry &entry : Platform::ListFolder(folder)) {
        const fs::path path = folder / entry.name;
        const fs::path relative = path.lexically_relative(root);
        if (Skipped(relative)) {
          continue;
        }
        if (entry.link) {
          listing.links.push_back(Utf8(relative));
        } else if (entry.directory) {
          Walk(root, path, listing);
        } else {
          listing.files.push_back({Utf8(relative), entry.size, entry.written});
        }
      }
    }

    // Textos entre comillas de un archivo fuente: así nombran las demos sus assets («Card.png»).
    std::set<std::string> Literals(const std::string &text) {
      std::set<std::string> found;
      for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '"') {
          continue;
        }
        std::string literal;
        std::size_t j = i + 1;
        for (; j < text.size() && text[j] != '"' && text[j] != '\n'; ++j) {
          if (text[j] == '\\' && j + 1 < text.size()) {
            literal += text[++j];
          } else {
            literal += text[j];
          }
        }
        if (j < text.size() && text[j] == '"' && !literal.empty() && literal.size() < 260) {
          found.insert(literal);
        }
        i = j;
      }
      return found;
    }

    // Qué juego es dueño de un archivo por su ruta; vacío si ninguno.
    struct Owner {
      std::string game;
      FileKind kind = FileKind::RootFile;
    };

    Owner OwnerOf(const std::string &path, const std::vector<AeProject::Descriptor> &games) {
      for (const AeProject::Descriptor &game : games) {
        const AeProject::SourcePaths sources = AeProject::PathsFor(game.id);
        if (path == AeProject::DescriptorPath(game.id)) {
          return {game.id, FileKind::Descriptor};
        }
        if (path == sources.config) {
          return {game.id, FileKind::Config};
        }
        if (path == sources.types) {
          return {game.id, FileKind::Types};
        }
        if (path == sources.header) {
          return {game.id, FileKind::Header};
        }
        if (path == sources.source) {
          return {game.id, FileKind::Source};
        }
        for (const std::string &part : game.parts) {
          const auto [header, source] = AeProject::PartPaths(game.id, part);
          if (path == header || path == source) {
            return {game.id, FileKind::Part};
          }
        }
        if (StartsWith(path, "Games/Include/" + game.id + "/") || StartsWith(path, "Games/Source/" + game.id + "/")) {
          return {game.id, FileKind::GameFile};
        }
      }
      return {};
    }

    // Juego cuya carpeta de assets contiene el archivo: Content/<Tipo>/<ID>/... (convención de 05).
    std::string FolderOwner(const std::string &contentPath, const std::vector<AeProject::Descriptor> &games) {
      const std::size_t first = contentPath.find('/');
      if (first == std::string::npos) {
        return {};
      }
      const std::size_t second = contentPath.find('/', first + 1);
      if (second == std::string::npos) {
        return {};
      }
      const std::string folder = contentPath.substr(first + 1, second - first - 1);
      for (const AeProject::Descriptor &game : games) {
        if (game.id == folder) {
          return game.id;
        }
      }
      return {};
    }

    bool IsAsset(const std::string &rootPath) { return StartsWith(rootPath, "Content/") && rootPath != "Content/Config.json"; }

    // Los archivos de código de un juego: sus cuatro fuentes y todo lo de sus carpetas.
    std::vector<std::string> GameSources(const AeProject::Descriptor &game, const Listing &listing) {
      const AeProject::SourcePaths sources = AeProject::PathsFor(game.id);
      std::vector<std::string> files = {sources.config, sources.types, sources.header, sources.source};
      for (const ListedFile &file : listing.files) {
        if (StartsWith(file.path, "Games/Include/" + game.id + "/") || StartsWith(file.path, "Games/Source/" + game.id + "/")) {
          files.push_back(file.path);
        }
      }
      return files;
    }

    // Un nombre libre en la carpeta: «x.png», «x-2.png», «x-3.png»...
    fs::path FreeName(const fs::path &folder, const fs::path &name) {
      fs::path candidate = folder / name;
      std::error_code error;
      for (int n = 2; fs::exists(candidate, error) && n < 1000; ++n) {
        candidate = folder / (name.stem().wstring() + L"-" + std::to_wstring(n) + name.extension().wstring());
      }
      return candidate;
    }

    // Ninguna carpeta entre la raíz y el destino es un enlace: así nada se escribe fuera de la raíz.
    bool InsideWithoutLinks(const fs::path &root, const fs::path &target) {
      const fs::path relative = target.lexically_relative(root);
      if (relative.empty() || Utf8(*relative.begin()) == "..") {
        return false;
      }
      fs::path walk = root;
      for (const fs::path &part : relative.parent_path()) {
        walk /= part;
        std::error_code error;
        if (fs::is_symlink(walk, error) || Platform::IsLink(walk)) {
          return false;
        }
      }
      return true;
    }

    AeProject::Options NoOptions() { return {{"AE_ENABLE_LAN", false}}; }

    std::string Describe(const AeProject::Failure &failure) {
      return failure.Problems().empty() ? std::string(failure.what()) : AeProject::Format(failure.Problems().front());
    }
  } // namespace

  AssetType AssetTypeOf(std::string_view path) {
    const std::string lower = Lower(std::string(path));
    const auto ends = [&lower](const char *suffix) { return lower.size() >= std::char_traits<char>::length(suffix) && lower.ends_with(suffix); };
    if (ends(".png") || ends(".jpg") || ends(".jpeg") || ends(".bmp") || ends(".tga") || ends(".gif")) {
      return AssetType::Texture;
    }
    if (ends(".wav") || ends(".ogg") || ends(".flac") || ends(".mp3")) {
      return lower.find("musics/") != std::string::npos || lower.find("music/") != std::string::npos ? AssetType::Music : AssetType::Sound;
    }
    if (ends(".ttf") || ends(".otf")) {
      return AssetType::Font;
    }
    if (ends(".json") || ends(".txt") || ends(".csv")) {
      return AssetType::Data;
    }
    return AssetType::Other;
  }

  std::string AssetFolder(AssetType type) {
    switch (type) {
    case AssetType::Texture:
      return "Textures";
    case AssetType::Sound:
      return "Sounds";
    case AssetType::Music:
      return "Musics";
    case AssetType::Font:
      return "Fonts";
    case AssetType::Data:
      return "Data";
    case AssetType::Other:
      break;
    }
    return "Other";
  }

  RootTree ScanRoot(const fs::path &root, const std::vector<AeProject::Descriptor> &games, const fs::path &engineContent) {
    RootTree tree;
    Listing listing;
    Walk(root, root, listing);
    std::ranges::sort(listing.files);
    std::ranges::sort(listing.links);
    tree.links = listing.links;
    std::map<std::string, std::size_t> index;
    for (const AeProject::Descriptor &game : games) {
      index[game.id] = tree.games.size();
      tree.games.push_back({game.id, game.menu.title, game.menu.visible, {}});
    }
    for (const ListedFile &file : listing.files) {
      const std::string &path = file.path;
      const std::uintmax_t size = file.size;
      tree.onDisk.push_back(path);
      bool placed = false;
      const Owner owner = OwnerOf(path, games);
      if (!owner.game.empty()) {
        tree.games[index[owner.game]].files.push_back({path, owner.kind, size});
        placed = true;
      }
      if (IsAsset(path)) {
        // Un asset es de cada juego que lo declara o que lo tiene en su carpeta; los demás, comunes de la raíz.
        const std::string inContent = path.substr(std::string("Content/").size());
        for (const AeProject::Descriptor &game : games) {
          const bool declared = std::ranges::find(game.assets, inContent) != game.assets.end();
          if (declared || FolderOwner(inContent, games) == game.id) {
            tree.games[index[game.id]].files.push_back({path, FileKind::Asset, size});
            placed = true;
          }
        }
      }
      if (!placed) {
        tree.common.push_back({path, FileKind::RootFile, size});
      }
    }
    if (!engineContent.empty()) {
      Listing engine;
      Walk(engineContent, engineContent, engine);
      for (const ListedFile &file : engine.files) {
        tree.engineBase.push_back(file.path);
      }
      std::ranges::sort(tree.engineBase);
    }
    return tree;
  }

  std::vector<AssetEntry> IndexAssets(const fs::path &root, const std::vector<AeProject::Descriptor> &games) {
    Listing listing;
    Walk(root, root, listing);
    std::ranges::sort(listing.files);
    // Lo que cada juego nombra entre comillas en sus fuentes.
    std::map<std::string, std::set<std::string>> literals;
    for (const AeProject::Descriptor &game : games) {
      for (const std::string &file : GameSources(game, listing)) {
        std::optional<std::string> bytes;
        try {
          bytes = AeProject::Files::Read(root / AeProject::Text::PathFromUtf8(file));
        } catch (const std::exception &) {
          bytes.reset();
        }
        if (bytes) {
          literals[game.id].merge(Literals(*bytes));
        }
      }
    }
    std::vector<AssetEntry> assets;
    for (const ListedFile &file : listing.files) {
      const std::string &path = file.path;
      const std::uintmax_t size = file.size;
      if (!IsAsset(path)) {
        continue;
      }
      AssetEntry asset;
      asset.path = path.substr(std::string("Content/").size());
      asset.type = AssetTypeOf(asset.path);
      asset.size = size;
      const std::string name = Utf8(AeProject::Text::PathFromUtf8(asset.path).filename());
      for (const AeProject::Descriptor &game : games) {
        if (std::ranges::find(game.assets, asset.path) != game.assets.end()) {
          asset.uses.push_back({game.id, AssetOrigin::Declared});
        } else if (FolderOwner(asset.path, games) == game.id) {
          asset.uses.push_back({game.id, AssetOrigin::Folder});
        } else if (const std::set<std::string> &named = literals[game.id];
                   named.contains(asset.path) || named.contains("Content/" + asset.path) || named.contains(name)) {
          asset.uses.push_back({game.id, AssetOrigin::Detected});
        }
      }
      assets.push_back(std::move(asset));
    }
    return assets;
  }

  AssetPreview InspectAsset(const fs::path &file, AssetType type) {
    AssetPreview preview;
    switch (type) {
    case AssetType::Texture: {
      sf::Image image;
      preview.ok = image.loadFromFile(file);
      preview.size = image.getSize();
      break;
    }
    case AssetType::Font: {
      sf::Font font;
      preview.ok = font.openFromFile(file);
      preview.family = preview.ok ? font.getInfo().family : std::string();
      break;
    }
    case AssetType::Sound:
    case AssetType::Music: {
      sf::InputSoundFile sound;
      preview.ok = sound.openFromFile(file);
      if (preview.ok) {
        preview.seconds = sound.getDuration().asSeconds();
        preview.channels = sound.getChannelCount();
        preview.sampleRate = sound.getSampleRate();
      }
      break;
    }
    case AssetType::Data:
    case AssetType::Other: {
      std::ifstream in(file, std::ios::binary);
      std::string text(4096, '\0');
      in.read(text.data(), static_cast<std::streamsize>(text.size()));
      text.resize(static_cast<std::size_t>(in.gcount()));
      preview.ok = static_cast<bool>(in) || in.eof();
      preview.text = std::move(text);
      break;
    }
    }
    if (!preview.ok) {
      preview.error = Utf8(file) + ": it could not be read";
    }
    return preview;
  }

  const AssetUse *UseBy(const AssetEntry &asset, std::string_view game) {
    const auto found = std::ranges::find_if(asset.uses, [game](const AssetUse &use) { return use.game == game; });
    return found != asset.uses.end() ? &*found : nullptr;
  }

  std::vector<const AssetEntry *> FilterAssets(const std::vector<AssetEntry> &assets, const AssetFilter &filter) {
    std::vector<const AssetEntry *> shown;
    const std::string search = Lower(filter.search);
    for (const AssetEntry &asset : assets) {
      if (filter.type && asset.type != *filter.type) {
        continue;
      }
      if (!search.empty() && Lower(asset.path).find(search) == std::string::npos) {
        continue;
      }
      if (filter.game == SHARED_ASSETS) {
        if (asset.uses.size() < 2) {
          continue;
        }
      } else if (filter.game == UNASSIGNED_ASSETS) {
        if (!asset.uses.empty()) {
          continue;
        }
      } else if (!filter.game.empty() && UseBy(asset, filter.game) == nullptr) {
        continue;
      }
      shown.push_back(&asset);
    }
    return shown;
  }

  EditResult ImportAsset(const fs::path &root, const fs::path &file, const std::string &game, std::optional<AssetType> as) {
    EditResult result;
    std::error_code error;
    if (!fs::is_regular_file(file, error)) {
      result.message = Utf8(file) + ": not a file";
      return result;
    }
    AssetType type = AssetTypeOf(Utf8(file.filename()));
    if (type == AssetType::Sound && as == AssetType::Music) {
      type = AssetType::Music; // por la extensión no se distinguen: lo decide quien importa
    }
    fs::path folder = root / "Content" / AssetFolder(type);
    if (!game.empty()) {
      folder /= AeProject::Text::PathFromUtf8(game); // la carpeta del juego: así también es suyo por la convención de 05
    }
    const fs::path target = FreeName(folder, file.filename());
    if (!InsideWithoutLinks(root, target)) {
      result.message = Utf8(target) + ": outside the project root or behind a link; nothing was copied";
      return result;
    }
    fs::create_directories(folder, error);
    if (error || !fs::copy_file(file, target, fs::copy_options::none, error) || error) {
      result.message = Utf8(target) + ": " + (error ? error.message() : std::string("could not be copied"));
      return result;
    }
    result.ok = true;
    result.asset = Utf8(target.lexically_relative(root / "Content"));
    return result;
  }

  EditResult AssignAssets(const AeProject::Catalog &catalog, const fs::path &root, const std::string &game, const std::vector<std::string> &assets) {
    EditResult result;
    try {
      // Los ya declarados se conservan; la lista queda ordenada y sin repetidos, como la escribiría el autor.
      const AeProject::PreparedEdit edit = AeProject::PrepareDescriptorEdit(catalog, root, game, [&assets, &game](std::string_view bytes) {
        std::vector<AeProject::Problem> problems;
        const auto descriptor = AeProject::ParseDescriptor(bytes, AeProject::DescriptorPath(game), problems);
        std::vector<std::string> merged = descriptor ? descriptor->assets : std::vector<std::string>();
        merged.insert(merged.end(), assets.begin(), assets.end());
        std::ranges::sort(merged);
        merged.erase(std::unique(merged.begin(), merged.end()), merged.end());
        return AeProject::SetAssetsInDescriptor(bytes, merged);
      });
      (void)AeProject::CommitDescriptorEdit(edit);
      result.ok = true;
    } catch (const AeProject::Failure &failure) {
      result.message = Describe(failure);
    } catch (const std::exception &cause) {
      result.message = cause.what();
    }
    return result;
  }

  EditResult SaveMenu(const AeProject::Catalog &catalog, const fs::path &root, const std::string &game, const AeProject::MenuEntry &menu) {
    EditResult result;
    try {
      const AeProject::PreparedEdit edit =
          AeProject::PrepareDescriptorEdit(catalog, root, game, [&menu](std::string_view bytes) { return AeProject::SetMenuInDescriptor(bytes, menu); });
      (void)AeProject::CommitDescriptorEdit(edit);
      result.ok = true;
    } catch (const AeProject::Failure &failure) {
      result.message = Describe(failure);
      result.retry = failure.Kind() == AeProject::FailureKind::Conflict;
    } catch (const std::exception &cause) {
      result.message = cause.what();
    }
    return result;
  }

  void ProjectView::Configure(const AeProject::Catalog *catalog, AeProject::Options options, fs::path engineContent) {
    catalog_ = catalog;
    options_ = options.empty() ? NoOptions() : std::move(options);
    engineContent_ = std::move(engineContent);
  }

  bool ProjectView::Open(const fs::path &root, std::string name) {
    root_ = root;
    name_ = std::move(name);
    game_.clear();
    file_.clear();
    Load();
    if (!games_.empty()) {
      game_ = games_.front().id;
    }
    return problem_.empty();
  }

  void ProjectView::Close() {
    root_.clear();
    name_.clear();
    games_.clear();
    tree_ = {};
    assets_.clear();
    trash_.clear();
    fingerprint_.clear();
    game_.clear();
    file_.clear();
    problem_.clear();
    ++revision_;
  }

  void ProjectView::Load() {
    games_.clear();
    problem_.clear();
    if (catalog_ == nullptr) {
      problem_ = "the generator catalog is not loaded";
    } else {
      std::vector<AeProject::Problem> problems;
      try {
        const AeProject::ProjectSet set = AeProject::LoadProjects(*catalog_, root_, options_, AeProject::ResolveMode::Strict, problems);
        for (const AeProject::LoadedProject &project : set.projects) {
          games_.push_back(project.descriptor);
        }
      } catch (const AeProject::Failure &failure) {
        problems.insert(problems.end(), failure.Problems().begin(), failure.Problems().end());
      }
      if (!problems.empty()) {
        problem_ = AeProject::Format(problems.front());
      }
    }
    tree_ = ScanRoot(root_, games_, engineContent_);
    assets_ = IndexAssets(root_, games_);
    trash_ = AeProject::ListTrash(root_);
    fingerprint_ = Fingerprint();
    if (!game_.empty() && Game(game_) == nullptr) {
      game_ = games_.empty() ? std::string() : games_.front().id; // el juego elegido desapareció
    }
    ++revision_;
  }

  std::string ProjectView::Fingerprint() const {
    Listing listing;
    Walk(root_, root_, listing);
    std::string print;
    for (const ListedFile &file : listing.files) {
      print += file.path + '|' + std::to_string(file.size) + '|' + std::to_string(file.written) + '\n';
    }
    for (const std::string &link : listing.links) {
      print += link + "|link\n";
    }
    return print;
  }

  bool ProjectView::RefreshIfChanged() {
    if (root_.empty() || Fingerprint() == fingerprint_) {
      return false;
    }
    Load();
    return true;
  }

  void ProjectView::Refresh() {
    requested_ = false;
    if (!root_.empty()) {
      Load();
    }
  }

  bool ProjectView::RefreshIfRequested() {
    if (!std::exchange(requested_, false) || root_.empty()) {
      return false;
    }
    Load();
    return true;
  }

  const AeProject::Descriptor *ProjectView::Game(std::string_view id) const {
    const auto found = std::ranges::find_if(games_, [id](const AeProject::Descriptor &game) { return game.id == id; });
    return found != games_.end() ? &*found : nullptr;
  }

  bool ProjectView::SelectGame(const std::string &id) {
    if (Game(id) == nullptr) {
      return false;
    }
    game_ = id;
    return true;
  }
} // namespace AeEditor
