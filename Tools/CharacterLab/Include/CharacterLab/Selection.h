#pragma once

#include "CharacterLab/Bitmap.h"
#include "CharacterLab/Raster.h"

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

// Selección y contenido flotante del editor de dibujo (Docs 04 §9.1): se elige, se levanta, se mueve, se transforma y se asienta.
namespace AeCharacterLab {
  struct Area {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool operator==(const Area &) const = default;
  };

  // Máscara de los píxeles elegidos del lienzo; vacía, no hay selección.
  class Selection {
  private:
    int width_ = 0;
    int height_ = 0;
    std::vector<std::uint8_t> mask_;

  public:
    Selection() = default;
    Selection(int width, int height);
    static Selection Rectangle(int width, int height, Point corner, Point opposite); // recortado al lienzo
    static Selection Lasso(int width, int height, const std::vector<Point> &path); // el trazo cerrado y lo que encierra (par-impar)
    static Selection Opaque(const Bitmap &image); // los píxeles con alfa: «seleccionar lo pintado» de una capa
    static Selection Placed(int width, int height, const Bitmap &pixels, Point origin); // los píxeles con alfa de un flotante asentado

    int Width() const { return width_; }
    int Height() const { return height_; }
    bool Contains(int x, int y) const;
    bool Empty() const;
    std::optional<Area> Bounds() const;
    std::vector<std::pair<Point, Point>> Outline() const; // bordes de un píxel entre elegido y no elegido, en esquinas de píxel
  };

  // Píxeles levantados o pegados que se mueven antes de asentarse: alfa 0 es «sin píxel» y no borra al asentar.
  struct Floating {
    Bitmap pixels; // del tamaño de su recuadro
    Point origin; // esquina de arriba a la izquierda sobre el lienzo; puede quedar fuera
  };

  enum class Transform { RotateRight, RotateHalf, RotateLeft, FlipHorizontal, FlipVertical, ScaleDouble, ScaleTriple, ScaleHalf };

  inline constexpr int MAX_FLOATING_SIDE = 4 * 512; // un flotante más grande no se escala: acota la memoria

  Bitmap Apply(const Bitmap &image, Transform transform); // giros de 90°, volteos y escalas enteras por el vecino más cercano
  std::optional<Floating> Transformed(const Floating &floating, Transform transform); // conserva su centro; vacío si pasaría del tope
  Floating Lift(const Bitmap &layer, const Selection &selection); // lo elegido de la capa, en el recuadro de la selección
} // namespace AeCharacterLab
