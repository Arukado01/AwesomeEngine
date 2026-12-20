#include "Editor/Levels/LevelEditor.h"

#include "Core/EngineConfig.h"
#include "Core/EngineContext.h"
#include "Editor/EditorApp.h"
#include "Editor/GameView.h"
#include "Editor/Panels/GamePanel.h"
#include "Editor/Panels/LevelPanels.h"
#include "Editor/Strings.h"
#include "ProjectGenerator/Text.h"
#include "Scene/Document/DocumentScene.h"
#include "Utils/Log.h"

#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Image.hpp>

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <system_error>
#include <utility>

namespace AeEditor::Levels {
  namespace {
    namespace fs = std::filesystem;

    constexpr double WATCH_SECONDS = 1.0; // cada cuánto se mira si el nivel cambió fuera
    constexpr int PLAY_WAIT_FRAMES = 240; // frames de espera hasta la escena del juego
    constexpr unsigned PLACEHOLDER_SIZE = 32; // lado del sustituto sin tamaño conocido
    constexpr unsigned PLACEHOLDER_MAX = 2048; // tope del lado del sustituto
    constexpr unsigned PLACEHOLDER_CELL = 8; // lado de cada casilla de su damero
    const sf::Color PLACEHOLDER_COLOR(255, 0, 255); // magenta, ninguna imagen lo usa a propósito

    bool IsLevelProject(const AeProject::Descriptor &game) {
      return game.profile.starts_with("level-2d@") || std::ranges::find(game.enable, "scene-doc") != game.enable.end();
    }

    std::string Format(const char *pattern, const std::string &a, const std::string &b = {}) {
      const int size = std::snprintf(nullptr, 0, pattern, a.c_str(), b.c_str());
      std::string text(static_cast<std::size_t>(std::max(size, 0)) + 1, '\0');
      std::snprintf(text.data(), text.size(), pattern, a.c_str(), b.c_str());
      text.resize(static_cast<std::size_t>(std::max(size, 0)));
      return text;
    }

    // Registra los avisos que no impidieron la operación.
    void LogWarnings(const FileResult &result) {
      for (const std::string &warning : result.warnings) {
        LOG_WARNING("Level editor: {}", warning);
      }
    }
  } // namespace

  LevelEditor::LevelEditor(EditorApp &app) : app_(app) {
    app_.AddCloseGuard([this] { return AllowClose(); });
  }

  // El juego ya no existe aquí, no se le pide nada.
  LevelEditor::~LevelEditor() = default;

  void LevelEditor::Update() {
    const int frame = ImGui::GetFrameCount();
    if (frame == frameCount_) {
      return;
    }
    frameCount_ = frame;
    // Al entrar en Niveles, sus paneles pasan delante dos frames.
    const bool inWorkspace = app_.CurrentWorkspace() == Workspace::Levels;
    if (inWorkspace && !inWorkspace_) {
      front_ = 2;
    }
    inWorkspace_ = inWorkspace;
    if (inWorkspace && front_ > 0) {
      --front_;
      for (const char *panel : {LEVELS_PANEL, HIERARCHY_PANEL, INSPECTOR_PANEL, LEVEL_VIEW_PANEL}) {
        app_.ShowPanel(panel);
      }
    }
    SyncRoot();
    if (playing_) {
      // Termina si el motor se para o sale del juego.
      GameView *game = app_.Game();
      const bool there = game && game->Scene() == project_;
      playReached_ = playReached_ || there;
      ++playFrames_;
      if (!game || game->Playback() == PlaybackState::Stopped || (playReached_ && !there) || (!playReached_ && playFrames_ > PLAY_WAIT_FRAMES)) {
        if (DocumentScene *scene = GameScene()) {
          scene->ClearSnapshot();
        }
        playing_ = false;
        Ended();
        Note(Strings::LEVELS_STATUS_STOPPED);
        LOG_INFO("Level editor: the game left the level; back to editing");
      }
    }
    if (session_.IsOpen() && ImGui::GetTime() - lastWatch_ >= WATCH_SECONDS) {
      lastWatch_ = ImGui::GetTime();
      changedOutside_ = session_.ChangedOutside();
    }
  }

