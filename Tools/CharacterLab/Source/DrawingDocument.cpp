#include "CharacterLab/DrawingDocument.h"
#include "CharacterLab/Strings.h"

#include <algorithm>
#include <set>
#include <utility>

namespace AeCharacterLab {
  namespace {
    // UTF-8 bien formado (sin formas largas ni sustitutos) y sin controles C0, DEL ni C1.
    bool PrintableUtf8(std::string_view text) {
      static constexpr std::uint32_t SHORTEST[] = {0, 0, 0x80, 0x800, 0x10000}; // menor código válido para cada longitud
      std::size_t i = 0;
      while (i < text.size()) {
        const auto lead = static_cast<unsigned char>(text[i]);
        std::uint32_t code = 0;
        std::size_t length = 0;
        if (lead < 0x80) {
          code = lead;
          length = 1;
        } else if ((lead & 0xE0) == 0xC0) {
          code = lead & 0x1Fu;
          length = 2;
        } else if ((lead & 0xF0) == 0xE0) {
          code = lead & 0x0Fu;
          length = 3;
        } else if ((lead & 0xF8) == 0xF0) {
          code = lead & 0x07u;
          length = 4;
        } else {
          return false;
        }
        if (i + length > text.size()) {
          return false;
        }
        for (std::size_t k = 1; k < length; ++k) {
          const auto next = static_cast<unsigned char>(text[i + k]);
          if ((next & 0xC0) != 0x80) {
            return false;
          }
          code = (code << 6) | (next & 0x3Fu);
        }
        if (code < SHORTEST[length] || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
          return false;
        }
        if (code < 0x20 || code == 0x7F || (code >= 0x80 && code < 0xA0)) {
          return false;
        }
        i += length;
      }
      return true;
    }

    std::string Size(int width, int height) { return std::to_string(width) + "x" + std::to_string(height); }

    bool ValidSide(int side) { return side >= 1 && side <= MAX_SIDE; }
  } // namespace

  bool ValidLayerName(std::string_view name) { return !name.empty() && name.size() <= MAX_NAME_BYTES && PrintableUtf8(name); }

  std::optional<DrawingDocument> DrawingDocument::Create(int width, int height, std::string &problem) {
    if (!ValidSide(width) || !ValidSide(height)) {
      problem = "the canvas must be between 1x1 and " + Size(MAX_SIDE, MAX_SIDE) + " pixels, not " + Size(width, height);
      return std::nullopt;
    }
    State state;
    state.layers = LayerStack(width, height);
    state.active = state.layers.Insert(0, Strings::LAYER_BACKGROUND);
    state.symmetry = Symmetry{false, false, width, height}; // el espejo nace en el centro del lienzo
    return DrawingDocument(std::move(state));
  }

  std::optional<DrawingDocument> DrawingDocument::FromState(State state, std::string &problem) {
    const int width = state.layers.Width();
    const int height = state.layers.Height();
    if (!ValidSide(width) || !ValidSide(height)) {
      problem = "the canvas must be between 1x1 and " + Size(MAX_SIDE, MAX_SIDE) + " pixels, not " + Size(width, height);
      return std::nullopt;
    }
    const std::vector<Layer> &layers = state.layers.Layers();
    if (layers.empty() || layers.size() > MAX_LAYERS) {
      problem = "a drawing has between 1 and " + std::to_string(MAX_LAYERS) + " layers, not " + std::to_string(layers.size());
      return std::nullopt;
    }
    std::set<LayerId> seen;
    for (const Layer &layer : layers) {
      const std::string which = "layer " + std::to_string(layer.id);
      if (layer.id == 0 || !seen.insert(layer.id).second) {
        problem = which + ": layer ids are unique and start at 1";
        return std::nullopt;
      }
      if (!ValidLayerName(layer.name)) {
        problem = which + ": the name must be 1 to " + std::to_string(MAX_NAME_BYTES) + " bytes of printable UTF-8";
        return std::nullopt;
      }
      if (layer.opacity < 0 || layer.opacity > 100) {
        problem = which + ": opacity " + std::to_string(layer.opacity) + " is outside 0-100";
        return std::nullopt;
      }
      if (!layer.pixels || layer.pixels->Width() != width || layer.pixels->Height() != height) {
        const std::string actual = layer.pixels ? Size(layer.pixels->Width(), layer.pixels->Height()) : "missing";
        problem = which + ": its image is " + actual + ", not the canvas " + Size(width, height);
        return std::nullopt;
      }
    }
    if (state.layers.Find(state.active) == nullptr) {
      problem = "the active layer " + std::to_string(state.active) + " does not exist";
      return std::nullopt;
    }
    const Symmetry &mirror = state.symmetry;
    if (mirror.axisX2 < 0 || mirror.axisX2 > 2 * width || mirror.axisY2 < 0 || mirror.axisY2 > 2 * height) {
      problem = "the symmetry axes must lie on the canvas: axisX2 0-" + std::to_string(2 * width) + ", axisY2 0-" + std::to_string(2 * height);
      return std::nullopt;
    }
    return DrawingDocument(std::move(state));
  }

