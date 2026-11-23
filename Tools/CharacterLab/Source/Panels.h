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

// Paneles del espacio de trabajo «Personajes». Solo dibujan: la lógica vive en Workbench y DrawingDocument.
namespace AeCharacterLab {
  // Lo que comparten los tres paneles: la sesión, sincronizada con la raíz del editor una vez por frame.
  class Lab {
  private:
    AeEditor::EditorApp &app_;
    std::shared_ptr<Workbench> bench_;
    int frame_ = -1; // último frame de Dear ImGui en que se sincronizó

  public:
    Lab(AeEditor::EditorApp &app, std::shared_ptr<Workbench> bench) : app_(app), bench_(std::move(bench)) {}

    Workbench &Update(); // sincroniza con la raíz abierta y corre el autoguardado, solo la primera vez en cada frame
  };

  // Elegir proyecto, ver su catálogo y crear, abrir y cerrar sus dibujos.
  class CharactersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    bool creating_ = false; // el formulario «Nuevo dibujo» está abierto
    std::string newName_;
    int newWidth_ = 32;
    int newHeight_ = 32;
    std::string problem_; // por qué falló la última acción; vacío si fue bien

  public:
    explicit CharactersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // El dibujo abierto, compuesto con sus capas a un zoom entero, con deshacer y rehacer.
  class CanvasPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    sf::Texture texture_; // la composición del dibujo; se rehace cuando cambia su revisión
    std::optional<std::uint64_t> shownSerial_; // dibujo de la textura (Workbench::DocumentSerial); vacío si ninguno
    std::uint64_t shownRevision_ = 0;

  public:
    explicit CanvasPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Las capas del dibujo abierto: orden, visibilidad, bloqueo, opacidad y nombre.
  class LayersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::string name_; // texto del nombre de la capa activa mientras se edita
    bool nameActive_ = false; // el campo del nombre tenía el foco en el último frame
    bool opacityActive_ = false; // se está arrastrando la opacidad: es una sola transacción
    bool nameRejected_ = false; // el último nombre escrito no era válido

  public:
    explicit LayersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  void HistoryShortcuts(DrawingDocument &document); // Ctrl+Z, Ctrl+Y y Ctrl+Mayús+Z con el foco en el panel
} // namespace AeCharacterLab