  void LevelEditor::SyncRoot() {
    const ProjectView &view = app_.View();
    if (view.Root() != root_) {
      root_ = view.Root();
      session_.Close();
      project_.clear();
      revision_ = -1;
      frame_ = true;
    }
    if (view.Revision() != revision_) {
      revision_ = view.Revision();
      projects_.clear();
      for (const AeProject::Descriptor &game : view.Games()) {
        if (IsLevelProject(game)) {
          projects_.push_back({game.id, game.menu.title.empty() ? game.id : game.menu.title});
        }
      }
      if (std::ranges::find(projects_, project_, &LevelProject::id) == projects_.end()) {
        project_ = projects_.empty() ? std::string() : projects_.front().id;
      }
      // Reintenta las texturas que faltaban si cambió la raíz.
      std::erase_if(textures_, [](const auto &entry) { return entry.second == nullptr; });
      // Una textura retirada deja de verse también al jugar.
      for (auto &[path, texture] : textures_) {
        if (texture && !TextureAvailable(path)) {
          texture = nullptr;
          LOG_WARNING("Level editor: Content/Textures/{} is no longer in the root; the level view shows a stand-in", path);
          ForgetRunTexture(path);
        }
      }
      refresh_ = true;
    }
    if (refresh_) {
      refresh_ = false;
      const bool none = project_.empty() || root_.empty();
      levels_ = none ? std::vector<std::string>() : ListLevels(root_, project_);
      prefabs_ = none ? std::vector<std::string>() : ListPrefabs(root_, project_);
    }
  }

  void LevelEditor::RequestProject(const std::string &id) {
    if (id == project_) {
      return;
    }
    if (session_.Dirty()) {
      pending_ = Pending::SwitchProject;
      pendingTarget_ = id;
      return;
    }
    project_ = id;
    session_.Close();
    refresh_ = true;
    frame_ = true;
  }

  void LevelEditor::RequestOpen(const std::string &level) {
    if (session_.IsOpen() && session_.Project() == project_ && session_.Level() == level) {
      return;
    }
    if (session_.Dirty()) {
      pending_ = Pending::OpenLevel;
      pendingTarget_ = level;
      return;
    }
    OpenNow(level);
  }

  void LevelEditor::OpenNow(const std::string &level) {
    if (playing_) {
      Stop();
    }
    const FileResult result = session_.Open(root_, project_, level);
    session_.SetRunFolders(RunFolders());
    if (result) {
      changedOutside_ = false;
      lastWatch_ = ImGui::GetTime();
      frame_ = true;
      LOG_INFO("Level editor: opened {}", LevelName(project_, level));
      Note(Format(Strings::LEVELS_STATUS_OPENED, level));
      for (const SceneDocument::Problem &problem : result.problems) {
        LOG_WARNING("{}", SceneDocument::Describe(problem));
      }
    } else {
      Report(result);
    }
  }

  bool LevelEditor::Save(bool overwrite) {
    if (!session_.IsOpen()) {
      return false;
    }
    const FileResult result = session_.Save(overwrite);
    if (result.status == FileStatus::ChangedOutside) {
      changedOutside_ = true;
    } else if (result) {
      changedOutside_ = false;
      refresh_ = true;
    }
    Report(result);
    if (result.status == FileStatus::Ok) {
      RefreshGame();
    }
    return result.status == FileStatus::Ok || result.status == FileStatus::Unchanged;
  }

