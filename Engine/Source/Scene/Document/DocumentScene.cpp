#include "Scene/Document/DocumentScene.h"

#include "Utils/Log.h"

#include <SFML/Graphics/Sprite.hpp>

#include <algorithm>
#include <cstdint>
#include <system_error>

namespace {
  namespace fs = std::filesystem;
  using Problems = SceneDocument::Problems;

  constexpr std::size_t FAILURE_PROBLEMS = 10; // problemas que caben en la pantalla del diagnóstico
  constexpr std::size_t WRAP = 92; // caracteres por línea en esa pantalla
  constexpr unsigned TITLE_SIZE = 22;
  constexpr unsigned LINE_SIZE = 14;
  constexpr float MARGIN = 40.f;

  void Report(Problems &problems, std::string code, const std::string &file, std::string field, std::string detail) {
    problems.push_back({std::move(code), file, std::move(field), std::move(detail), false});
  }

  std::string ComponentField(std::size_t object, std::size_t component) {
    return "objects[" + std::to_string(object) + "].components[" + std::to_string(component) + "]";
  }

  std::string Lower(std::string text) {
    std::ranges::transform(text, text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return text;
  }

  // Regla de assets sobre una ruta ya confinada: cada componente existe con sus mayúsculas exactas y no es un enlace.
  std::string AssetProblem(const fs::path &folder, std::string_view relative) {
    fs::path current = folder;
    std::size_t start = 0;
    while (start < relative.size()) {
      const std::size_t end = std::min(relative.find('/', start), relative.size());
      const std::string name(relative.substr(start, end - start));
      std::optional<fs::directory_entry> exact;
      std::string similar;
      std::error_code ec;
      for (fs::directory_iterator it(current, ec), last; !ec && it != last; it.increment(ec)) {
        const std::u8string found = it->path().filename().u8string();
        const std::string text(found.begin(), found.end());
        if (text == name) {
          exact = *it;
          break;
        }
        if (Lower(text) == Lower(name)) {
          similar = text;
        }
      }
      if (!exact) {
        return similar.empty() ? "does not exist" : "differs in capitalization from '" + similar + "' (it would fail on other systems)";
      }
      if (exact->is_symlink(ec)) {
        return "goes through the link '" + name + "', which could leave Content/";
      }
      current = exact->path();
      start = end + 1;
    }
    std::error_code ec;
    return fs::is_regular_file(current, ec) ? std::string() : "is not a file";
  }

  // Corta un texto en líneas de como mucho width caracteres, por los espacios.
  std::vector<std::string> Wrap(const std::string &text, std::size_t width) {
    std::vector<std::string> lines;
    std::string line;
    std::size_t start = 0;
    while (start <= text.size()) {
      const std::size_t end = std::min(text.find(' ', start), text.size());
      const std::string word = text.substr(start, end - start);
      if (!line.empty() && line.size() + 1 + word.size() > width) {
        lines.push_back(std::move(line));
        line.clear();
      }
      line += (line.empty() ? "" : " ") + word;
      start = end + 1;
    }
    if (!line.empty()) {
      lines.push_back(std::move(line));
    }
    return lines;
  }
} // namespace

// El nivel como sf::Drawable: RenderManager dibuja con él en su destino, con la vista que la escena haya puesto.
class DocumentScene::Drawing : public sf::Drawable {
public:
  explicit Drawing(const DocumentScene &scene) : scene_(scene) {}

private:
  const DocumentScene &scene_;

