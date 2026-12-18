#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/Levels/LevelView.h"

#include <SFML/Graphics/RenderTexture.hpp>

#include <imgui.h>

#include <map>
#include <memory>
#include <optional>
#include <string>

// Paneles de «Niveles» que comparten un LevelEditor.
namespace AeEditor {
  class EditorApp;
  namespace Levels {
    class LevelEditor;
  }

  inline constexpr const char *LEVELS_PANEL = "levels"; // identidades estables en las distribuciones guardadas
  inline constexpr const char *HIERARCHY_PANEL = "hierarchy";
  inline constexpr const char *INSPECTOR_PANEL = "inspector";
  inline constexpr const char *LEVEL_VIEW_PANEL = "level_view";
  inline constexpr const char *LAYERS_PANEL = "layers";
  inline constexpr const char *PREFABS_PANEL = "prefabs";
  inline constexpr const char *PREFAB_PAYLOAD = "ae.prefab"; // nombre de prefab que se arrastra a la vista

  // Registra los paneles y devuelve su LevelEditor común.
  std::shared_ptr<Levels::LevelEditor> AddLevelPanels(EditorApp &app);

  // Atajos de edición del nivel para el panel con foco.
  void LevelShortcuts(Levels::LevelEditor &editor);

  // Nivel quieto dibujado por el motor, sin nada del editor.
  void DrawLevelImage(Levels::LevelEditor &editor, sf::RenderTarget &target, const sf::View &view);

  // Baja de línea si el próximo botón no cabe.
  void WrapFor(const char *label);

  // Un texto de Strings con sus %s sustituidos, hasta dos.
  std::string FormatText(const char *pattern, const std::string &a, const std::string &b = {});

  // Lista de niveles del juego con sus operaciones.
  class LevelsPanel final : public EditorPanel {
  public:
    explicit LevelsPanel(std::shared_ptr<Levels::LevelEditor> editor) : editor_(std::move(editor)) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;

  private:
    enum class Dialog { None, New, Duplicate, Rename, Delete };

    std::shared_ptr<Levels::LevelEditor> editor_;
    std::string selected_; // el nivel marcado en la lista
    Dialog dialog_ = Dialog::None;
    bool openDialog_ = false; // abrir el diálogo en este frame, fuera de la lista
    std::string name_; // lo que se escribe en el diálogo

    void DrawDialog(PanelContext &context);
    void DrawQuestion(PanelContext &context);
  };

  // Árbol de objetos del nivel con sus órdenes.
  class HierarchyPanel final : public EditorPanel {
  public:
    explicit HierarchyPanel(std::shared_ptr<Levels::LevelEditor> editor) : editor_(std::move(editor)) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;

  private:
    std::shared_ptr<Levels::LevelEditor> editor_;
    int renaming_ = 0; // objeto que se renombra, 0 si ninguno
    bool focusRename_ = false;
    std::string rename_;

    void DrawNode(PanelContext &context, int id, const std::map<int, std::vector<int>> &children, int depth);
    void Create(bool child);
  };

  // Inspector del objeto principal con transformación y componentes.
  class InspectorPanel final : public EditorPanel {
  public:
    explicit InspectorPanel(std::shared_ptr<Levels::LevelEditor> editor) : editor_(std::move(editor)) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;

  private:
    std::shared_ptr<Levels::LevelEditor> editor_;
    std::map<ImGuiID, std::string> buffers_; // lo escrito en cada campo de texto mientras se edita
    ImGuiID editing_ = 0; // el campo de texto activo

    bool TextField(const char *label, const std::string &value, std::string &result, const char *probe, PanelContext &context);
    void DrawComponent(PanelContext &context, int id, std::size_t index);
  };

  // Capas del nivel de delante a atrás, con sus órdenes.
  class LayersPanel final : public EditorPanel {
  public:
    explicit LayersPanel(std::shared_ptr<Levels::LevelEditor> editor) : editor_(std::move(editor)) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;

  private:
    enum class Dialog { None, New, Rename };

    std::shared_ptr<Levels::LevelEditor> editor_;
    Dialog dialog_ = Dialog::None;
    bool openDialog_ = false;
    std::string name_; // lo que se escribe en el diálogo
    std::string renaming_; // la capa que se renombra

    void DrawDialog(PanelContext &context);
  };

  // Prefabs del juego para guardar, colocar o tirar.
  class PrefabsPanel final : public EditorPanel {
  public:
    explicit PrefabsPanel(std::shared_ptr<Levels::LevelEditor> editor) : editor_(std::move(editor)) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;

  private:
    enum class Dialog { None, Save, Overwrite, Delete };

    std::shared_ptr<Levels::LevelEditor> editor_;
    std::string selected_; // el prefab marcado en la lista
    Dialog dialog_ = Dialog::None;
    bool openDialog_ = false;
    std::string name_; // lo que se escribe en el diálogo
    int object_ = 0; // el objeto que se guarda

    void DrawDialog(PanelContext &context);
  };

  // Vista de edición con nivel, rejilla, manipuladores y partida.
  class LevelViewPanel final : public EditorPanel {
  public:
    explicit LevelViewPanel(std::shared_ptr<Levels::LevelEditor> editor) : editor_(std::move(editor)) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;

  private:
    std::shared_ptr<Levels::LevelEditor> editor_;
    sf::RenderTexture texture_; // nivel como lo dibuja el motor, sin el editor
    std::optional<Levels::Manipulation> manipulation_; // arrastre en curso con manipulador u objeto
    bool dragging_ = false; // pasó el umbral y el documento cambia en vivo
    bool boxing_ = false; // se está trazando un recuadro de selección
    bool boxAdds_ = false; // el recuadro suma a la selección (Ctrl o Mayús)
    sf::Vector2f boxStart_;
    sf::Vector2f mouse_; // ratón en la vista desde su esquina superior izquierda
    float scale_ = 1.f; // escala del último dibujo para las asas
    bool panning_ = false;

    // Arrastre de esquina de la cámara primaria, en vivo.
    struct CameraDrag {
      int id = 0;
      sf::FloatRect start; // el rectángulo al empezar, en el mundo
      sf::Vector2f pressed; // píxel inicial, es clic hasta pasar el umbral
      bool moved = false;
    };
    std::optional<CameraDrag> cameraDrag_;
    sf::Vector2f canvasSize_{1.f, 1.f}; // el tamaño del lienzo en el último dibujo

    void DrawToolbar(PanelContext &context);
    void DrawCanvas(PanelContext &context);
    void DrawOverlay(ImDrawList &draw, ImVec2 origin, sf::Vector2f size, float scale);
    void AcceptDrop(sf::Vector2f mouse, sf::Vector2f size); // textura de Contenido o prefab de Prefabs
    void Press(sf::Vector2f mouse, sf::Vector2f size, bool ctrl, bool shift, float scale);
    void Drag(sf::Vector2f mouse, bool snap);
    void Release(sf::Vector2f mouse, sf::Vector2f size);
  };
} // namespace AeEditor