  bool DrawingDocument::Action(std::string_view label, const std::function<bool()> &change) {
    const bool own = !open_;
    if (own) {
      Begin(std::string(label));
    }
    const bool changed = change();
    if (changed) {
      openChanged_ = true;
      ++revision_;
    }
    if (own) {
      End();
    }
    return changed;
  }

  void DrawingDocument::Begin(std::string label) {
    if (open_) {
      return; // las transacciones no se anidan: la de fuera reúne todo
    }
    open_ = Step{std::move(label), state_};
    openChanged_ = false;
  }

  void DrawingDocument::End() {
    if (!open_) {
      return;
    }
    if (openChanged_) {
      undo_.push_back(std::move(*open_));
      while (undo_.size() > HISTORY_DEPTH) {
        undo_.pop_front(); // el paso más antiguo se olvida: la memoria del historial queda acotada
      }
      redo_.clear(); // un cambio nuevo descarta lo que se podía rehacer
    }
    open_.reset();
    openChanged_ = false;
  }

  bool DrawingDocument::Undo() {
    End();
    if (undo_.empty()) {
      return false;
    }
    Step step = std::move(undo_.back());
    undo_.pop_back();
    redo_.push_back(Step{step.label, std::move(state_)});
    state_ = std::move(step.state);
    ++revision_;
    return true;
  }

  bool DrawingDocument::Redo() {
    End();
    if (redo_.empty()) {
      return false;
    }
    Step step = std::move(redo_.back());
    redo_.pop_back();
    undo_.push_back(Step{step.label, std::move(state_)});
    while (undo_.size() > HISTORY_DEPTH) {
      undo_.pop_front();
    }
    state_ = std::move(step.state);
    ++revision_;
    return true;
  }

  std::string DrawingDocument::UndoLabel() const {
    if (open_ && openChanged_) {
      return open_->label;
    }
    return undo_.empty() ? std::string() : undo_.back().label;
  }

  std::string DrawingDocument::RedoLabel() const { return redo_.empty() || openChanged_ ? std::string() : redo_.back().label; }

  bool DrawingDocument::CanRemoveLayer(LayerId id) const {
    const Layer *layer = state_.layers.Find(id);
    return layer != nullptr && !layer->locked && state_.layers.Count() > 1;
  }

  bool DrawingDocument::CanPaint() const {
    const Layer *layer = ActiveLayer();
    return layer != nullptr && !layer->locked;
  }

  bool DrawingDocument::AddLayer(std::string name) {
    if (!CanAddLayer() || !ValidLayerName(name)) {
      return false;
    }
    return Action(Strings::STEP_ADD_LAYER, [&] {
      const std::optional<std::size_t> active = state_.layers.IndexOf(state_.active);
      const std::size_t above = active ? *active + 1 : state_.layers.Count();
      state_.active = state_.layers.Insert(above, std::move(name));
      return true;
    });
  }

  bool DrawingDocument::DuplicateLayer(LayerId id, std::string name) {
    if (!CanAddLayer() || !ValidLayerName(name) || state_.layers.Find(id) == nullptr) {
      return false;
    }
    return Action(Strings::STEP_DUPLICATE_LAYER, [&] {
      state_.active = state_.layers.Duplicate(id, std::move(name));
      return true;
    });
  }

  bool DrawingDocument::RemoveLayer(LayerId id) {
    if (!CanRemoveLayer(id)) {
      return false;
    }
    return Action(Strings::STEP_REMOVE_LAYER, [&] {
      const std::size_t index = *state_.layers.IndexOf(id);
      state_.layers.Remove(id);
      if (state_.active == id) {
        state_.active = state_.layers.Layers()[index > 0 ? index - 1 : 0].id; // la de debajo, o la nueva del fondo
      }
      return true;
    });
  }

  bool DrawingDocument::MoveLayer(LayerId id, std::size_t index) {
    return Action(Strings::STEP_MOVE_LAYER, [&] { return state_.layers.Move(id, index); });
  }

