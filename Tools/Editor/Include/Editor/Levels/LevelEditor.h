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
#include <utility>
#include <vector>

class DocumentScene;

// El editor de niveles dentro del editor de una raíz: une el nivel abierto con la raíz, el juego que corre en el editor y los paneles.
// Los paneles solo dibujan; lo que deciden lo hace este objeto, una vez por frame y sin leer el disco en medio de un dibujo.
namespace AeEditor {
  class EditorApp;
}

namespace AeEditor::Levels {
  // Un juego de la raíz con niveles: generado con level-2d o con el módulo scene-doc.
  struct LevelProject {
    std::string id;
    std::string title;
  };

  // Una pregunta pendiente al usuario antes de perder cambios sin guardar.
  enum class Pending { None, OpenLevel, SwitchProject, CloseEditor };

  class LevelEditor {
  public:
    explicit LevelEditor(EditorApp &app);
    ~LevelEditor();
    LevelEditor(const LevelEditor &) = delete; // los paneles comparten uno solo
    LevelEditor &operator=(const LevelEditor &) = delete;

    void Update(); // una vez por frame, la primera vez que un panel lo pide: raíz, juegos, juego en marcha y archivo vigilado
    EditorApp &App() { return app_; }

    // Juegos con niveles de la raíz abierta y el elegido.
    const std::vector<LevelProject> &Projects() const { return projects_; }
    const std::string &Project() const { return project_; }
    void RequestProject(const std::string &id); // pregunta antes si el nivel abierto tiene cambios
    const std::vector<std::string> &Levels() const { return levels_; }
    void RefreshLevels() { refresh_ = true; } // se vuelve a mirar la carpeta al empezar el frame siguiente

    // El nivel abierto.
    LevelSession &Session() { return session_; }
    const LevelSession &Session() const { return session_; }
    void RequestOpen(const std::string &level); // pregunta antes si hay cambios sin guardar
    bool Save(bool overwrite = false); // anota el resultado; false si no se escribió
    void Reload();
    bool CreateLevel(const std::string &name); // y lo abre
    bool DuplicateLevel(const std::string &from, const std::string &to);
    bool RenameLevel(const std::string &from, const std::string &to);
    bool DeleteLevel(const std::string &name);
    bool ChangedOutside() const { return changedOutside_; } // el archivo abierto cambió fuera: guardar no lo pisará
    sf::Vector2f DesignSize() const; // el tamaño de diseño de la raíz (Content/Config.json)

    // Preguntas pendientes: Guardar, Descartar o Cancelar.
    Pending Asking() const { return pending_; }
    const std::string &AskingAbout() const { return pendingTarget_; }
    void Answer(bool save, bool discard); // save: guardar y seguir; discard: seguir sin guardar; ninguno: cancelar
    bool AllowClose(); // guarda de cierre del editor: con cambios, pregunta y devuelve false

    // Lo que el proyecto registra en el juego que corre en el editor: sus comportamientos y sus parámetros.
    DocumentScene *GameScene() const; // nullptr si el juego no corre o no tiene este proyecto compilado
    std::vector<std::string> Behaviors() const;
    const std::vector<DocumentWorld::Parameter> *Declaration(const std::string &behavior) const;
    const SceneDocument::Problems &Problems(); // validación del documento y de sus comportamientos, del estado actual

    // La vista de edición.
    ViewCamera camera;
    Tool tool = Tool::Move;
    bool snap = true; // ajustar a la rejilla y a los pasos de giro y escala
    bool showGrid = true;
    const DocumentWorld &Still(); // el nivel quieto del estado actual
    const sf::Texture *Texture(const std::string &path); // de la carpeta de ejecución; si falta, se copia del Content/ de la raíz
    TextureSize Sizes(); // lo que mide cada textura, para elegir y dibujar los contornos; una ausente, lo que su sustituto
    bool TextureAvailable(const std::string &path) const; // está en el Content/ de la raíz o en la base del motor
    const sf::Texture &Placeholder(const std::string &path); // un damero magenta en lugar de esa textura, del tamaño que tenía si se conoció
    SceneDocument::Vector SnapPoint(SceneDocument::Vector world) const; // a la rejilla del nivel si se ajusta