  void LevelEditor::RefreshGame() {
    // Solo con una escena de este proyecto leída del disco.
    GameView *game = app_.Game();
    const std::string project = session_.IsOpen() ? session_.Project() : project_;
    if (playing_ || !game || project.empty() || game->Scene() != project) {
      return;
    }
    game->Context().scenes.RestartCurrentScene();
    LOG_INFO("Level editor: the game view starts {} again with what was just saved", project);
  }

  void LevelEditor::Reload() {
    if (!session_.IsOpen()) {
      return;
    }
    const FileResult result = session_.Reload();
    if (result) {
      changedOutside_ = false;
      std::erase_if(textures_, [](const auto &entry) { return entry.second == nullptr; });
      LOG_INFO("Level editor: reloaded {}", LevelName(session_.Project(), session_.Level()));
      Note(Format(Strings::LEVELS_STATUS_RELOADED, session_.Level()));
    } else {
      Report(result);
    }
  }

  bool LevelEditor::CreateLevel(const std::string &name) {
    const sf::Vector2f design = DesignSize();
    const FileResult result = Levels::CreateLevel(root_, project_, name, {design.x, design.y}, RunFolders());
    if (!result) {
      Report(result);
      return false;
    }
    LogWarnings(result);
    refresh_ = true;
    LOG_INFO("Level editor: created {}", LevelName(project_, name));
    Note(Format(Strings::LEVELS_STATUS_CREATED, name));
    RequestOpen(name);
    return true;
  }

  bool LevelEditor::DuplicateLevel(const std::string &from, const std::string &to) {
    const FileResult result = Levels::DuplicateLevel(root_, project_, from, to, RunFolders());
    if (!result) {
      Report(result);
      return false;
    }
    LogWarnings(result);
    refresh_ = true;
    LOG_INFO("Level editor: duplicated {} as {}", LevelName(project_, from), LevelName(project_, to));
    Note(Format(Strings::LEVELS_STATUS_DUPLICATED, from, to));
    return true;
  }

  bool LevelEditor::RenameLevel(const std::string &from, const std::string &to) {
    const bool open = session_.IsOpen() && session_.Project() == project_ && session_.Level() == from;
    if (open && session_.Dirty()) {
      return false; // antes se guarda o se descarta
    }
    const FileResult result = Levels::RenameLevel(root_, project_, from, to, RunFolders());
    if (!result) {
      Report(result);
      return false;
    }
    LogWarnings(result);
    refresh_ = true;
    LOG_INFO("Level editor: renamed {} to {}", LevelName(project_, from), LevelName(project_, to));
    if (open) {
      OpenNow(to);
    }
    Note(Format(Strings::LEVELS_STATUS_RENAMED, from, to));
    return true;
  }

  bool LevelEditor::DeleteLevel(const std::string &name) {
    const FileResult result = Levels::DeleteLevel(root_, project_, name, RunFolders());
    if (!result) {
      Report(result);
      return false;
    }
    LogWarnings(result);
    if (session_.IsOpen() && session_.Project() == project_ && session_.Level() == name) {
      if (playing_) {
        Stop();
      }
      session_.Close(); // pedido por el usuario, va a la papelera guardado
    }
    refresh_ = true;
    LOG_INFO("Level editor: {}", result.message);
    Note(Format(Strings::LEVELS_STATUS_TRASHED, name));
    return true;
  }

  sf::Vector2f LevelEditor::DesignSize() const { return gConfig.windowSize; }

  void LevelEditor::Answer(bool save, bool discard) {
    if (pending_ == Pending::None) {
      return;
    }
    if (!save && !discard) {
      if (pending_ == Pending::CloseEditor) {
        app_.CancelClose();
      }
      pending_ = Pending::None;
      return;
    }
    if (save && !Save()) {
      // Sin guardar no se pierde nada y la pregunta se retira.
      if (pending_ == Pending::CloseEditor) {
        app_.CancelClose();
      }
      pending_ = Pending::None;
      return;
    }
    Proceed();
  }

