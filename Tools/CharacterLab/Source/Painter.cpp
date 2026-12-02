#include "CharacterLab/Painter.h"
#include "CharacterLab/Strings.h"

#include <algorithm>
#include <utility>

namespace AeCharacterLab {
  namespace {
    // Un puntero muy lejos del lienzo no debe recorrer millones de píxeles: se acota a un margen alrededor.
    Point Clamp(Point at, const DrawingDocument &document) {
      return {std::clamp(at.x, -document.Width(), 2 * document.Width()), std::clamp(at.y, -document.Height(), 2 * document.Height())};
    }

    std::vector<Point> Reflect(std::vector<Point> points, const Symmetry &symmetry) {
      if (!symmetry.horizontal && !symmetry.vertical) {
        return points;
      }
      std::vector<Point> all;
      for (const Point point : points) {
        for (const Point reflected : Mirrored(point, symmetry)) {
          all.push_back(reflected);
        }
      }
      return Unique(std::move(all));
    }

    std::vector<Point> SelectedPoints(const Selection &selection) {
      std::vector<Point> points;
      if (const std::optional<Area> bounds = selection.Bounds()) {
        for (int y = bounds->y; y < bounds->y + bounds->height; ++y) {
          for (int x = bounds->x; x < bounds->x + bounds->width; ++x) {
            if (selection.Contains(x, y)) {
              points.push_back({x, y});
            }
          }
        }
      }
      return points;
    }

    Selection Whole(const DrawingDocument &document) {
      return Selection::Rectangle(document.Width(), document.Height(), {0, 0}, {document.Width() - 1, document.Height() - 1});
    }
  } // namespace

  Rgba Painter::StrokeColor() const {
    if (tool_ == Tool::Eraser) {
      return TRANSPARENT_PIXEL;
    }
    return secondaryButton_ ? secondary_ : primary_;
  }

  void Painter::SetBrush(int size) { brush_ = std::clamp(size, 1, MAX_BRUSH); }

  void Painter::SwapColors() { std::swap(primary_, secondary_); }

  void Painter::Use(Tool tool, DrawingDocument *document) {
    if (tool == tool_) {
      return;
    }
    if (document != nullptr) {
      if (pressed_) {
        Cancel(*document);
      }
      (void)Commit(*document);
    }
    tool_ = tool;
    preview_.clear();
    lasso_.clear();
    Changed();
  }

  std::vector<Point> Painter::Shape(Point from, Point to, const Symmetry &symmetry) const {
    std::vector<Point> points;
    if (tool_ == Tool::Line) {
      points = LinePoints(from, to);
    } else if (tool_ == Tool::Rectangle) {
      points = RectanglePoints(from, to, filled_);
    } else if (tool_ == Tool::Ellipse) {
      points = EllipsePoints(from, to, filled_);
    }
    return Reflect(std::move(points), symmetry);
  }

  void Painter::Stroke(DrawingDocument &document, Point from, Point to) {
    std::vector<Point> points;
    for (const Point step : LinePoints(from, to)) {
      for (const Point dab : BrushPoints(step, brush_)) {
        points.push_back(dab);
      }
    }
    (void)document.PaintPoints(Reflect(Unique(std::move(points)), document.Mirror()), StrokeColor());
  }

  bool Painter::LiftSelection(DrawingDocument &document, const char *label) {
    if (!selection_ || selection_->Empty() || !document.CanPaint()) {
      return false;
    }
    Floating lifted = Lift(*document.ActiveLayer()->pixels, *selection_);
    document.Begin(label);
    (void)document.PaintPoints(SelectedPoints(*selection_), TRANSPARENT_PIXEL); // el hueco queda hasta asentar o cancelar
    floating_ = std::move(lifted);
    lifted_ = true;
    Changed();
    return true;
  }