    // La capa donde nacen los objetos nuevos: la marcada en el panel Capas o, sin marca, la de lo elegido o la de delante.
    std::string ActiveLayer() const;
    void SetActiveLayer(std::string id) { activeLayer_ = std::move(id); }
    const std::string &MarkedLayer() const { return activeLayer_; } // la marcada en el panel Capas; vacía si ninguna
    bool DropTexture(const std::string &texture, SceneDocument::Vector worldPosition); // un objeto con esa imagen, centrada en el punto

    // Prefabs del juego elegido: Content/Scenes/<proyecto>/Prefabs/<prefab>.json.
    const std::vector<std::string> &Prefabs() const { return prefabs_; }
    bool SavePrefab(int id, const std::string &name, bool overwrite = false); // el objeto con sus hijos; si ya existe, pide sobrescribir
    FileStatus LastPrefabSave() const { return lastPrefabSave_; } // Exists: el panel pregunta antes de sustituirlo
    bool PlacePrefab(const std::string &name, SceneDocument::Vector worldPosition); // una copia sin vínculo, en la capa activa si falta la suya
    bool DeletePrefab(const std::string &name); // a la papelera de los prefabs
    void AskPrefabName(int id) { prefabRequest_ = id; } // la jerarquía lo pide y el panel Prefabs abre su diálogo
    int TakePrefabRequest() { return std::exchange(prefabRequest_, 0); }
    bool NeedsFraming() const { return frame_; }
    void Framed() { frame_ = false; }
    void FrameAgain() { frame_ = true; }

    // Jugar sobre una copia del nivel y detener.
    bool Playing() const { return playing_; }
    std::string PlayBlocker() const; // por qué no se puede jugar ahora; vacío si se puede
    bool Play();
    void Stop();

    // Lo último que pasó, para la línea de estado de los paneles; también va a la Consola.
    const std::string &Status() const { return status_; }
    bool StatusIsError() const { return statusError_; }
    void Note(const std::string &text, bool error = false); // la línea de estado de los paneles, en español
    void Report(const FileResult &result); // su mensaje va al registro y su resumen a la línea de estado
    void Report(const Outcome &outcome); // una orden rechazada: su causa y el primer error de validación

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
    double lastWatch_ = 0; // tiempo de Dear ImGui de la última vez que se miró el archivo
    std::uint64_t stillState_ = 0;
    std::unique_ptr<DocumentWorld> still_;
    std::uint64_t problemsState_ = 0;
    int problemsRevision_ = -1; // la de la raíz con la que se calcularon: una textura retirada los cambia
    SceneDocument::Problems problems_;
    std::map<std::string, const sf::Texture *> textures_; // nullptr: no se pudo cargar; no se reintenta en cada frame
    std::map<std::string, sf::Vector2u> knownSizes_; // lo que medía cada textura que se llegó a cargar
    std::map<std::pair<unsigned, unsigned>, sf::Texture> placeholders_; // uno por tamaño
    std::string activeLayer_;
    std::vector<std::string> prefabs_;
    FileStatus lastPrefabSave_ = FileStatus::Ok;
    int prefabRequest_ = 0;
    bool frame_ = true; // la próxima vista encuadra el nivel
    bool playing_ = false;
    bool playReached_ = false; // el motor ya llegó a la escena del juego: desde ahí, salir de ella termina la partida
    int playFrames_ = 0; // frames desde Play esperando a que el motor cambie de escena
    std::string status_;
    bool statusError_ = false;

    void SyncRoot();
    void Proceed(); // hace lo que esperaba la pregunta contestada
    void OpenNow(const std::string &level);
    std::vector<std::filesystem::path> RunFolders() const;
    void ForgetRunTexture(const std::string &path); // quita de las carpetas de ejecución una textura que la raíz ya no tiene
  };
} // namespace AeEditor::Levels