  void LevelEditor::Proceed() {
    const Pending pending = std::exchange(pending_, Pending::None);
    switch (pending) {
    case Pending::OpenLevel:
      OpenNow(pendingTarget_);
      break;
    case Pending::SwitchProject:
      project_ = pendingTarget_;
      session_.Close();
      refresh_ = true;
      frame_ = true;
      break;
    case Pending::CloseEditor:
      closing_ = true;
      app_.ResumeClose();
      break;
    case Pending::None:
      break;
    }
  }

  bool LevelEditor::AllowClose() {
    if (closing_ || !session_.Dirty()) {
      return true;
    }
    pending_ = Pending::CloseEditor;
    pendingTarget_ = session_.Level();
    app_.ShowPanel(LEVELS_PANEL); // la pregunta sale en el panel Niveles
    return false;
  }

  DocumentScene *LevelEditor::GameScene() const {
    GameView *game = app_.Game();
    if (!game || project_.empty()) {
      return nullptr;
    }
    return dynamic_cast<DocumentScene *>(game->FindScene(project_));
  }

  std::vector<std::string> LevelEditor::Behaviors() const {
    const DocumentScene *scene = GameScene();
    return scene ? scene->World().Registered() : std::vector<std::string>();
  }

  const std::vector<DocumentWorld::Parameter> *LevelEditor::Declaration(const std::string &behavior) const {
    const DocumentScene *scene = GameScene();
    return scene ? scene->World().Declaration(behavior) : nullptr;
  }

  const SceneDocument::Problems &LevelEditor::Problems() {
    if (!session_.IsOpen()) {
      problems_.clear();
      problemsState_ = 0;
      return problems_;
    }
    if (problemsState_ != session_.Edit().State() || problemsRevision_ != app_.View().Revision()) {
      problemsState_ = session_.Edit().State();
      problemsRevision_ = app_.View().Revision();
      const SceneDocument &document = session_.Edit().Document();
      const std::string file = LevelName(session_.Project(), session_.Level());
      problems_ = document.Validate(file);
      if (const DocumentScene *scene = GameScene()) {
        SceneDocument::Problems behaviors = scene->World().Check(document, file);
        problems_.insert(problems_.end(), behaviors.begin(), behaviors.end());
      }
      // Avisa de texturas que no cargan, el nivel sigue válido.
      for (std::size_t i = 0; i < document.objects.size(); ++i) {
        const auto &components = document.objects[i].components;
        for (std::size_t k = 0; k < components.size(); ++k) {
          if (const auto *sprite = std::get_if<SceneDocument::Sprite>(&components[k]); sprite && !Texture(sprite->texture)) {
            problems_.push_back({"missing-asset", file, "objects[" + std::to_string(i) + "].components[" + std::to_string(k) + "].texture",
                                 "Content/Textures/" + sprite->texture + " does not exist or cannot be loaded", true});
          }
        }
      }
    }
    return problems_;
  }

  const DocumentWorld &LevelEditor::Still() {
    const std::uint64_t state = session_.IsOpen() ? session_.Edit().State() : 0;
    if (!still_ || stillState_ != state) {
      still_ = StillWorld(session_.IsOpen() ? session_.Edit().Document() : SceneDocument());
      stillState_ = state;
    }
    return *still_;
  }

  const sf::Texture *LevelEditor::Texture(const std::string &path) {
    if (const auto found = textures_.find(path); found != textures_.end()) {
      return found->second;
    }
    const sf::Texture *texture = nullptr;
    const bool available = TextureAvailable(path);
    if (!available) {
      ForgetRunTexture(path); // tampoco vale una copia de otra sesión
    }
    if (GameView *game = app_.Game(); game && available) {
      // Copia aquí las texturas añadidas tras configurar.
      const fs::path relative = AeProject::Text::PathFromUtf8(path);
      const fs::path run = app_.RunDirectory() / "Content" / "Textures" / relative;
      const fs::path source = root_ / "Content" / "Textures" / relative;
      std::error_code ec;
      if (!root_.empty() && !fs::exists(run, ec) && fs::is_regular_file(source, ec)) {
        fs::create_directories(run.parent_path(), ec);
        if (fs::copy_file(source, run, ec)) {
          LOG_INFO("Level editor: copied Content/Textures/{} to the run folder of this editor", path);
        }
      }
      texture = game->Context().resources.FetchTexture(path);
    }
    if (texture) {
      knownSizes_[path] = texture->getSize(); // si después falta, su sustituto ocupa lo mismo
    }
    textures_[path] = texture;
    return texture;
  }

