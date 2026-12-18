#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/Levels/LevelView.h"

#include <SFML/Graphics/RenderTexture.hpp>

#include <imgui.h>

#include <map>
#include <memory>
#include <optional>
#include <string>

// Los paneles del espacio de trabajo «Niveles»: la lista de niveles, la jerarquía, el inspector y la vista de edición.
// Comparten un solo LevelEditor; su lógica vive en él y en el modelo sin ventana, y aquí solo se dibuja.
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
  inline constexpr const char *PREFAB_PAYLOAD = "ae.prefab"; // el nombre de un prefab, del panel Prefabs a la vista del nivel

  // Registra los paneles en el editor de una raíz; devuelve el editor que comparten, para las pruebas.
  std::shared_ptr<Levels::LevelEditor> AddLevelPanels(EditorApp &app);

  // Atajos de edición del nivel (deshacer, copiar, duplicar, eliminar, guardar...): los atiende el panel que tiene el foco.
  void LevelShortcuts(Levels::LevelEditor &editor);

  // La imagen de la vista de edición sin nada del editor: el nivel quieto con el dibujo del motor, en ese destino y con esa vista.
  void DrawLevelImage(Levels::LevelEditor &editor, sf::RenderTarget &target, const sf::View &view);

  // En una fila de botones, salta a la línea siguiente si el próximo (con ese texto) ya no cabe: un panel estrecho no los corta.
  void WrapFor(const char *label);

  // Un texto de Strings con sus %s sustituidos, hasta dos.
  std::string FormatText(const char *pattern, const std::string &a, const std::string &b = {});

  // Lista de niveles del juego elegido: nuevo, duplicar, renombrar, eliminar, guardar y las preguntas antes de perder cambios.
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

  // Árbol de objetos del nivel: crear, renombrar, duplicar, ordenar, cambiar de padre arrastrando y eliminar.
  class HierarchyPanel final : public EditorPanel {
  public:
    explicit HierarchyPanel(std::shared_ptr<Levels::LevelEditor> editor) : editor_(std::move(editor)) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;

  private:
    std::shared_ptr<Levels::LevelEditor> editor_;
    int renaming_ = 0; // objeto con su nombre en edición; 0 si ninguno
    bool focusRename_ = false;
    std::string rename_;

    void DrawNode(PanelContext &context, int id, const std::map<int, std::vector<int>> &children, int depth);
    void Create(bool child);
  };

  // Lo que tiene el objeto principal: nombre, capa, orden, transformación y componentes, con los parámetros de sus comportamientos.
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

  // Las capas del nivel, de la de delante a la de atrás: crear, renombrar, ordenar, ocultar, bloquear y marcar la activa.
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

  // Los prefabs del juego: guardar lo elegido como prefab, colocarlo o arrastrarlo a la vista, y llevarlo a la papelera.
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

  // La vista de edición: el nivel dibujado con el motor, la rejilla, los manipuladores y, al jugar, la partida.
  class LevelViewPanel final : public EditorPanel {
  public:
    explicit LevelViewPanel(std::shared_ptr<Levels::LevelEditor> editor) : editor_(std::move(editor)) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;

  private:
    std::shared_ptr<Levels::LevelEditor> editor_;
    sf::RenderTexture texture_; // el nivel tal como lo dibuja el motor, sin nada del editor encima
    std::optional<Levels::Manipulation> manipulation_; // el arrastre en curso con un manipulador o con el objeto
    bool dragging_ = false; // el arrastre ya pasó el umbral y el documento cambia en vivo
    bool boxing_ = false; // se está trazando un recuadro de selección
    bool boxAdds_ = false; // el recuadro suma a la selección (Ctrl o Mayús)
    sf::Vector2f boxStart_;
    sf::Vector2f mouse_; // el ratón en la vista en este frame, desde su esquina superior izquierda
    float scale_ = 1.f; // la escala del texto del último dibujo: mide las asas
    bool panning_ = false;

    // El arrastre de una esquina de la cámara primaria: su tamaño cambia en vivo y al soltar queda una orden.
    struct CameraDrag {
      int id = 0;
      sf::FloatRect start; // el rectángulo al empezar, en el mundo
      sf::Vector2f pressed; // el píxel donde empezó: hasta pasar el umbral es un clic
      bool moved = false;
    };
    std::optional<CameraDrag> cameraDrag_;
    sf::Vector2f canvasSize_{1.f, 1.f}; // el tamaño del lienzo en el último dibujo

    void DrawToolbar(PanelContext &context);
    void DrawCanvas(PanelContext &context);
    void DrawOverlay(ImDrawList &draw, ImVec2 origin, sf::Vector2f size, float scale);
    void AcceptDrop(sf::Vector2f mouse, sf::Vector2f size); // una textura del panel Contenido o un prefab del panel Prefabs
    void Press(sf::Vector2f mouse, sf::Vector2f size, bool ctrl, bool shift, float scale);
    void Drag(sf::Vector2f mouse, bool snap);
    void Release(sf::Vector2f mouse, sf::Vector2f size);
  };
} // namespace AeEditor
