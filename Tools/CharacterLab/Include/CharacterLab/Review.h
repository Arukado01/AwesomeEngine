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

// Revisión visual de animaciones sin ventana.
namespace AeCharacterLab {
  inline constexpr int MAX_REVIEW_SCALE = 8; // ampliación máxima de una hoja de contacto

  // Páginas del catálogo descodificadas una vez.
  class PageImages {
  private:
    std::filesystem::path content_;
    std::map<std::size_t, Bitmap> pages_;

  public:
    explicit PageImages(std::filesystem::path content) : content_(std::move(content)) {}
    const Bitmap *Page(const CharacterCatalog2D &catalog, std::size_t page, std::string &problem); // nullptr y la causa si no se puede leer
  };

  // Compone un cuadro con las piezas de reserva.
  std::optional<Bitmap> ComposeFrame(const std::shared_ptr<const CharacterCatalog2D> &catalog, PageImages &pages, std::string_view definition, std::string_view action,
                                     CharacterView view, int frame, std::string &problem);

  // Hoja de contacto de una acción a escala 1 a 8.
  std::optional<Bitmap> ContactSheet(const std::shared_ptr<const CharacterCatalog2D> &catalog, const std::filesystem::path &content, std::string_view definition,
                                     std::string_view action, CharacterView view, int scale, std::string &problem);

  // Apila dos hojas, la anterior arriba.
  Bitmap StackSheets(const Bitmap &before, const Bitmap &after);

  // Resultado de cada avance del reloj.
  struct SampledStep {
    int frame = 0;
    std::vector<std::string> marks; // las de entrada salen con el primer avance
    bool finished = false;

    bool operator==(const SampledStep &) const = default;
  };
  // Reloj del runtime con un clip, igual que en el juego.
  class ClipPlayer {
  private:
    AnimationManager animations_;
    AnimationHandle handle_ = INVALID_ANIMATION;
    CharacterClip2D clip_;
    std::vector<std::string> pending_; // marcas emitidas que aún no se han recogido

  public:
    ClipPlayer() = default;
    // No se copia porque el reloj apunta a él.
    ClipPlayer(const ClipPlayer &) = delete;
    ClipPlayer &operator=(const ClipPlayer &) = delete;

    bool Start(const CharacterClip2D &clip); // desde el primer cuadro, false si no se puede
    void Stop();
    bool Started() const { return handle_ != INVALID_ANIMATION; }
    const CharacterClip2D &Clip() const { return clip_; }
    SampledStep Advance(float seconds); // avanza y recoge cuadro y marcas
  };

  std::vector<SampledStep> SampleClip(const CharacterClip2D &clip, const std::vector<float> &steps);
} // namespace AeCharacterLab
