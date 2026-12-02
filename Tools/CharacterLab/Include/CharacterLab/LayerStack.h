#pragma once

#include "CharacterLab/Bitmap.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Capas de un dibujo y su composición.
namespace AeCharacterLab {
  using LayerId = std::uint32_t; // estable en el dibujo, 0 es ninguna

  struct Layer {
    LayerId id = 0;
    std::string name;
    bool visible = true;
    bool locked = false; // no se pinta, no se borra ni se elimina
    int opacity = 100; // 0–100
    std::shared_ptr<const Bitmap> pixels; // compartida con el historial hasta que alguien pinta en ella
  };

  // Capas de abajo arriba con imágenes compartidas.
  class LayerStack {
  private:
    int width_ = 0;
    int height_ = 0;
    std::vector<Layer> layers_;
    LayerId nextId_ = 1;

    Layer *FindMutable(LayerId id);

  public:
    LayerStack() = default;
    LayerStack(int width, int height);

    int Width() const { return width_; }
    int Height() const { return height_; }
    const std::vector<Layer> &Layers() const { return layers_; }
    std::size_t Count() const { return layers_.size(); }
    const Layer *Find(LayerId id) const; // nullptr si no existe
    std::optional<std::size_t> IndexOf(LayerId id) const;

    LayerId Insert(std::size_t index, std::string name); // capa transparente en esa posición
    LayerId Duplicate(LayerId id, std::string name); // copia justo encima, 0 si no existe
    LayerId Restore(Layer header, Bitmap pixels); // capa leída con su ID, 0 si estaba
    bool Remove(LayerId id);
    bool Move(LayerId id, std::size_t index); // false si no existe o ya estaba ahí
    bool Rename(LayerId id, std::string name);
    bool SetVisible(LayerId id, bool visible);
    bool SetLocked(LayerId id, bool locked);
    bool SetOpacity(LayerId id, int opacity); // se recorta a 0–100
    Bitmap *Pixels(LayerId id); // para pintar, copia si se comparte

    Bitmap Composite() const; // las capas visibles, de abajo arriba, con su opacidad
  };
} // namespace AeCharacterLab
