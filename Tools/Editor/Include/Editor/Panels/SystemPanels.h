#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/SystemViews.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Paneles de los sistemas del motor (4C.8, Docs 12 §7): leen en vivo el juego de la raíz y cambian solo por su API pública.
// Se registran en el editor de una raíz, que es el que tiene juego, y se abren con el espacio de trabajo Depuración.
namespace AeEditor {
  class EditorApp;

  // Tiempo: delta, tiempo real y de juego, y si el reloj de juego está parado.
  class TimePanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit TimePanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Entrada: acciones enlazadas con su nivel y sus flancos, mandos conectados y el ratón encerrado.
  class InputPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    std::map<int, double> pressedAt_; // último flanco de bajada visto de cada acción, en tiempo de Dear ImGui
    std::map<int, double> releasedAt_; // último flanco de subida

  public:
    explicit InputPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Audio: volumen global y por canal, que se cambian aquí, y las fuentes de las escenas vivas.
  class AudioPanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit AudioPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Animación: los animadores activos con su grupo, su clip, su cuadro y su pausa.
  class AnimationPanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit AnimationPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Partículas: las vivas frente al cupo.
  class ParticlesPanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit ParticlesPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Guardado: las claves de Save.json y los slots. Editar o borrar pide confirmación y escribe con Flush.
  class SavePanel final : public EditorPanel {
  private:
    EditorApp &app_;
    std::string editing_; // clave cuyo valor está en el campo de edición; vacía si ninguna
    std::string value_; // lo escrito en ese campo
    std::string newKey_; // la clave nueva que se está escribiendo
    std::string newValue_;
    std::optional<SaveChange> pending_; // el cambio que espera confirmación
    bool openConfirm_ = false; // abrir la confirmación al nivel de su ventana: dentro de la tabla tendría otro identificador
    std::vector<std::string> slots_; // los de Content/Slots en la última mirada
    double slotsScan_ = -1.0; // tiempo de Dear ImGui de esa mirada; negativo: todavía no se miró
    std::string slot_; // el slot que se está viendo
    std::string slotText_; // su versión y sus datos, leídos al elegirlo
    std::string message_; // resultado del último cambio
    bool messageIsError_ = false;

    void Ask(SaveChange change); // pide confirmar ese cambio

  public:
    explicit SavePanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Rendimiento: el frame del editor y el coste del juego, con p50 y p95 de la sesión.
  class PerformancePanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit PerformancePanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Recursos: lo que el juego tiene cargado y las cargas fallidas que dejó en el registro.
  class ResourcesPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    std::uint64_t seen_ = 0; // último mensaje del registro ya revisado
    std::map<std::pair<std::string, std::string>, int> failures_; // (tipo, nombre) -> veces; sobrevive a limpiar la Consola

  public:
    explicit ResourcesPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Registra los paneles de esta cabecera; solo en el editor de una raíz con juego (EditorApp::HostsGame).
  void AddSystemPanels(EditorApp &app);
} // namespace AeEditor
