#pragma once

#include "CharacterLab/Workbench.h"

#include "Editor/EditorPanel.h"

#include <SFML/Graphics/Texture.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace AeEditor {
  class EditorApp;
}

// Paneles de «Personajes», solo dibujan.
namespace AeCharacterLab {
  // Sesión común de los tres paneles, sincronizada cada frame.
  class Lab {
  private:
    AeEditor::EditorApp &app_;
    std::shared_ptr<Workbench> bench_;
    int frame_ = -1; // último frame de Dear ImGui en que se sincronizó

  public:
    Lab(AeEditor::EditorApp &app, std::shared_ptr<Workbench> bench) : app_(app), bench_(std::move(bench)) {}

    Workbench &Update(); // sincroniza una vez por frame
  };

  // Proyecto, catálogo y dibujos.
  class CharactersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    bool creating_ = false; // el formulario «Nuevo dibujo» está abierto
    std::string newName_;
    int newWidth_ = 32;
    int newHeight_ = 32;
    std::string problem_; // por qué falló la última acción

  public:
    explicit CharactersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Dibujo abierto con sus capas a zoom entero y deshacer.
  class CanvasPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    sf::Texture texture_; // composición del dibujo, se rehace al cambiar la revisión
    std::optional<std::uint64_t> shownSerial_; // dibujo de la textura, vacío si ninguno
    std::uint64_t shownRevision_ = 0;

  public:
    explicit CanvasPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Capas del dibujo abierto.
  class LayersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::string name_; // texto del nombre de la capa activa mientras se edita
    bool nameActive_ = false; // el nombre tenía el foco
    bool opacityActive_ = false; // arrastre de opacidad en curso
    bool nameRejected_ = false; // el último nombre escrito no era válido

  public:
    explicit LayersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  void HistoryShortcuts(DrawingDocument &document); // Ctrl+Z, Ctrl+Y y Ctrl+Mayús+Z con el foco en el panel
} // namespace AeCharacterLab