  void draw(sf::RenderTarget &target, sf::RenderStates states) const override { scene_.DrawInstances(target, states); }
};

// Ligero (01): registra los avisos de instancias y no carga nada hasta Start.
DocumentScene::DocumentScene(EngineContext &context, std::string projectId, std::string firstLevel)
    : Scene(context), projectId_(std::move(projectId)), firstLevel_(std::move(firstLevel)),
      group_(static_cast<AnimationGroup>(reinterpret_cast<std::uintptr_t>(this))), world_(&context.animations, group_) {
  world_.SetHooks([this](DocumentWorld::Instance &instance) { Present(instance); },
                  [this](DocumentWorld::Instance &instance) { Release(instance); });
}

void DocumentScene::Start() {
  // Con una copia del editor se juega el nivel que se está editando, no el primero del juego.
  const std::string first = snapshot_ ? snapshot_->name : firstLevel_;
  failed_ = !LoadLevel(first);
  if (failed_) {
    ShowFailure(first);
  }
}

void DocumentScene::Update() {
  if (failed_ || !world_.Loaded()) {
    return;
  }
  world_.Update(ctx.time.GetDeltaTime(), [this] { OnLevelUpdate(); });
  // Un nivel que no se puede cargar no sustituye al que está en marcha; el diagnóstico queda en Problems y en el registro.
  if (std::optional<std::string> next = world_.TakeLevelChange()) {
    LoadLevel(*next);
  }
}

void DocumentScene::Render() const {
  if (failed_) {
    for (const sf::Text &line : failure_) {
      ctx.renderer.Draw(line);
    }
    return;
  }
  // BeginDrawing dejó la vista de diseño en su banda: la cámara se dibuja dentro de ella, sin estirarse con la superficie.
  const sf::View design = ctx.renderer.GetFitView(ctx.renderer.GetSurfaceSize());
  ctx.renderer.SetView(PlaceCamera(design));
  ctx.renderer.Draw(Drawing(*this));
  ctx.renderer.SetView(design); // lo que dibuje después el juego, como un marcador, va en coordenadas del diseño
}

// Con extend, el diseño crece por un lado y la cámara enseña más nivel por ese lado, como cualquier escena.
sf::View DocumentScene::PlaceCamera(const sf::View &design) const {
  sf::View camera = CameraView();
  camera.setViewport(design.getViewport());
  camera.setSize({camera.getSize().x * design.getSize().x / gConfig.windowSize.x, camera.getSize().y * design.getSize().y / gConfig.windowSize.y});
  return camera;
}

void DocumentScene::OnPause(bool paused) {
  ctx.animations.SetGroupPaused(group_, paused);
  if (audio_) {
    audio_->SetPaused(paused);
  }
}

void DocumentScene::OnCleanup() {
  Unload();
  failed_ = false;
  failure_.clear();
  failureText_.clear();
  problems_.clear();
}

std::string DocumentScene::LevelFile(std::string_view name) const {
  return "Content/Scenes/" + projectId_ + "/" + std::string(name) + ".json";
}

std::string DocumentScene::PrefabFile(std::string_view name) const {
  return "Content/Scenes/" + projectId_ + "/Prefabs/" + std::string(name) + ".json";
}

int DocumentScene::SpawnPrefab(std::string_view name, sf::Vector2f position, std::optional<int> parent) {
  prefabProblems_.clear();
  const std::string key(name);
  bool fresh = false;
  int id = 0;
  if (const SceneDocument *prefab = ReadPrefab(key, fresh)) {
    id = world_.SpawnPrefab(*prefab, PrefabFile(key), {position.x, position.y}, parent, prefabProblems_);
  }
  // Los errores siempre; los avisos, la primera vez en cada nivel: crear muchas instancias no llena el registro.
  for (const SceneDocument::Problem &problem : prefabProblems_) {
    if (!problem.warning) {
      LOG_ERROR("{}", SceneDocument::Describe(problem));
    } else if (fresh) {
      LOG_WARNING("{}", SceneDocument::Describe(problem));
    }
  }
  return id;
}

// Con las reglas de un nivel: el nombre, el documento, el nombre de su archivo y sus recursos; la estructura la mira el mundo al crearlo.
const SceneDocument *DocumentScene::ReadPrefab(const std::string &name, bool &fresh) {
  if (const auto found = prefabs_.find(name); found != prefabs_.end()) {
    return &found->second;
  }
  const std::string file = PrefabFile(name);
  if (!SceneDocument::IsLevelName(name)) {
    Report(prefabProblems_, "invalid-name", file, "", "'" + name + "' is not a prefab name: an ASCII letter and then letters, digits, '_' or '-'");
    return nullptr;
  }
  SceneDocument::ReadResult read = SceneDocument::Load(file, file);
  if (!read.document) {
    prefabProblems_.insert(prefabProblems_.end(), std::make_move_iterator(read.problems.begin()), std::make_move_iterator(read.problems.end()));
    return nullptr;
  }
  SceneDocument::Problems problems;
  if (read.document->name != name) {
    Report(problems, "name-mismatch", file, "name", "is '" + read.document->name + "', but the prefab was asked as '" + name + "'");
  } else {
    CheckAssets(*read.document, file, problems);
  }
  if (SceneDocument::HasErrors(problems)) {
    prefabProblems_.insert(prefabProblems_.end(), std::make_move_iterator(problems.begin()), std::make_move_iterator(problems.end()));
    return nullptr;
  }
  fresh = true; // los avisos de la validación los vuelve a dar el mundo al crearlo
  return &prefabs_.insert_or_assign(name, std::move(*read.document)).first->second;
}

void DocumentScene::ChangeLevel(std::string name) { world_.ChangeLevel(std::move(name)); }

void DocumentScene::PlaySnapshot(SceneDocument document) { snapshot_ = std::move(document); }

void DocumentScene::ClearSnapshot() { snapshot_.reset(); }

// La copia del editor pasa por las mismas comprobaciones que el archivo: una copia inválida tampoco sustituye al nivel cargado.
SceneDocument::ReadResult DocumentScene::ReadLevel(const std::string &name, const std::string &file) const {
  if (!snapshot_ || snapshot_->name != name) {
    return SceneDocument::Load(file, file);
  }
  SceneDocument::ReadResult read;
  read.version = SceneDocument::SCHEMA_VERSION;
  read.problems = snapshot_->Validate(file);
  if (SceneDocument::HasErrors(read.problems)) {
    read.status = SceneDocument::Status::Invalid;
  } else {
    read.status = SceneDocument::Status::Ok;
    read.document = *snapshot_;
  }
  LOG_INFO("{}: playing the copy from the level editor, not the file", file);
  return read;
}

bool DocumentScene::PlaySound(int id) {
  const auto found = presentation_.find(id);
  if (found == presentation_.end() || !found->second.sound || !audio_) {
    return false;
  }
  audio_->Play(*found->second.sound, true);
  return true;
}

sf::View DocumentScene::CameraView() const {
  if (const DocumentWorld::Instance *camera = world_.PrimaryCamera()) {
    const auto *data = camera->object.Find<SceneDocument::Camera>();
    return sf::View(camera->Position(), {static_cast<float>(data->size[0]), static_cast<float>(data->size[1])});
  }
  return sf::View(sf::FloatRect({0.f, 0.f}, gConfig.windowSize));
}

void DocumentScene::DrawLevel(sf::RenderTarget &target) const {
  const sf::View previous = target.getView();
  target.setView(CameraView());
  DrawInstances(target, sf::RenderStates::Default);
  target.setView(previous);
}

bool DocumentScene::LoadLevel(const std::string &name) {
  SceneDocument::Problems problems;
  const std::string file = LevelFile(name);
  if (!SceneDocument::IsLevelName(name)) {
    Report(problems, "invalid-name", file, "", "'" + name + "' is not a level name: an ASCII letter and then letters, digits, '_' or '-'");
  } else {
    SceneDocument::ReadResult read = ReadLevel(name, file);
    problems = std::move(read.problems);
    // El nombre del nivel es también el de su archivo: abrir uno por el nombre de otro sería un error silencioso.
    if (read.document && read.document->name != name) {
      Report(problems, "name-mismatch", file, "name", "is '" + read.document->name + "', but the level was opened as '" + name + "'");
    } else if (read.document) {
      SceneDocument::Problems behaviors = world_.Check(*read.document, file);
      problems.insert(problems.end(), std::make_move_iterator(behaviors.begin()), std::make_move_iterator(behaviors.end()));
      if (!SceneDocument::HasErrors(problems)) {
        CheckAssets(*read.document, file, problems);
      }
      if (!SceneDocument::HasErrors(problems)) {
        Unload();
        audio_.emplace(ctx.audio.CreateGroup());
        SceneDocument::Problems repeated; // Load vuelve a mirar los comportamientos: ya están en problems
        world_.Load(*read.document, file, repeated);
        level_ = name;
        for (const SceneDocument::Problem &problem : problems) {
          LOG_WARNING("{}", SceneDocument::Describe(problem));
        }
        problems_ = std::move(problems);
        OnLevelStart();
        return true;
      }
    }
  }
  for (const SceneDocument::Problem &problem : problems) {
    if (problem.warning) {
      LOG_WARNING("{}", SceneDocument::Describe(problem));
    } else {
      LOG_ERROR("{}", SceneDocument::Describe(problem));
    }
  }
  problems_ = std::move(problems);
  return false;
}

// Antes de sustituir el nivel: cada textura y cada sonido existe, con sus mayúsculas exactas, y se puede cargar.
void DocumentScene::CheckAssets(const SceneDocument &document, const std::string &file, SceneDocument::Problems &problems) {
  for (std::size_t i = 0; i < document.objects.size(); ++i) {
    const auto &components = document.objects[i].components;
    for (std::size_t k = 0; k < components.size(); ++k) {
      if (const auto *sprite = std::get_if<SceneDocument::Sprite>(&components[k])) {
        const std::string field = ComponentField(i, k) + ".texture";
        const std::string shown = "Content/Textures/" + sprite->texture;
        if (const std::string problem = AssetProblem("Content/Textures", sprite->texture); !problem.empty()) {
          Report(problems, "missing-asset", file, field, shown + " " + problem);
        } else if (!ctx.resources.FetchTexture(sprite->texture)) {
          Report(problems, "unreadable-asset", file, field, shown + " could not be loaded as a texture");
        }
      } else if (const auto *audio = std::get_if<SceneDocument::Audio>(&components[k])) {
        const bool music = audio->channel == SceneDocument::Channel::Music;
        const std::string field = ComponentField(i, k) + ".sound";
        const std::string folder = music ? "Content/Musics" : "Content/Sounds";
        const std::string shown = folder + "/" + audio->sound;
        if (const std::string problem = AssetProblem(folder, audio->sound); !problem.empty()) {
          Report(problems, "missing-asset", file, field, shown + " " + problem);
        } else if (music ? !ctx.resources.FetchMusic(audio->sound) : !ctx.resources.AcquireSound(audio->sound)) {
          Report(problems, "unreadable-asset", file, field, shown + " could not be opened as " + (music ? "music" : "a sound"));
        }
      }
    }
  }
}

void DocumentScene::Present(DocumentWorld::Instance &instance) {
  Presentation presentation;
  if (const auto *sprite = instance.object.Find<SceneDocument::Sprite>()) {
    presentation.texture = ctx.resources.FetchTexture(sprite->texture);
  }
  const auto *audio = instance.object.Find<SceneDocument::Audio>();
  if (audio && audio_) {
    const float volume = static_cast<float>(audio->volume);
    if (audio->channel == SceneDocument::Channel::Music) {
      if (std::optional<sf::Music> music = ctx.resources.FetchMusic(audio->sound)) {
        presentation.sound = audio_->AddMusic(std::move(*music), volume, audio->loop);
      }
    } else if (std::shared_ptr<sf::SoundBuffer> buffer = ctx.resources.AcquireSound(audio->sound)) {
      presentation.sound = audio_->AddSound(std::move(buffer), volume, audio->loop);
    }
    if (presentation.sound && audio->autoplay) {
      audio_->Play(*presentation.sound);
    }
  }
  presentation_[instance.Id()] = std::move(presentation);
}

void DocumentScene::Release(DocumentWorld::Instance &instance) {
  if (const auto found = presentation_.find(instance.Id()); found != presentation_.end()) {
    if (found->second.sound && audio_) {
      audio_->Stop(*found->second.sound);
    }
    presentation_.erase(found);
  }
}

// El mundo suelta sus instancias y animadores; al soltar el grupo de audio se van sus fuentes.
void DocumentScene::Unload() {
  world_.Clear();
  presentation_.clear();
  audio_.reset();
  level_.clear();
  prefabs_.clear(); // el nivel siguiente vuelve a leerlos: un prefab cambiado entre partidas se ve
}

void DocumentScene::ShowFailure(const std::string &name) {
  failure_.clear();
  failureText_.clear();
  float y = MARGIN;
  const auto add = [&](const std::string &text, unsigned size, sf::Color color) {
    failureText_.push_back(text);
    for (const std::string &part : Wrap(text, size > LINE_SIZE ? WRAP * LINE_SIZE / size : WRAP)) {
      sf::Text line(GetDefaultFont(), sf::String::fromUtf8(part.begin(), part.end()), size);
      line.setFillColor(color);
      line.setPosition({MARGIN, y});
      failure_.push_back(std::move(line));
      y += static_cast<float>(size) * 1.5f;
    }
    y += static_cast<float>(size) * 0.5f;
  };
  add("Level '" + name + "' of " + projectId_ + " could not be loaded", TITLE_SIZE, sf::Color(255, 190, 120));
  std::size_t shown = 0;
  for (const SceneDocument::Problem &problem : problems_) {
    if (problem.warning) {
      continue;
    }
    if (shown++ == FAILURE_PROBLEMS) {
      add("... and more in the log", LINE_SIZE, sf::Color(220, 220, 235));
      break;
    }
    add(SceneDocument::Describe(problem), LINE_SIZE, sf::Color(220, 220, 235));
  }
  add("Fix the level and press R to retry, or M to return to the menu.", LINE_SIZE + 2, sf::Color(150, 150, 225));
}

void DocumentScene::DrawInstances(sf::RenderTarget &target, sf::RenderStates states) const {
  const auto texture = [this](const DocumentWorld::Instance &instance) -> const sf::Texture * {
    const auto found = presentation_.find(instance.Id());
    return found == presentation_.end() ? nullptr : found->second.texture;
  };
  DrawWorld(world_, texture, &ctx.animations, target, states);
}

void DocumentScene::DrawWorld(const DocumentWorld &world, const TextureOf &texture, const AnimationManager *animations, sf::RenderTarget &target,
                              sf::RenderStates states) {
  for (const DocumentWorld::Instance *instance : world.DrawOrder()) {
    const auto *sprite = instance->object.Find<SceneDocument::Sprite>();
    const sf::Texture *image = sprite && sprite->visible && texture ? texture(*instance) : nullptr;
    if (!image) {
      continue;
    }
    sf::Sprite drawable(*image);
    if (const auto *animation = instance->object.Find<SceneDocument::Animation>()) {
      const SpriteAnimator *animator = animations ? animations->Get(instance->animation) : nullptr;
      const SpriteAnimationClip clip{animation->first, animation->frames, static_cast<float>(animation->fps)};
      const int frame = animator ? animator->CurrentFrame(animation->frames) : 0; // sin animador, como al crear el objeto
      drawable.setTextureRect(SpriteAnimator::FrameRect(clip, frame, animation->columns, {animation->frameSize[0], animation->frameSize[1]}));
    } else if (sprite->rect) {
      const SceneDocument::PixelRect &rect = *sprite->rect;
      drawable.setTextureRect(sf::IntRect({rect[0], rect[1]}, {rect[2], rect[3]}));
    }
    drawable.setOrigin({static_cast<float>(sprite->origin[0]), static_cast<float>(sprite->origin[1])});
    drawable.setColor(sf::Color(static_cast<std::uint8_t>(sprite->color[0]), static_cast<std::uint8_t>(sprite->color[1]),
                                static_cast<std::uint8_t>(sprite->color[2]), static_cast<std::uint8_t>(sprite->color[3])));
    sf::RenderStates local = states;
    local.transform *= instance->world;
    target.draw(drawable, local);
  }
}
