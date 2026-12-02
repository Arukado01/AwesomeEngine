#pragma once

#include "CharacterLab/Painter.h"
#include "CharacterLab/Workbench.h"

#include "Editor/EditorPanel.h"

#include <SFML/Graphics/Texture.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace AeEditor {
  class EditorApp;
}

// Paneles de «Personajes», solo dibujan.
namespace AeCharacterLab {
  // Lo que comparten los paneles.
  class Lab {
  private:
    AeEditor::EditorApp &app_;
    std::shared_ptr<Workbench> bench_;
    Painter painter_;
    int frame_ = -1; // último frame de Dear ImGui en que se sincronizó
    std::uint64_t documentSerial_ = 0; // con otro dibujo olvida selección y flotante
    bool inWorkspace_ = false; // Personajes era el espacio de trabajo en el último frame

  public:
    Lab(AeEditor::EditorApp &app, std::shared_ptr<Workbench> bench) : app_(app), bench_(std::move(bench)) {}
    ~Lab(); // asienta el flotante antes de cerrar

    Lab(const Lab &) = delete;
    Lab &operator=(const Lab &) = delete;

    Workbench &Update(); // sincroniza una vez por frame
    Painter &Tools() { return painter_; }
    AeEditor::EditorApp &App() { return app_; }
    void Settle(); // asienta lo que flota antes de cambiar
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
    std::string exported_; // dónde quedó la última exportación

  public:
    explicit CharactersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Lienzo del dibujo abierto con sus herramientas.
  class CanvasPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    sf::Texture texture_; // composición que se rehace si algo cambia
    std::optional<std::uint64_t> shownSerial_; // dibujo de la textura, vacío si ninguno
    std::uint64_t shownRevision_ = 0;
    std::uint64_t shownPainter_ = 0; // Painter::Serial de la textura
    int zoom_ = 0; // zoom 1–32, 0 ajusta al panel
    float panX_ = 0.f; // desplazamiento desde el centro del panel
    float panY_ = 0.f;
    bool grid_ = true; // cuadrícula de píxel a partir de zoom 8
    bool grid8_ = false; // rejilla cada 8 píxeles
    std::vector<std::pair<Point, Point>> outline_; // bordes de la selección, recalculados con el Serial del pintor
    std::uint64_t outlineSerial_ = ~std::uint64_t{0};
    std::optional<Point> hover_; // píxel bajo el puntero, para la barra de estado

    void Toolbar(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench);
    void AxisField(AeEditor::PanelContext &context, DrawingDocument &document, bool horizontal); // eje del espejo, cada edición es un paso
    void Canvas(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench);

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
    std::string problem_; // por qué falló la última importación

  public:
    explicit LayersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Colores principal y secundario y las paletas del proyecto.
  class ColorsPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::string palette_; // nombre de la paleta elegida
    int swatch_ = -1; // muestra para «Quitar», -1 ninguna
    std::string problem_;
    std::string exported_;

  public:
    explicit ColorsPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Atajos de teclado del Lienzo y Capas.
  void HistoryShortcuts(DrawingDocument &document, Painter &painter);
  void EditShortcuts(DrawingDocument &document, Painter &painter);
} // namespace AeCharacterLab
