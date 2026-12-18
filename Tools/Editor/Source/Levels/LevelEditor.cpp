#include "Editor/Levels/LevelEditor.h"

#include "Core/EngineConfig.h"
#include "Core/EngineContext.h"
#include "Editor/EditorApp.h"
#include "Editor/GameView.h"
#include "Editor/Panels/LevelPanels.h"
#include "Editor/Strings.h"
#include "ProjectGenerator/Text.h"
#include "Scene/Document/DocumentScene.h"
#include "Utils/Log.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <system_error>
#include <utility>

namespace AeEditor::Levels {
  namespace {
    namespace fs = std::filesystem;

    constexpr double WATCH_SECONDS = 1.0; // cada cuánto se mira si el nivel abierto cambió fuera del editor
    constexpr int PLAY_WAIT_FRAMES = 240; // frames que se espera a que el motor llegue a la escena del juego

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
  } // namespace

  LevelEditor::LevelEditor(EditorApp &app) : app_(app) {
    app_.AddCloseGuard([this] { return AllowClose(); });
  }

  // El juego ya no existe al destruir los paneles: aquí no se le pide nada.
  LevelEditor::~LevelEditor() = default;

  void LevelEditor::Update() {
    const int frame = ImGui::GetFrameCount();
    if (frame == frameCount_) {
      return;
    }
    frameCount_ = frame;
    // Al entrar en Niveles sus paneles pasan delante de los de su zona dos frames: el que aparece se lleva el foco y su pestaña.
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
      // La partida termina sola si el motor se detiene o sale de la escena del juego (su menú, su pausa, la barra).
      GameView *game = app_.Game();
      const bool there = game && game->Scene() == project_;
      playReached_ = playReached_ || there;
      ++playFrames_;
      if (!game || game->Playback() == PlaybackState::Stopped || (playReached_ && !there) || (!playReached_ && playFrames_ > PLAY_WAIT_FRAMES)) {
        if (DocumentScene *scene = GameScene()) {
          scene->ClearSnapshot();
        }
        playing_ = false;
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
      // Lo que cambió en la raíz puede traer una textura que faltaba: se vuelve a intentar.
      std::erase_if(textures_, [](const auto &entry) { return entry.second == nullptr; });
      refresh_ = true;
    }
    if (refresh_) {
      refresh_ = false;
      levels_ = project_.empty() || root_.empty() ? std::vector<std::string>() : ListLevels(root_, project_);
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
    return result.status == FileStatus::Ok || result.status == FileStatus::Unchanged;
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
    const FileResult result = Levels::CreateLevel(root_, project_, name, {design.x, design.y});
    if (!result) {
      Report(result);
      return false;
    }
    refresh_ = true;
    LOG_INFO("Level editor: created {}", LevelName(project_, name));
    Note(Format(Strings::LEVELS_STATUS_CREATED, name));
    RequestOpen(name);
    return true;
  }

  bool LevelEditor::DuplicateLevel(const std::string &from, const std::string &to) {
    const FileResult result = Levels::DuplicateLevel(root_, project_, from, to);
    if (!result) {
      Report(result);
      return false;
    }
    refresh_ = true;
    LOG_INFO("Level editor: duplicated {} as {}", LevelName(project_, from), LevelName(project_, to));
    Note(Format(Strings::LEVELS_STATUS_DUPLICATED, from, to));
    return true;
  }

  bool LevelEditor::RenameLevel(const std::string &from, const std::string &to) {
    const bool open = session_.IsOpen() && session_.Project() == project_ && session_.Level() == from;
    if (open && session_.Dirty()) {
      return false; // el panel no lo ofrece: primero se guarda o se descarta
    }
    const FileResult result = Levels::RenameLevel(root_, project_, from, to);
    if (!result) {
      Report(result);
      return false;
    }
    for (const std::string &warning : result.warnings) {
      LOG_WARNING("{}", warning);
    }
    refresh_ = true;
    LOG_INFO("Level editor: renamed {} to {}", LevelName(project_, from), LevelName(project_, to));
    if (open) {
      OpenNow(to);
    }
    Note(Format(Strings::LEVELS_STATUS_RENAMED, from, to));
    return true;
  }

  bool LevelEditor::DeleteLevel(const std::string &name) {
    const FileResult result = Levels::DeleteLevel(root_, project_, name);
    if (!result) {
      Report(result);
      return false;
    }
    if (session_.IsOpen() && session_.Project() == project_ && session_.Level() == name) {
      if (playing_) {
        Stop();
      }
      session_.Close(); // lo pidió el usuario: el nivel queda en la papelera con lo último guardado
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
      // No se pudo guardar (o cambió fuera): no se pierde nada y la pregunta se retira.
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
    app_.ShowPanel(LEVELS_PANEL); // la pregunta se dibuja en el panel Niveles: tiene que verse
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
    if (problemsState_ != session_.Edit().State()) {
      problemsState_ = session_.Edit().State();
      const SceneDocument &document = session_.Edit().Document();
      const std::string file = LevelName(session_.Project(), session_.Level());
      problems_ = document.Validate(file);
      if (const DocumentScene *scene = GameScene()) {
        SceneDocument::Problems behaviors = scene->World().Check(document, file);
        problems_.insert(problems_.end(), behaviors.begin(), behaviors.end());
      }
      // Una textura que no se puede cargar se avisa aquí; el nivel sigue siendo válido y se puede guardar.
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
    if (GameView *game = app_.Game()) {
      // La copia de ejecución se hace al configurar: una textura añadida después a la raíz se copia aquí, como al guardar un nivel.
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
    textures_[path] = texture;
    return texture;
  }

  TextureSize LevelEditor::Sizes() {
    return [this](const std::string &path) -> std::optional<sf::Vector2f> {
      const sf::Texture *texture = Texture(path);
      return texture ? std::optional<sf::Vector2f>(sf::Vector2f(texture->getSize())) : std::nullopt;
    };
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
    // El juego recibe una copia: lo que haga al jugar no puede llegar al documento en edición.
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
      LOG_INFO("Level editor: play stopped; the level is as it was");
      Note(Strings::LEVELS_STATUS_STOPPED);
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
    // La carpeta del editor y la del juego, que es su padre: «Jugar en ventana aparte» ve el nivel sin volver a configurar.
    const fs::path run = app_.RunDirectory();
    return {run, run.parent_path()};
  }
} // namespace AeEditor::Levels
