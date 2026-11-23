#include "CharacterLab/LayerStack.h"

#include <algorithm>
#include <utility>

namespace AeCharacterLab {
  LayerStack::LayerStack(int width, int height) : width_(std::max(width, 0)), height_(std::max(height, 0)) {}

  Layer *LayerStack::FindMutable(LayerId id) {
    const auto found = std::ranges::find(layers_, id, &Layer::id);
    return found == layers_.end() ? nullptr : &*found;
  }

  const Layer *LayerStack::Find(LayerId id) const {
    const auto found = std::ranges::find(layers_, id, &Layer::id);
    return found == layers_.end() ? nullptr : &*found;
  }

  std::optional<std::size_t> LayerStack::IndexOf(LayerId id) const {
    const auto found = std::ranges::find(layers_, id, &Layer::id);
    if (found == layers_.end()) {
      return std::nullopt;
    }
    return static_cast<std::size_t>(found - layers_.begin());
  }

  LayerId LayerStack::Insert(std::size_t index, std::string name) {
    Layer layer;
    layer.id = nextId_++;
    layer.name = std::move(name);
    layer.pixels = std::make_shared<Bitmap>(width_, height_); // siempre un objeto no constante: Pixels() puede escribir en él
    const std::size_t at = std::min(index, layers_.size());
    layers_.insert(layers_.begin() + static_cast<std::ptrdiff_t>(at), std::move(layer));
    return layers_[at].id;
  }

  LayerId LayerStack::Duplicate(LayerId id, std::string name) {
    const std::optional<std::size_t> index = IndexOf(id);
    if (!index) {
      return 0;
    }
    Layer copy = layers_[*index]; // comparte la imagen: la primera pincelada en cualquiera de las dos la separa
    copy.id = nextId_++;
    copy.name = std::move(name);
    layers_.insert(layers_.begin() + static_cast<std::ptrdiff_t>(*index + 1), std::move(copy));
    return layers_[*index + 1].id;
  }

  LayerId LayerStack::Restore(Layer header, Bitmap pixels) {
    if (header.id == 0 || Find(header.id) != nullptr) {
      return 0;
    }
    header.pixels = std::make_shared<Bitmap>(std::move(pixels));
    nextId_ = std::max(nextId_, header.id + 1);
    layers_.push_back(std::move(header));
    return layers_.back().id;
  }

  bool LayerStack::Remove(LayerId id) {
    const std::optional<std::size_t> index = IndexOf(id);
    if (!index) {
      return false;
    }
    layers_.erase(layers_.begin() + static_cast<std::ptrdiff_t>(*index));
    return true;
  }

  bool LayerStack::Move(LayerId id, std::size_t index) {
    const std::optional<std::size_t> from = IndexOf(id);
    if (!from || layers_.empty()) {
      return false;
    }
    const std::size_t to = std::min(index, layers_.size() - 1);
    if (to == *from) {
      return false;
    }
    Layer layer = std::move(layers_[*from]);
    layers_.erase(layers_.begin() + static_cast<std::ptrdiff_t>(*from));
    layers_.insert(layers_.begin() + static_cast<std::ptrdiff_t>(to), std::move(layer));
    return true;
  }

  bool LayerStack::Rename(LayerId id, std::string name) {
    Layer *layer = FindMutable(id);
    if (layer == nullptr || layer->name == name) {
      return false;
    }
    layer->name = std::move(name);
    return true;
  }

  bool LayerStack::SetVisible(LayerId id, bool visible) {
    Layer *layer = FindMutable(id);
    if (layer == nullptr || layer->visible == visible) {
      return false;
    }
    layer->visible = visible;
    return true;
  }

  bool LayerStack::SetLocked(LayerId id, bool locked) {
    Layer *layer = FindMutable(id);
    if (layer == nullptr || layer->locked == locked) {
      return false;
    }
    layer->locked = locked;
    return true;
  }

  bool LayerStack::SetOpacity(LayerId id, int opacity) {
    Layer *layer = FindMutable(id);
    const int level = std::clamp(opacity, 0, 100);
    if (layer == nullptr || layer->opacity == level) {
      return false;
    }
    layer->opacity = level;
    return true;
  }

  Bitmap *LayerStack::Pixels(LayerId id) {
    Layer *layer = FindMutable(id);
    if (layer == nullptr) {
      return nullptr;
    }
    if (!layer->pixels || layer->pixels.use_count() > 1) {
      // Copia propia antes de escribir: el historial y las capas duplicadas conservan la imagen anterior.
      layer->pixels = std::make_shared<Bitmap>(layer->pixels ? *layer->pixels : Bitmap(width_, height_));
    }
    // Toda imagen de una capa se crea como Bitmap no constante (Insert, Restore y esta copia): escribir en ella es válido.
    return const_cast<Bitmap *>(layer->pixels.get());
  }

  Bitmap LayerStack::Composite() const {
    Bitmap result(width_, height_);
    Rgba *out = result.Data();
    for (const Layer &layer : layers_) {
      if (!layer.visible || layer.opacity == 0 || !layer.pixels) {
        continue;
      }
      const std::vector<Rgba> &source = layer.pixels->Pixels();
      const std::size_t count = std::min(source.size(), result.Pixels().size()); // el documento ya exige el mismo tamaño
      for (std::size_t i = 0; i < count; ++i) {
        out[i] = Over(out[i], source[i], layer.opacity);
      }
    }
    return result;
  }
} // namespace AeCharacterLab