  TextureSize LevelEditor::Sizes() {
    // Una textura ausente se elige por su sustituto.
    return [this](const std::string &path) -> std::optional<sf::Vector2f> {
      const sf::Texture *texture = Texture(path);
      return sf::Vector2f((texture ? *texture : Placeholder(path)).getSize());
    };
  }

  bool LevelEditor::TextureAvailable(const std::string &path) const {
    if (path.empty()) {
      return false;
    }
    std::error_code ec;
    if (!root_.empty() && fs::is_regular_file(root_ / "Content" / "Textures" / AeProject::Text::PathFromUtf8(path), ec)) {
      return true;
    }
    return std::ranges::binary_search(app_.View().Tree().engineBase, "Textures/" + path);
  }

  const sf::Texture &LevelEditor::Placeholder(const std::string &path) {
    // Del tamaño de la textura sustituida si se conoció.
    sf::Vector2u size(PLACEHOLDER_SIZE, PLACEHOLDER_SIZE);
    if (const auto known = knownSizes_.find(path); known != knownSizes_.end()) {
      size = {std::clamp(known->second.x, 1u, PLACEHOLDER_MAX), std::clamp(known->second.y, 1u, PLACEHOLDER_MAX)};
    }
    auto [found, created] = placeholders_.try_emplace({size.x, size.y});
    if (created) {
      // Damero magenta y negro que no se confunde con nada.
      sf::Image image(size, sf::Color::Black);
      for (unsigned y = 0; y < size.y; ++y) {
        for (unsigned x = 0; x < size.x; ++x) {
          if ((x / PLACEHOLDER_CELL + y / PLACEHOLDER_CELL) % 2 == 0) {
            image.setPixel({x, y}, PLACEHOLDER_COLOR);
          }
        }
      }
      (void)found->second.loadFromImage(image);
      found->second.setRepeated(true);
    }
    return found->second;
  }

  SceneDocument::Vector LevelEditor::SnapPoint(SceneDocument::Vector world) const {
    if (!snap || !session_.IsOpen()) {
      return world;
    }
    const SceneDocument::Size grid = session_.Edit().Document().grid;
    return {Snap(world[0], grid[0]), Snap(world[1], grid[1])};
  }

