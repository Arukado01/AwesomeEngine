#pragma once

#include "CharacterLab/Bitmap.h"
#include "CharacterLab/Raster.h"

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

// Selección y flotantes del editor de dibujo.
namespace AeCharacterLab {
  struct Area {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool operator==(const Area &) const = default;
  };

  // Máscara de píxeles elegidos, vacía sin selección.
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
    static Selection Opaque(const Bitmap &image); // píxeles con alfa de una capa
    static Selection Placed(int width, int height, const Bitmap &pixels, Point origin); // los píxeles con alfa de un flotante asentado

    int Width() const { return width_; }
    int Height() const { return height_; }
    bool Contains(int x, int y) const;
    bool Empty() const;
    std::optional<Area> Bounds() const;
    std::vector<std::pair<Point, Point>> Outline() const; // bordes de un píxel de la selección
  };

  // Píxeles flotantes, el alfa 0 no borra al asentar.
  struct Floating {
    Bitmap pixels; // del tamaño de su recuadro
    Point origin; // esquina superior izquierda, puede quedar fuera
  };

  enum class Transform { RotateRight, RotateHalf, RotateLeft, FlipHorizontal, FlipVertical, ScaleDouble, ScaleTriple, ScaleHalf };

  inline constexpr int MAX_FLOATING_SIDE = 4 * 512; // tope de lado para acotar memoria

  Bitmap Apply(const Bitmap &image, Transform transform); // giros de 90°, volteos y escalas enteras
  std::optional<Floating> Transformed(const Floating &floating, Transform transform); // conserva el centro, vacío si pasa del tope
  Floating Lift(const Bitmap &layer, const Selection &selection); // lo elegido de la capa
} // namespace AeCharacterLab
