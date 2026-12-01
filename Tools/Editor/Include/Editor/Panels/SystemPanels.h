#pragma once

#include "Editor/EditorPanel.h"
#include "Editor/SystemViews.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Paneles que leen el juego en vivo por la API pública.
namespace AeEditor {
  class EditorApp;

  // Delta, tiempo real y de juego, y si está parado.
  class TimePanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit TimePanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Acciones, mandos conectados y ratón encerrado.
  class InputPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    std::map<int, double> pressedAt_; // último flanco de bajada de cada acción
    std::map<int, double> releasedAt_; // último flanco de subida

  public:
    explicit InputPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Volumen global y por canal, y fuentes vivas.
  class AudioPanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit AudioPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Animadores activos con grupo, clip, cuadro y pausa.
  class AnimationPanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit AnimationPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Partículas vivas frente al cupo.
  class ParticlesPanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit ParticlesPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Claves de Save.json y slots, editar pide confirmación.
  class SavePanel final : public EditorPanel {
  private:
    EditorApp &app_;
    std::string editing_; // clave en edición, vacía si ninguna
    std::string value_; // lo escrito en ese campo
    std::string newKey_; // la clave nueva que se está escribiendo
    std::string newValue_;
    std::optional<SaveChange> pending_; // el cambio que espera confirmación
    bool openConfirm_ = false; // abre la confirmación fuera de la tabla
    std::vector<std::string> slots_; // los de Content/Slots en la última mirada
    double slotsScan_ = -1.0; // momento de esa mirada, negativo si aún no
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

  // Frame del editor y coste del juego con p50 y p95.
  class PerformancePanel final : public EditorPanel {
  private:
    EditorApp &app_;

  public:
    explicit PerformancePanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Recursos cargados y cargas fallidas del registro.
  class ResourcesPanel final : public EditorPanel {
  private:
    EditorApp &app_;
    std::uint64_t seen_ = 0; // último mensaje del registro ya revisado
    std::map<std::pair<std::string, std::string>, int> failures_; // veces por tipo y nombre, sobrevive a limpiar la Consola

  public:
    explicit ResourcesPanel(EditorApp &app) : app_(app) {}
    const PanelInfo &Info() const override;
    void Draw(PanelContext &context) override;
  };

  // Registra estos paneles en un editor de raíz con juego.
  void AddSystemPanels(EditorApp &app);
} // namespace AeEditor
