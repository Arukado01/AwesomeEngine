#pragma once

#include "CharacterLab/Bitmap.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Capas de un dibujo (Docs 04 §9.1): orden, visibilidad, bloqueo y opacidad, y su composición en una sola imagen.
namespace AeCharacterLab {
  using LayerId = std::uint32_t; // estable dentro del dibujo; 0 no es ninguna capa

  struct Layer {
    LayerId id = 0;
    std::string name;
    bool visible = true;
    bool locked = false; // no se pinta, no se borra ni se elimina
    int opacity = 100; // 0–100
    std::shared_ptr<const Bitmap> pixels; // compartida con el historial hasta que alguien pinta en ella
  };

  // De abajo arriba: la capa 0 es el fondo y la última queda delante, como el orden de fragmentos del catálogo (04 §4).
  // Copiarla es barato: las imágenes se comparten y solo se duplica la que se pinta.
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

    LayerId Insert(std::size_t index, std::string name); // capa transparente en esa posición (o arriba del todo); su ID
    LayerId Duplicate(LayerId id, std::string name); // la copia queda justo encima; 0 si no existe
    LayerId Restore(Layer header, Bitmap pixels); // capa leída de un archivo, con su ID; 0 si el ID ya estaba
    bool Remove(LayerId id);
    bool Move(LayerId id, std::size_t index); // false si no existe o ya estaba ahí
    bool Rename(LayerId id, std::string name);
    bool SetVisible(LayerId id, bool visible);
    bool SetLocked(LayerId id, bool locked);
    bool SetOpacity(LayerId id, int opacity); // se recorta a 0–100
    Bitmap *Pixels(LayerId id); // para pintar: copia antes la imagen si el historial la comparte; nullptr si no existe

    Bitmap Composite() const; // las capas visibles, de abajo arriba, con su opacidad
  };
} // namespace AeCharacterLab