  void Painter::Press(DrawingDocument &document, Point at, bool secondary) {
    if (pressed_) {
      return;
    }
    at = Clamp(at, document);
    secondaryButton_ = secondary;
    switch (tool_) {
    case Tool::Pencil:
    case Tool::Eraser:
      if (!document.CanPaint()) {
        return;
      }
      (void)Commit(document);
      document.Begin(tool_ == Tool::Eraser ? Strings::STEP_ERASE : Strings::STEP_PAINT); // todo el trazo es un paso
      pressed_ = true;
      last_ = at;
      Stroke(document, at, at);
      break;
    case Tool::Fill: {
      if (!document.CanPaint()) {
        return;
      }
      (void)Commit(document);
      const Bitmap &pixels = *document.ActiveLayer()->pixels;
      std::vector<Point> region;
      for (const Point seed : Mirrored(at, document.Mirror())) {
        for (const Point point : FloodRegion(pixels, seed)) {
          region.push_back(point);
        }
      }
      document.Begin(Strings::STEP_FILL);
      (void)document.PaintPoints(Unique(std::move(region)), StrokeColor());
      document.End();
      break;
    }
    case Tool::Line:
    case Tool::Rectangle:
    case Tool::Ellipse:
      if (!document.CanPaint()) {
        return;
      }
      (void)Commit(document);
      pressed_ = true;
      start_ = at;
      preview_ = Shape(start_, at, document.Mirror());
      Changed();
      break;
    case Tool::Picker: {
      // El color visible de ese píxel, con todas las capas: el izquierdo al primario y el derecho al secundario.
      const Bitmap composite = document.Composite();
      if (composite.Contains(at.x, at.y)) {
        (secondary ? secondary_ : primary_) = composite.At(at.x, at.y);
        Changed();
      }
      break;
    }
    case Tool::SelectRectangle:
      (void)Commit(document);
      pressed_ = true;
      start_ = at;
      selection_ = Selection::Rectangle(document.Width(), document.Height(), at, at);
      Changed();
      break;
    case Tool::SelectLasso:
      (void)Commit(document);
      pressed_ = true;
      lasso_ = {at};
      selection_.reset();
      Changed();
      break;
    case Tool::Move:
      if (!floating_) {
        // Sin flotante se levanta lo elegido o, sin selección, lo pintado de la capa activa.
        if (!selection_ || selection_->Empty()) {
          if (!document.CanPaint()) {
            return;
          }
          selection_ = Selection::Opaque(*document.ActiveLayer()->pixels);
        }
        if (!LiftSelection(document, Strings::STEP_MOVE_SELECTION)) {
          return;
        }
      }
      grab_ = {at.x - floating_->origin.x, at.y - floating_->origin.y};
      pressed_ = true;
      break;
    }
  }

  void Painter::Drag(DrawingDocument &document, Point at) {
    if (!pressed_) {
      return;
    }
    at = Clamp(at, document);
    switch (tool_) {
    case Tool::Pencil:
    case Tool::Eraser:
      Stroke(document, last_, at); // une con el punto anterior: un movimiento rápido no deja huecos
      last_ = at;
      break;
    case Tool::Line:
    case Tool::Rectangle:
    case Tool::Ellipse:
      preview_ = Shape(start_, at, document.Mirror());
      Changed();
      break;
    case Tool::SelectRectangle:
      selection_ = Selection::Rectangle(document.Width(), document.Height(), start_, at);
      Changed();
      break;
    case Tool::SelectLasso:
      if (lasso_.empty() || lasso_.back() != at) {
        lasso_.push_back(at);
        Changed();
      }
      break;
    case Tool::Move:
      if (floating_) {
        floating_->origin = {at.x - grab_.x, at.y - grab_.y};
        Changed();
      }
      break;
    case Tool::Fill:
    case Tool::Picker:
      break;
    }
  }

  void Painter::Release(DrawingDocument &document, Point at) {
    if (!pressed_) {
      return;
    }
    Drag(document, at);
    at = Clamp(at, document);
    pressed_ = false;
    switch (tool_) {
    case Tool::Pencil:
    case Tool::Eraser:
      document.End();
      break;
    case Tool::Line:
    case Tool::Rectangle:
    case Tool::Ellipse:
      document.Begin(tool_ == Tool::Line ? Strings::STEP_LINE : tool_ == Tool::Rectangle ? Strings::STEP_RECTANGLE : Strings::STEP_ELLIPSE);
      (void)document.PaintPoints(preview_, StrokeColor());
      document.End();
      preview_.clear();
      Changed();
      break;
    case Tool::SelectRectangle:
      if (start_ == at) {
        selection_.reset(); // un clic sin arrastrar quita la selección
      }
      Changed();
      break;
    case Tool::SelectLasso:
      selection_ = lasso_.size() >= 3 ? std::optional<Selection>(Selection::Lasso(document.Width(), document.Height(), lasso_)) : std::nullopt;
      if (selection_ && selection_->Empty()) {
        selection_.reset();
      }
      lasso_.clear();
      Changed();
      break;
    case Tool::Move:
    case Tool::Fill:
    case Tool::Picker:
      break;
    }
  }

