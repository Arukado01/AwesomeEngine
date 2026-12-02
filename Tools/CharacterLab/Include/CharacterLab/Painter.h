#pragma once

#include "CharacterLab/DrawingDocument.h"
#include "CharacterLab/Raster.h"
#include "CharacterLab/Selection.h"

#include <cstdint>
#include <optional>
#include <vector>

// Herramientas de dibujo sin interfaz.
namespace AeCharacterLab {
  enum class Tool { Pencil, Eraser, Fill, Line, Rectangle, Ellipse, Picker, SelectRectangle, SelectLasso, Move };

  class Painter {
  private:
    Tool tool_ = Tool::Pencil;
    int brush_ = 1; // lado del pincel cuadrado del lápiz y del borrador
    bool filled_ = false; // rectángulo y elipse llenos
    Rgba primary_{0, 0, 0, 255}; // botón izquierdo
    Rgba secondary_{255, 255, 255, 255}; // botón derecho
    bool pressed_ = false;
    bool secondaryButton_ = false; // el trazo en curso usa el color secundario
    Point start_; // donde empezó el arrastre
    Point last_; // último punto para unir sin huecos
    std::vector<Point> preview_; // línea o forma antes de soltar, con sus reflejos
    std::vector<Point> lasso_; // el trazo del lazo mientras se dibuja
    std::optional<Selection> selection_;
    std::optional<Floating> floating_;
    bool lifted_ = false; // cancelar devuelve el flotante a la capa
    const char *stampLabel_ = nullptr; // paso al asentar un pegado o duplicado
    Point grab_; // desplazamiento del puntero dentro del flotante al agarrarlo
    std::optional<Floating> clipboard_; // vive mientras el editor esté abierto, también entre dibujos
    std::uint64_t serial_ = 0; // sube con cada cambio de vista previa, selección o flotante

    void Changed() { ++serial_; }
    Rgba StrokeColor() const;
    std::vector<Point> Shape(Point from, Point to, const Symmetry &symmetry) const; // la línea o la forma, con sus reflejos
    void Stroke(DrawingDocument &document, Point from, Point to); // lápiz o borrador entre dos puntos
    bool LiftSelection(DrawingDocument &document, const char *label); // levanta lo elegido de la capa activa a un flotante

  public:
    Tool Current() const { return tool_; }
    void Use(Tool tool, DrawingDocument *document); // cambiar de herramienta asienta antes el flotante
    int Brush() const { return brush_; }
    void SetBrush(int size);
    bool Filled() const { return filled_; }
    void SetFilled(bool filled) { filled_ = filled; }
    Rgba Primary() const { return primary_; }
    Rgba Secondary() const { return secondary_; }
    void SetPrimary(Rgba color) { primary_ = color; }
    void SetSecondary(Rgba color) { secondary_ = color; }
    void SwapColors();

    void Press(DrawingDocument &document, Point at, bool secondary);
    void Drag(DrawingDocument &document, Point at);
    void Release(DrawingDocument &document, Point at);
    bool Pressed() const { return pressed_; }
    bool Busy() const { return pressed_ || floating_.has_value(); } // deshacer primero cancela lo que esté a medias

    bool SelectAll(const DrawingDocument &document);
    void Deselect(DrawingDocument &document); // asienta el flotante y quita la selección
    bool Copy(const DrawingDocument &document); // lo elegido al portapapeles
    bool Cut(DrawingDocument &document);
    bool Paste(DrawingDocument &document); // flotante en su sitio hasta Commit
    bool Duplicate(DrawingDocument &document); // copia lo elegido a un flotante
    bool Delete(DrawingDocument &document); // borra lo elegido de la capa, o tira el flotante
    bool TransformSelection(DrawingDocument &document, Transform transform); // sin selección, la capa entera
    bool Commit(DrawingDocument &document); // asienta el flotante en la capa activa
    void Cancel(DrawingDocument &document); // Esc suelta la forma o devuelve el flotante
    void Forget(); // otro dibujo, solo queda el portapapeles

    const std::vector<Point> &Preview() const { return preview_; }
    Rgba PreviewColor() const { return StrokeColor(); }
    const std::vector<Point> &LassoPath() const { return lasso_; }
    const std::optional<Selection> &CurrentSelection() const { return selection_; }
    const std::optional<Floating> &CurrentFloating() const { return floating_; }
    bool HasClipboard() const { return clipboard_.has_value(); }
    std::uint64_t Serial() const { return serial_; }
  };
} // namespace AeCharacterLab
