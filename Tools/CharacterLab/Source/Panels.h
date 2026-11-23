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

// Paneles del espacio de trabajo «Personajes». Solo dibujan: la lógica vive en Workbench, DrawingDocument y Painter.
namespace AeCharacterLab {
  // Lo que comparten los paneles: la sesión con la raíz, las herramientas de dibujo y el editor que los aloja.
  class Lab {
  private:
    AeEditor::EditorApp &app_;
    std::shared_ptr<Workbench> bench_;
    Painter painter_;
    int frame_ = -1; // último frame de Dear ImGui en que se sincronizó
    std::uint64_t documentSerial_ = 0; // dibujo que conoce el pintor: con otro, olvida selección y flotante
    bool inWorkspace_ = false; // Personajes era el espacio de trabajo en el último frame

  public:
    Lab(AeEditor::EditorApp &app, std::shared_ptr<Workbench> bench) : app_(app), bench_(std::move(bench)) {}
    ~Lab(); // asienta el flotante antes de que la sesión guarde el dibujo al cerrar el editor

    Lab(const Lab &) = delete;
    Lab &operator=(const Lab &) = delete;

    Workbench &Update(); // sincroniza con la raíz abierta y corre el autoguardado, solo la primera vez en cada frame
    Painter &Tools() { return painter_; }
    AeEditor::EditorApp &App() { return app_; }
    void Settle(); // asienta lo que flote en el dibujo abierto: antes de cambiar de dibujo, de proyecto o de capa
  };

  // Elegir proyecto, ver su catálogo y crear, abrir, cerrar y exportar sus dibujos.
  class CharactersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    bool creating_ = false; // el formulario «Nuevo dibujo» está abierto
    std::string newName_;
    int newWidth_ = 32;
    int newHeight_ = 32;
    std::string problem_; // por qué falló la última acción; vacío si fue bien
    std::string exported_; // dónde quedó la última exportación

  public:
    explicit CharactersPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // El dibujo abierto con sus herramientas: zoom y desplazamiento enteros, rejillas, espejo, selección y transformaciones.
  class CanvasPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    sf::Texture texture_; // la composición con el flotante y la vista previa; se rehace solo si algo cambia
    std::optional<std::uint64_t> shownSerial_; // dibujo de la textura (Workbench::DocumentSerial); vacío si ninguno
    std::uint64_t shownRevision_ = 0;
    std::uint64_t shownPainter_ = 0; // Painter::Serial de la textura
    int zoom_ = 0; // múltiplo entero 1–32; 0: ajustar al panel en el próximo frame
    float panX_ = 0.f; // desplazamiento del lienzo desde el centro del panel, en píxeles de pantalla
    float panY_ = 0.f;
    bool grid_ = true; // cuadrícula de píxel a partir de zoom 8
    bool grid8_ = false; // rejilla cada 8 píxeles
    std::vector<std::pair<Point, Point>> outline_; // bordes de la selección, recalculados con el Serial del pintor
    std::uint64_t outlineSerial_ = ~std::uint64_t{0};
    std::optional<Point> hover_; // píxel bajo el puntero, para la barra de estado

    void Toolbar(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench);
    void AxisField(AeEditor::PanelContext &context, DrawingDocument &document, bool horizontal); // eje del espejo: cada edición es un paso
    void Canvas(AeEditor::PanelContext &context, DrawingDocument &document, Painter &painter, Workbench &bench);

  public:
    explicit CanvasPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Las capas del dibujo abierto: orden, visibilidad, bloqueo, opacidad, nombre e imágenes importadas.
  class LayersPanel final : public AeEditor::EditorPanel {
  private:
    std::shared_ptr<Lab> lab_;
    std::string name_; // texto del nombre de la capa activa mientras se edita
    bool nameActive_ = false; // el campo del nombre tenía el foco en el último frame
    bool opacityActive_ = false; // se está arrastrando la opacidad: es una sola transacción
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
    int swatch_ = -1; // muestra elegida para «Quitar»; -1 ninguna
    std::string problem_;
    std::string exported_;

  public:
    explicit ColorsPanel(std::shared_ptr<Lab> lab) : lab_(std::move(lab)) {}

    const AeEditor::PanelInfo &Info() const override;
    void Draw(AeEditor::PanelContext &context) override;
  };

  // Atajos de teclado con el foco en el Lienzo o en Capas: deshacer, rehacer, herramientas y selección.
  void HistoryShortcuts(DrawingDocument &document, Painter &painter);
  void EditShortcuts(DrawingDocument &document, Painter &painter);
} // namespace AeCharacterLab