  bool DrawingDocument::RenameLayer(LayerId id, std::string name) {
    if (!ValidLayerName(name)) {
      return false;
    }
    return Action(Strings::STEP_RENAME_LAYER, [&] { return state_.layers.Rename(id, std::move(name)); });
  }

  bool DrawingDocument::SetLayerVisible(LayerId id, bool visible) {
    return Action(Strings::STEP_SHOW_LAYER, [&] { return state_.layers.SetVisible(id, visible); });
  }

  bool DrawingDocument::SetLayerLocked(LayerId id, bool locked) {
    return Action(Strings::STEP_LOCK_LAYER, [&] { return state_.layers.SetLocked(id, locked); });
  }

  bool DrawingDocument::SetLayerOpacity(LayerId id, int opacity) {
    return Action(Strings::STEP_LAYER_OPACITY, [&] { return state_.layers.SetOpacity(id, opacity); });
  }

  bool DrawingDocument::SetSymmetry(const Symmetry &symmetry) {
    if (symmetry.axisX2 < 0 || symmetry.axisX2 > 2 * Width() || symmetry.axisY2 < 0 || symmetry.axisY2 > 2 * Height()) {
      return false;
    }
    return Action(Strings::STEP_SYMMETRY, [&] {
      if (state_.symmetry == symmetry) {
        return false;
      }
      state_.symmetry = symmetry;
      return true;
    });
  }

  bool DrawingDocument::Paint(int x, int y, Rgba color) { return PaintPoints({Point{x, y}}, color); }

  bool DrawingDocument::PaintPoints(const std::vector<Point> &points, Rgba color) {
    const Layer *layer = ActiveLayer();
    if (!CanPaint() || !layer->pixels) {
      return false;
    }
    const Bitmap &current = *layer->pixels;
    if (std::ranges::none_of(points, [&](Point point) { return current.Contains(point.x, point.y) && current.At(point.x, point.y) != color; })) {
      return false; // sin cambio no se copia la imagen ni se abre paso
    }
    return Action(Strings::STEP_PAINT, [&] {
      Bitmap *pixels = state_.layers.Pixels(state_.active);
      bool changed = false;
      for (const Point point : points) {
        changed = pixels->Set(point.x, point.y, color) || changed;
      }
      return changed;
    });
  }

  bool DrawingDocument::Stamp(const Floating &floating) {
    if (!CanPaint()) {
      return false;
    }
    return Action(Strings::STEP_PASTE, [&] {
      Bitmap *pixels = state_.layers.Pixels(state_.active);
      bool changed = false;
      for (int y = 0; y < floating.pixels.Height(); ++y) {
        for (int x = 0; x < floating.pixels.Width(); ++x) {
          const Rgba color = floating.pixels.At(x, y);
          if (color.a > 0) {
            changed = pixels->Set(floating.origin.x + x, floating.origin.y + y, color) || changed;
          }
        }
      }
      return changed;
    });
  }

  bool DrawingDocument::AddLayerFrom(std::string name, const Bitmap &pixels, Point origin) {
    if (!CanAddLayer() || !ValidLayerName(name)) {
      return false;
    }
    return Action(Strings::STEP_IMPORT_LAYER, [&] {
      const std::optional<std::size_t> active = state_.layers.IndexOf(state_.active);
      state_.active = state_.layers.Insert(active ? *active + 1 : state_.layers.Count(), std::move(name));
      Bitmap *target = state_.layers.Pixels(state_.active);
      for (int y = 0; y < pixels.Height(); ++y) {
        for (int x = 0; x < pixels.Width(); ++x) {
          target->Set(origin.x + x, origin.y + y, pixels.At(x, y)); // lo que cae fuera del lienzo se pierde
        }
      }
      return true;
    });
  }

  void DrawingDocument::Rollback() {
    if (!open_) {
      return;
    }
    if (openChanged_) {
      state_ = std::move(open_->state);
      ++revision_;
    }
    open_.reset();
    openChanged_ = false;
  }

  void DrawingDocument::Relabel(std::string label) {
    if (open_) {
      open_->label = std::move(label);
    }
  }

  bool DrawingDocument::SelectLayer(LayerId id) {
    if (state_.active == id || state_.layers.Find(id) == nullptr) {
      return false;
    }
    state_.active = id;
    ++revision_; // se guarda con el dibujo, pero no se deshace
    return true;
  }
} // namespace AeCharacterLab
