#pragma once

#include "CharacterLab/Bitmap.h"
#include "CharacterLab/LayerStack.h"
#include "CharacterLab/Raster.h"
#include "CharacterLab/Selection.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// Documento de dibujo de CharacterLab (Docs 04 §9.2): lienzo, capas, eje de simetría e historial de la sesión.
namespace AeCharacterLab {
  // Límites v1 (04 §9.3): acotan la memoria del historial, que guarda una imagen por paso que pinta.
  inline constexpr int MAX_SIDE = 512; // ancho y alto máximos del lienzo, en píxeles
  inline constexpr std::size_t MAX_LAYERS = 32;
  inline constexpr std::size_t HISTORY_DEPTH = 64; // pasos que se pueden deshacer
  inline constexpr std::size_t MAX_NAME_BYTES = 64; // nombre de una capa, en bytes UTF-8

  // Espejo del dibujo (04 §9.1). Los ejes van en medios píxeles: caen sobre una columna o entre dos.
  struct Symmetry {
    bool horizontal = false; // refleja de izquierda a derecha sobre la vertical x = axisX2 / 2
    bool vertical = false; // refleja de arriba abajo sobre la horizontal y = axisY2 / 2
    int axisX2 = 0; // 0..2 × ancho
    int axisY2 = 0; // 0..2 × alto

    bool operator==(const Symmetry &) const = default;
  };

  bool ValidLayerName(std::string_view name); // 1–64 bytes de UTF-8 válido, sin caracteres de control

  class DrawingDocument {
  public:
    // Lo que deshace un paso: copiarlo es barato porque las capas comparten sus imágenes.
    struct State {
      LayerStack layers;
      LayerId active = 0; // la capa donde se pinta
      Symmetry symmetry;
    };

  private:
    struct Step {
      std::string label; // nombre visible del paso: «Nueva capa», «Opacidad»...
      State state; // el estado que devuelve deshacerlo (o rehacerlo)
    };

    State state_;
    std::deque<Step> undo_; // del más antiguo al más reciente
    std::deque<Step> redo_;
    std::optional<Step> open_; // transacción abierta: su nombre y el estado de partida
    bool openChanged_ = false; // algo cambió dentro de la transacción abierta
    std::uint64_t revision_ = 0; // sube con cada cambio visible, también al deshacer

    explicit DrawingDocument(State state) : state_(std::move(state)) {}
    bool Action(std::string_view label, const std::function<bool()> &change); // un paso, o parte de la transacción abierta

  public:
    // Lienzo nuevo con una capa «Fondo» transparente y el espejo centrado; vacío y la causa si el tamaño no vale.
    static std::optional<DrawingDocument> Create(int width, int height, std::string &problem);
    // Documento leído de un archivo: comprueba tamaños, IDs, nombres, opacidades, la capa activa y el eje.
    static std::optional<DrawingDocument> FromState(State state, std::string &problem);

    int Width() const { return state_.layers.Width(); }
    int Height() const { return state_.layers.Height(); }
    const LayerStack &Layers() const { return state_.layers; }
    LayerId Active() const { return state_.active; }
    const Layer *ActiveLayer() const { return state_.layers.Find(state_.active); }
    const Symmetry &Mirror() const { return state_.symmetry; }
    std::uint64_t Revision() const { return revision_; }
    Bitmap Composite() const { return state_.layers.Composite(); }

    // Acciones del autor. Cada una es un paso del historial; false si no cambió nada, y entonces no deja paso.
    bool AddLayer(std::string name); // encima de la activa, que pasa a ser la nueva
    bool DuplicateLayer(LayerId id, std::string name); // la copia queda encima y pasa a ser la activa
    bool RemoveLayer(LayerId id); // nunca la última ni una bloqueada; la activa pasa a la de debajo
    bool MoveLayer(LayerId id, std::size_t index); // 0 es el fondo
    bool RenameLayer(LayerId id, std::string name);
    bool SetLayerVisible(LayerId id, bool visible);
    bool SetLayerLocked(LayerId id, bool locked);
    bool SetLayerOpacity(LayerId id, int opacity);
    bool SetSymmetry(const Symmetry &symmetry);
    bool Paint(int x, int y, Rgba color); // un píxel de la capa activa; nunca en una bloqueada
    bool PaintPoints(const std::vector<Point> &points, Rgba color); // varios a la vez, un solo paso; fuera del lienzo no cuenta
    bool Stamp(const Floating &floating); // asienta un flotante en la capa activa: su alfa sustituye y lo vacío no borra
    bool AddLayerFrom(std::string name, const Bitmap &pixels, Point origin); // capa nueva con una imagen, recortada al lienzo
    bool SelectLayer(LayerId id); // elegir la capa activa no es un paso del historial

    bool CanAddLayer() const { return state_.layers.Count() < MAX_LAYERS; }
    bool CanRemoveLayer(LayerId id) const;
    bool CanPaint() const; // la capa activa existe y no está bloqueada

    // Transacción: lo que pase entre Begin y End es un solo paso (una pincelada, arrastrar la opacidad).
    void Begin(std::string label); // dentro de otra transacción no abre una nueva
    void End(); // sin cambios no deja paso
    void Rollback(); // vuelve al estado del Begin sin dejar paso: cancelar un arrastre o un flotante con Esc
    void Relabel(std::string label); // otro nombre para la transacción abierta: lo levantado que acaba borrado
    bool InTransaction() const { return open_.has_value(); }

    bool CanUndo() const { return !undo_.empty() || openChanged_; }
    bool CanRedo() const { return !redo_.empty() && !openChanged_; }
    bool Undo(); // cierra antes la transacción abierta
    bool Redo();
    std::string UndoLabel() const; // vacío si no hay nada que deshacer
    std::string RedoLabel() const;
    std::size_t UndoSteps() const { return undo_.size(); }
    std::size_t RedoSteps() const { return redo_.size(); }
  };
} // namespace AeCharacterLab