  std::string LevelEditor::ActiveLayer() const {
    if (!session_.IsOpen()) {
      return {};
    }
    const SceneDocument &document = session_.Edit().Document();
    if (document.FindLayer(activeLayer_)) {
      return activeLayer_;
    }
    if (const SceneDocument::Object *object = document.Find(session_.Edit().Primary())) {
      return object->layer;
    }
    // La de delante sin bloquear, o la de delante.
    const std::vector<std::string> order = session_.Edit().LayersInDrawOrder();
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
      if (!document.FindLayer(*it)->locked) {
        return *it;
      }
    }
    return order.empty() ? std::string() : order.back();
  }

  bool LevelEditor::DropTexture(const std::string &texture, SceneDocument::Vector worldPosition) {
    if (!session_.IsOpen() || playing_) {
      return false;
    }
    SceneDocument::Sprite sprite;
    sprite.texture = texture;
    if (const sf::Texture *image = Texture(texture)) {
      sprite.origin = {image->getSize().x / 2.0, image->getSize().y / 2.0};
    }
    std::string name = AeProject::Text::PathToUtf8(AeProject::Text::PathFromUtf8(texture).stem());
    int id = 0;
    const Outcome outcome = session_.Edit().Create(name.empty() ? std::string(Strings::LEVELS_IMAGE_NAME) : name, ActiveLayer(), std::nullopt,
                                                   SnapPoint(worldPosition), &id, {sprite});
    Report(outcome);
    if (outcome) {
      LOG_INFO("Level editor: object {} shows Content/Textures/{}", id, texture);
      Note(Format(Strings::LEVELS_STATUS_DROPPED, texture));
    }
    return outcome.applied;
  }

  bool LevelEditor::SavePrefab(int id, const std::string &name, bool overwrite) {
    lastPrefabSave_ = FileStatus::Failed;
    if (!session_.IsOpen()) {
      return false;
    }
    const std::optional<SceneDocument> prefab = session_.Edit().MakePrefab(id, name);
    if (!prefab) {
      return false;
    }
    const FileResult result = Levels::SavePrefab(root_, project_, *prefab, overwrite, RunFolders());
    lastPrefabSave_ = result.status;
    if (result.status == FileStatus::Exists) {
      Note(Format(Strings::PREFABS_STATUS_EXISTS, name), true); // el panel pregunta si se sustituye
      return false;
    }
    if (!result) {
      Report(result);
      return false;
    }
    for (const std::string &warning : result.warnings) {
      LOG_WARNING("Level editor: {}", warning);
    }
    refresh_ = true;
    LOG_INFO("Level editor: {}", result.message);
    Note(Format(Strings::PREFABS_STATUS_SAVED, name));
    RefreshGame(); // los niveles que lo crean ya ven los cambios
    return true;
  }

  bool LevelEditor::PlacePrefab(const std::string &name, SceneDocument::Vector worldPosition) {
    if (!session_.IsOpen() || playing_) {
      return false;
    }
    SceneDocument prefab;
    if (const FileResult read = ReadPrefab(root_, project_, name, prefab); !read) {
      Report(read);
      return false;
    }
    int id = 0;
    const Outcome outcome = session_.Edit().PlacePrefab(prefab, SnapPoint(worldPosition), ActiveLayer(), &id);
    Report(outcome);
    if (outcome) {
      LOG_INFO("Level editor: placed {} as object {}", PrefabName(project_, name), id);
      Note(Format(Strings::PREFABS_STATUS_PLACED, name));
    }
    return outcome.applied;
  }

  bool LevelEditor::DeletePrefab(const std::string &name) {
    const FileResult result = Levels::DeletePrefab(root_, project_, name, RunFolders());
    if (!result) {
      Report(result);
      return false;
    }
    LogWarnings(result);
    refresh_ = true;
    LOG_INFO("Level editor: {}", result.message);
    Note(Format(Strings::PREFABS_STATUS_TRASHED, name));
    return true;
  }

  std::string LevelEditor::PlayBlocker() const {
    if (!app_.Game()) {
      return Strings::LEVELS_PLAY_NO_GAME;
    }
    if (!session_.IsOpen()) {
      return Strings::LEVELS_PLAY_NO_LEVEL;
    }
    if (!GameScene()) {
      return Format(Strings::LEVELS_PLAY_NOT_BUILT, session_.Project());
    }
    return {};
  }

  bool LevelEditor::Play() {
    if (const std::string blocker = PlayBlocker(); !blocker.empty()) {
      Note(blocker, true);
      return false;
    }
    if (session_.Edit().Previewing()) {
      session_.Edit().CancelPreview();
    }
    // El juego recibe una copia para no tocar la edición.
    DocumentScene *scene = GameScene();
    GameView *game = app_.Game();
    scene->PlaySnapshot(session_.Edit().Document());
    if (game->Scene() == project_) {
      game->Context().scenes.RestartCurrentScene();
    } else {
      app_.ChooseScene(project_);
    }
    game->Play();
    playing_ = true;
    playReached_ = false;
    playFrames_ = 0;
    // Con la Vista de juego abierta, la partida va delante.
    gameInFront_ = app_.IsPanelOpen(GAME_PANEL);
    if (gameInFront_) {
      app_.ShowPanel(GAME_PANEL);
    }
    LOG_INFO("Level editor: playing a copy of {}", LevelName(session_.Project(), session_.Level()));
    Note(Format(Strings::LEVELS_STATUS_PLAYING, session_.Level()));
    return true;
  }

  void LevelEditor::Stop() {
    if (GameView *game = app_.Game()) {
      game->Stop();
    }
    if (DocumentScene *scene = GameScene()) {
      scene->ClearSnapshot();
    }
    if (playing_) {
      playing_ = false;
      Ended();
      LOG_INFO("Level editor: play stopped; the level is as it was");
      Note(Strings::LEVELS_STATUS_STOPPED);
    }
  }

  void LevelEditor::Ended() {
    // La vista del nivel vuelve solo si Jugar la tapó.
    if (std::exchange(gameInFront_, false) && app_.IsPanelOpen(LEVEL_VIEW_PANEL)) {
      app_.ShowPanel(LEVEL_VIEW_PANEL);
    }
  }

  void LevelEditor::Note(const std::string &text, bool error) {
    status_ = text;
    statusError_ = error;
  }

  void LevelEditor::Report(const FileResult &result) {
    const std::string level = session_.IsOpen() ? session_.Level() : std::string();
    switch (result.status) {
    case FileStatus::Ok:
      if (!result.message.empty()) {
        LOG_INFO("Level editor: {}", result.message);
      }
      Note(Format(Strings::LEVELS_STATUS_SAVED, level));
      break;
    case FileStatus::Unchanged:
      Note(Format(Strings::LEVELS_STATUS_UNCHANGED, level));
      break;
    case FileStatus::ChangedOutside:
      LOG_WARNING("Level editor: {}", result.message);
      Note(Format(Strings::LEVELS_STATUS_OUTSIDE, level), true);
      break;
    default:
      LOG_ERROR("Level editor: {}", result.message);
      for (const SceneDocument::Problem &problem : result.problems) {
        LOG_ERROR("{}", SceneDocument::Describe(problem));
      }
      Note(Format(Strings::LEVELS_STATUS_FAILED, result.message), true);
      break;
    }
    for (const std::string &warning : result.warnings) {
      LOG_WARNING("Level editor: {}", warning);
    }
  }

  void LevelEditor::Report(const Outcome &outcome) {
    if (outcome.applied || outcome.reason.empty()) {
      return;
    }
    std::string detail = outcome.reason;
    for (const SceneDocument::Problem &problem : outcome.problems) {
      if (!problem.warning) {
        detail += ": " + problem.field + " " + problem.detail; // el primero basta para saber qué falla
        break;
      }
    }
    LOG_WARNING("Level editor: {}", detail);
    Note(Format(Strings::LEVELS_STATUS_REFUSED, detail), true);
  }

  std::vector<fs::path> LevelEditor::RunFolders() const {
    // Copia en ambas carpetas para jugar aparte sin reconfigurar.
    const fs::path run = app_.RunDirectory();
    return {run, run.parent_path()};
  }

  void LevelEditor::ForgetRunTexture(const std::string &path) {
    if (root_.empty()) {
      return; // sin raíz no hay con qué comparar
    }
    const RunCleanup cleanup = RemoveRunTexture(RunFolders(), root_, path);
    if (cleanup.removed > 0) {
      LOG_INFO("Level editor: Content/Textures/{} left the run folders too; playing reports it missing, as the published game would", path);
    }
    for (const std::string &failure : cleanup.failures) {
      LOG_WARNING("Level editor: {}", failure);
    }
  }
} // namespace AeEditor::Levels
