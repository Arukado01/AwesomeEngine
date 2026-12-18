#pragma once

// Lo que comparten las pruebas con ventana del editor de niveles: abrir el editor de la raíz de prueba, esperar y llevar el ratón por el mundo.

// Antes que EditorSession.h: windows.h define la macro MAX_PATH, que choca con SceneDocument::MAX_PATH.
#include "Editor/GameView.h"
#include "Editor/Levels/LevelEditor.h"
#include "Editor/Panels/LevelPanels.h"
#include "Scene/Document/DocumentScene.h"

#include "EditorSession.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace LevelTest {
  using namespace EditorTest;
  namespace Levels = AeEditor::Levels;

  inline constexpr const char *PROJECT = "Isla";
  inline constexpr int WAIT_FRAMES = 400; // lo más que se espera a que el juego llegue a su escena

  // Las copias de ejecución de la raíz de prueba: la prueba guarda y refresca, y al acabar las deja como estaban.
  class RunCopies {
  public:
    explicit RunCopies(std::vector<fs::path> folders) : folders_(std::move(folders)) {
      for (const fs::path &folder : folders_) {
        std::error_code ec;
        if (!fs::exists(folder, ec)) {
          absent_.push_back(folder);
          continue;
        }
        for (const fs::directory_entry &entry : fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied, ec)) {
          if (entry.is_regular_file()) {
            saved_[entry.path()] = ReadBytes(entry.path());
          }
        }
      }
    }
    ~RunCopies() {
      std::error_code ec;
      for (const fs::path &folder : absent_) {
        fs::remove_all(folder, ec); // no existía al empezar: todo lo que tiene lo puso la prueba
      }
      for (const fs::path &folder : folders_) {
        std::vector<fs::path> added;
        for (const fs::directory_entry &entry : fs::recursive_directory_iterator(folder, ec)) {
          if (entry.is_regular_file() && !saved_.contains(entry.path())) {
            added.push_back(entry.path());
          }
        }
        for (const fs::path &file : added) {
          fs::remove(file, ec);
        }
      }
      for (const auto &[file, bytes] : saved_) {
        if (ReadBytes(file) != bytes) {
          WriteBytes(file, bytes);
        }
      }
    }
    RunCopies(const RunCopies &) = delete;
    RunCopies &operator=(const RunCopies &) = delete;

  private:
    std::vector<fs::path> folders_;
    std::vector<fs::path> absent_; // las que no existían al empezar
    std::map<fs::path, std::string> saved_;
  };

  inline std::unique_ptr<Session> OpenEditor(const fs::path &root, std::shared_ptr<Levels::LevelEditor> &levels) {
    SessionOptions options;
    if (const char *captures = std::getenv("AE_TEST_CAPTURES")) {
      options.captures = captures; // solo si se pide: imágenes del recorrido para el acta
    }
    options.root = root;
    options.game = AeEditor::MakeEngineGameView;
    options.project = "ae_level_root";
    options.panels = [&levels](AeEditor::EditorApp &app) {
      AeEditor::AddBuiltinPanels(app);
      levels = AeEditor::AddLevelPanels(app);
    };
    auto session = std::make_unique<Session>(options);
    if (!session->Start()) {
      return nullptr;
    }
    SetClientSize(session->Window(), 1500, 950); // la vista del nivel, holgada: los manipuladores caben enteros
    session->Frames(10);
    session->Run([&session] { session->App().SetWorkspace(AeEditor::Workspace::Levels); }, 8);
    return session;
  }

  inline bool WaitFor(Session &session, const std::function<bool()> &done, int frames = WAIT_FRAMES) {
    for (int frame = 0; frame < frames; ++frame) {
      if (done()) {
        return true;
      }
      if (!session.Frames(1)) {
        return false;
      }
    }
    return done();
  }

  // El rectángulo de la vista de edición y lo que mide, como lo usó el panel en el último frame.
  struct Canvas {
    ImVec2 min;
    sf::Vector2f size;
  };

  inline std::optional<Canvas> CanvasOf(Session &session) {
    const std::optional<AeEditor::UiRect> rect = session.App().Probe().Find("level.view");
    if (!rect) {
      std::fprintf(stderr, "la vista del nivel no está a la vista\n");
      return std::nullopt;
    }
    return Canvas{rect->min, {std::floor(rect->max.x - rect->min.x), std::floor(rect->max.y - rect->min.y)}};
  }

  // Dónde cae en la pantalla de Dear ImGui un punto del mundo, con la cámara de la vista de edición.
  inline ImVec2 Screen(const Canvas &canvas, const Levels::LevelEditor &levels, sf::Vector2f world, sf::Vector2f offset = {}) {
    const sf::Vector2f at = levels.camera.ToScreen(world, canvas.size) + offset;
    return ImVec2(canvas.min.x + at.x, canvas.min.y + at.y);
  }

  inline sf::Vector2f WorldOf(const Levels::LevelEditor &levels, int id) {
    const Levels::Pose pose = Levels::WorldPose(levels.Session().Edit().Document(), id);
    return {static_cast<float>(pose.position[0]), static_cast<float>(pose.position[1])};
  }

  inline const SceneDocument::Object *Find(const Levels::LevelEditor &levels, int id) { return levels.Session().Edit().Document().Find(id); }

  // Lo que hay tras un paso, en la salida de la prueba: si algo falla, se ve en qué estado quedó el editor.
  inline void Trace(const char *step, const Levels::LevelEditor &levels) {
    const Levels::LevelEdit &edit = levels.Session().Edit();
    std::printf("[%s] herramienta %d, principal %d (%zu elegidos), órdenes %zu (última «%s»)", step, static_cast<int>(levels.tool), edit.Primary(),
                edit.Selection().size(), edit.UndoCount(), edit.UndoLabel().c_str());
    if (const SceneDocument::Object *primary = edit.Document().Find(edit.Primary())) {
      const SceneDocument::Transform &t = primary->transform;
      std::printf(", posición (%g, %g), giro %g, escala (%g, %g)", t.position[0], t.position[1], t.rotation, t.scale[0], t.scale[1]);
    }
    std::printf(", estado «%s», jugar: «%s»\n", levels.Status().c_str(), levels.PlayBlocker().c_str());
  }

  // Arrastra un manipulador o un objeto entre dos puntos del mundo, con desplazamientos en píxeles de pantalla.
  inline void DragWorld(Session &session, const Levels::LevelEditor &levels, sf::Vector2f from, sf::Vector2f to, sf::Vector2f fromOffset = {},
                        sf::Vector2f toOffset = {}) {
    const std::optional<Canvas> canvas = CanvasOf(session);
    if (!canvas) {
      return;
    }
    const ImVec2 start = Screen(*canvas, levels, from, fromOffset);
    const ImVec2 end = Screen(*canvas, levels, to, toOffset);
    session.Drag(start, [end] { return end; });
  }
} // namespace LevelTest
