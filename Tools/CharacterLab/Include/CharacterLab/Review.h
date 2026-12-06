#pragma once

#include "CharacterLab/Bitmap.h"
#include "Graphics/Characters/CharacterCatalog2D.h"
#include "Managers/AnimationManager.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Revisión visual de las animaciones (Docs 04 §18, 5E.2): cada cuadro de una acción compuesto por el motor sin ventana, la hoja de contacto,
// que los pone en fila, y la secuencia que da el reloj del runtime, que es la que reproduce el editor (04 §13.1).
namespace AeCharacterLab {
  inline constexpr int MAX_REVIEW_SCALE = 8; // ampliación máxima de una hoja de contacto

  // Las páginas de un catálogo, decodificadas una vez desde su carpeta Content.
  class PageImages {
  private:
    std::filesystem::path content_;
    std::map<std::size_t, Bitmap> pages_;

  public:
    explicit PageImages(std::filesystem::path content) : content_(std::move(content)) {}
    const Bitmap *Page(const CharacterCatalog2D &catalog, std::size_t page, std::string &problem); // nullptr y la causa si no se puede leer
  };

  // Un cuadro de una acción en una vista, compuesto por el motor con las piezas de reserva de la definición, sobre el lienzo del rig a escala 1.
  std::optional<Bitmap> ComposeFrame(const std::shared_ptr<const CharacterCatalog2D> &catalog, PageImages &pages, std::string_view definition, std::string_view action,
                                     CharacterView view, int frame, std::string &problem);

  // La hoja de contacto de una acción en una vista: todos sus cuadros de izquierda a derecha, con un píxel de separación, a la escala pedida (de 1 a 8).
  std::optional<Bitmap> ContactSheet(const std::shared_ptr<const CharacterCatalog2D> &catalog, const std::filesystem::path &content, std::string_view definition,
                                     std::string_view action, CharacterView view, int scale, std::string &problem);

  // Dos hojas, una encima de otra, para comparar una versión con la anterior: arriba, la de antes.
  Bitmap StackSheets(const Bitmap &before, const Bitmap &after);

  // Lo que da el reloj del runtime tras cada avance de un clip: el cuadro visible, las marcas emitidas en ese avance y si una reproducción única terminó.
  struct SampledStep {
    int frame = 0;
    std::vector<std::string> marks; // las de entrada salen con el primer avance
    bool finished = false;

    bool operator==(const SampledStep &) const = default;
  };
  // El reloj del runtime con un clip (04 §13.1): un animador del AnimationManager con su modo y sus marcas de cruce, como el de un actor del
  // juego. Lo usan la reproducción del panel Rig y SampleClip, así que lo que se ve en el editor es lo que muestrea el juego.
  class ClipPlayer {
  private:
    AnimationManager animations_;
    AnimationHandle handle_ = INVALID_ANIMATION;
    CharacterClip2D clip_;
    std::vector<std::string> pending_; // marcas emitidas que aún no se han recogido

  public:
    ClipPlayer() = default;
    // El reloj llama a este objeto: copiarlo o moverlo lo dejaría apuntando a otro.
    ClipPlayer(const ClipPlayer &) = delete;
    ClipPlayer &operator=(const ClipPlayer &) = delete;

    bool Start(const CharacterClip2D &clip); // desde su primer cuadro, con sus marcas de entrada por salir; false si el clip no se puede reproducir
    void Stop();
    bool Started() const { return handle_ != INVALID_ANIMATION; }
    const CharacterClip2D &Clip() const { return clip_; }
    SampledStep Advance(float seconds); // avanza el reloj y recoge el cuadro visible y las marcas de ese avance
  };

  std::vector<SampledStep> SampleClip(const CharacterClip2D &clip, const std::vector<float> &steps);
} // namespace AeCharacterLab