  bool Painter::SelectAll(const DrawingDocument &document) {
    selection_ = Whole(document);
    Changed();
    return true;
  }

  void Painter::Deselect(DrawingDocument &document) {
    (void)Commit(document);
    selection_.reset();
    Changed();
  }

  bool Painter::Copy(const DrawingDocument &document) {
    if (floating_) {
      clipboard_ = floating_;
    } else if (selection_ && !selection_->Empty() && document.ActiveLayer() != nullptr) {
      clipboard_ = Lift(*document.ActiveLayer()->pixels, *selection_);
    } else {
      return false;
    }
    Changed();
    return true;
  }

  bool Painter::Cut(DrawingDocument &document) { return Copy(document) && Delete(document); }

  bool Painter::Paste(DrawingDocument &document) {
    if (!clipboard_) {
      return false;
    }
    (void)Commit(document);
    floating_ = clipboard_; // en el sitio de donde salió, como pide 04 §9.1; se mueve con la herramienta Mover
    lifted_ = false;
    stampLabel_ = Strings::STEP_PASTE;
    tool_ = Tool::Move;
    Changed();
    return true;
  }

  bool Painter::Duplicate(DrawingDocument &document) {
    if (!selection_ || selection_->Empty() || document.ActiveLayer() == nullptr) {
      return false;
    }
    (void)Commit(document);
    floating_ = Lift(*document.ActiveLayer()->pixels, *selection_);
    lifted_ = false;
    stampLabel_ = Strings::STEP_DUPLICATE;
    tool_ = Tool::Move;
    Changed();
    return true;
  }

  bool Painter::Delete(DrawingDocument &document) {
    if (floating_) {
      if (lifted_) {
        document.Relabel(Strings::STEP_DELETE); // lo levantado ya dejó su hueco en la capa: tirarlo es borrarlo
        document.End();
        lifted_ = false;
      }
      floating_.reset();
      Changed();
      return true;
    }
    if (!selection_ || selection_->Empty()) {
      return false;
    }
    document.Begin(Strings::STEP_DELETE);
    const bool changed = document.PaintPoints(SelectedPoints(*selection_), TRANSPARENT_PIXEL);
    document.End();
    Changed();
    return changed;
  }

  bool Painter::TransformSelection(DrawingDocument &document, Transform transform) {
    if (!floating_) {
      if (!document.CanPaint()) {
        return false;
      }
      if (!selection_ || selection_->Empty()) {
        selection_ = Whole(document); // sin selección se transforma la capa entera
      }
      if (!LiftSelection(document, Strings::STEP_TRANSFORM)) {
        return false;
      }
    }
    std::optional<Floating> result = Transformed(*floating_, transform);
    if (!result) {
      return false; // pasaría del tope de un flotante: no cambia nada
    }
    floating_ = std::move(*result);
    tool_ = Tool::Move;
    Changed();
    return true;
  }

  bool Painter::Commit(DrawingDocument &document) {
    if (!floating_) {
      return false;
    }
    const Floating floating = std::move(*floating_);
    floating_.reset();
    if (!lifted_) {
      document.Begin(stampLabel_ != nullptr ? stampLabel_ : Strings::STEP_PASTE); // pegado o duplicado: un paso con su nombre
    }
    (void)document.Stamp(floating); // dentro de la transacción del levantamiento o de la recién abierta
    document.End();
    lifted_ = false;
    Selection placed = Selection::Placed(document.Width(), document.Height(), floating.pixels, floating.origin);
    selection_ = placed.Empty() ? std::nullopt : std::optional<Selection>(std::move(placed)); // la selección pasa a lo asentado
    Changed();
    return true;
  }

  void Painter::Cancel(DrawingDocument &document) {
    if (pressed_) {
      pressed_ = false;
      if (tool_ == Tool::Pencil || tool_ == Tool::Eraser) {
        document.Rollback(); // el trazo a medias desaparece
      }
      preview_.clear();
      lasso_.clear();
    }
    if (floating_) {
      if (lifted_) {
        document.Rollback(); // lo levantado vuelve a su sitio y no deja paso
        lifted_ = false;
      }
      floating_.reset();
    }
    Changed();
  }

  void Painter::Forget() {
    pressed_ = false;
    preview_.clear();
    lasso_.clear();
    selection_.reset();
    floating_.reset();
    lifted_ = false;
    Changed();
  }
} // namespace AeCharacterLab
