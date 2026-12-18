#pragma once

#include "Editor/Levels/LevelFiles.h"
#include "Editor/Levels/LevelView.h"
#include "Scene/Document/DocumentWorld.h"

#include <SFML/Graphics/Texture.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class DocumentScene;

// Editor de niveles que une nivel, raíz, juego y paneles.
namespace AeEditor {
  class EditorApp;
}

namespace AeEditor::Levels {
  // Juego de la raíz con niveles, de level-2d o scene-doc.
  struct LevelProject {
    std::string id;
    std::string title;
  };

  // Pregunta pendiente antes de perder cambios sin guardar.
  enum class Pending { None, OpenLevel, SwitchProject, CloseEditor };

  class LevelEditor {
  public:
    explicit LevelEditor(EditorApp &app);
    ~LevelEditor();
    LevelEditor(const LevelEditor &) = delete; // los paneles comparten uno solo
    LevelEditor &operator=(const LevelEditor &) = delete;

    void Update(); // una vez por frame, al primer panel que lo pide
    EditorApp &App() { return app_; }

    // Juegos con niveles de la raíz abierta y el elegido.
    const std::vector<LevelProject> &Projects() const { return projects_; }
    const std::string &Project() const { return project_; }
    void RequestProject(const std::string &id); // pregunta antes si el nivel abierto tiene cambios
    const std::vector<std::string> &Levels() const { return levels_; }
    void RefreshLevels() { refresh_ = true; } // relee la carpeta al empezar el próximo frame

    // El nivel abierto.
    LevelSession &Session() { return session_; }
    const LevelSession &Session() const { return session_; }
    void RequestOpen(const std::string &level); // pregunta antes si hay cambios sin guardar
    bool Save(bool overwrite = false); // anota el resultado, false si no escribió
    void Reload();
    bool CreateLevel(const std::string &name); // y lo abre
    bool DuplicateLevel(const std::string &from, const std::string &to);
    bool RenameLevel(const std::string &from, const std::string &to);
    bool DeleteLevel(const std::string &name);
    bool ChangedOutside() const { return changedOutside_; } // cambió fuera y guardar no lo pisará
    sf::Vector2f DesignSize() const; // el tamaño de diseño de la raíz (Content/Config.json)

    // Pregunta pendiente entre Guardar, Descartar o Cancelar.
    Pending Asking() const { return pending_; }
    const std::string &AskingAbout() const { return pendingTarget_; }
    void Answer(bool save, bool discard); // save guarda, discard sigue sin guardar, ninguno cancela
    bool AllowClose(); // guarda de cierre, con cambios pregunta y da false

    // Comportamientos y parámetros que el proyecto registra en el juego.
    DocumentScene *GameScene() const; // nullptr si el juego no corre o no lo tiene
    std::vector<std::string> Behaviors() const;
    const std::vector<DocumentWorld::Parameter> *Declaration(const std::string &behavior) const;
    const SceneDocument::Problems &Problems(); // validación del documento y de sus comportamientos, del estado actual

    // La vista de edición.
    ViewCamera camera;
    Tool tool = Tool::Move;
    bool snap = true; // ajusta a la rejilla y a pasos de giro y escala
    bool showGrid = true;
    const DocumentWorld &Still(); // el nivel quieto del estado actual
    const sf::Texture *Texture(const std::string &path); // de la carpeta de ejecución, o copiada de la raíz
    TextureSize Sizes(); // tamaño de cada textura para elegir y dibujar contornos
    bool NeedsFraming() const { return frame_; }
    void Framed() { frame_ = false; }
    void FrameAgain() { frame_ = true; }

    // Jugar sobre una copia del nivel y detener.
    bool Playing() const { return playing_; }
    std::string PlayBlocker() const; // por qué no se puede jugar, vacío si se puede
    bool Play();
    void Stop();

    // Lo último que pasó, para la línea de estado.
    const std::string &Status() const { return status_; }
    bool StatusIsError() const { return statusError_; }
    void Note(const std::string &text, bool error = false); // la línea de estado de los paneles, en español
    void Report(const FileResult &result); // mensaje al registro y resumen a la línea de estado
    void Report(const Outcome &outcome); // orden rechazada con su causa y primer error

  private:
    EditorApp &app_;
    std::filesystem::path root_;
    std::vector<LevelProject> projects_;
    std::string project_;
    std::vector<std::string> levels_;
    bool refresh_ = true;
    int revision_ = -1; // la de ProjectView que se leyó
    int frameCount_ = -1; // el frame del último Update
    bool inWorkspace_ = false; // el espacio de trabajo era Niveles en el último Update
    int front_ = 0; // frames que quedan poniendo delante los paneles del nivel
    LevelSession session_;
    Pending pending_ = Pending::None;
    std::string pendingTarget_;
    bool closing_ = false; // el usuario ya contestó la pregunta de cierre
    bool changedOutside_ = false;
    double lastWatch_ = 0; // última vez que se miró el archivo
    std::uint64_t stillState_ = 0;
    std::unique_ptr<DocumentWorld> still_;
    std::uint64_t problemsState_ = 0;
    SceneDocument::Problems problems_;
    std::map<std::string, const sf::Texture *> textures_; // nullptr si no cargó, sin reintentar cada frame
    bool frame_ = true; // la próxima vista encuadra el nivel
    bool playing_ = false;
    bool playReached_ = false; // el motor ya llegó al juego, salir termina la partida
    int playFrames_ = 0; // frames desde Play esperando el cambio de escena
    std::string status_;
    bool statusError_ = false;

    void SyncRoot();
    void Proceed(); // hace lo que esperaba la pregunta contestada
    void OpenNow(const std::string &level);
    std::vector<std::filesystem::path> RunFolders() const;
  };
} // namespace AeEditor::Levels
