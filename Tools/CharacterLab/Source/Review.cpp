#include "CharacterLab/Review.h"

#include "CharacterLab/DrawingFile.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace AeCharacterLab {
  namespace {
    // Pinta un fragmento en un lienzo como lo dibuja el motor a escala 1: su región, reflejada si la vista se refleja, con su tinte.
    void Blit(Bitmap &canvas, const Bitmap &page, const CharacterDrawFragment &fragment) {
      const int left = static_cast<int>(std::lround(fragment.position.x));
      const int top = static_cast<int>(std::lround(fragment.position.y));
      for (int y = 0; y < fragment.rect.height; ++y) {
        for (int x = 0; x < fragment.rect.width; ++x) {
          Rgba source = page.At(fragment.rect.left + x, fragment.rect.top + y);
          if (source.a == 0) {
            continue;
          }
          // El tinte multiplica cada canal, como el sprite del motor.
          source.r = static_cast<std::uint8_t>(source.r * fragment.color.r / 255);
          source.g = static_cast<std::uint8_t>(source.g * fragment.color.g / 255);
          source.b = static_cast<std::uint8_t>(source.b * fragment.color.b / 255);
          source.a = static_cast<std::uint8_t>(source.a * fragment.color.a / 255);
          const int column = left + (fragment.flipped ? fragment.rect.width - 1 - x : x);
          canvas.Set(column, top + y, source.a == 255 ? source : Over(canvas.At(column, top + y), source, 100));
        }
      }
    }

    // Un actor de una definición puesto en una acción y una vista, que se lleva a cada cuadro con el reloj del runtime.
    class Composer {
    private:
      std::shared_ptr<const CharacterCatalog2D> catalog_;
      AnimationManager animations_;
      CharacterSprite2D actor_;
      const CharacterRig2D *rig_ = nullptr;
      const CharacterClip2D *clip_ = nullptr;
      std::string problem_;

    public:
      Composer(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition, std::string_view action, CharacterView view)
          : catalog_(std::move(catalog)), actor_(catalog_, definition, animations_, 1) {
        rig_ = catalog_ ? catalog_->RigOf(definition) : nullptr;
        if (!actor_.Valid() || rig_ == nullptr) {
          problem_ = "the definition '" + std::string(definition) + "' has no 2D rig in this catalog";
          return;
        }
        clip_ = catalog_->ClipOf(*rig_, action);
        if (clip_ == nullptr || !actor_.SetAction(action)) {
          problem_ = "the rig '" + rig_->id + "' has no action '" + std::string(action) + "'";
          return;
        }
        actor_.SetView(view);
        const std::optional<CharacterViewSource> source = actor_.ResolvedView();
        if (!source) {
          problem_ = "the action '" + std::string(action) + "' cannot be drawn in view " + std::string(CharacterViewName(view));
          return;
        }
        // El espejo refleja sobre el lienzo: con los pies donde cae la raíz reflejada, el lienzo queda en su sitio.
        actor_.SetFeet(sf::Vector2f(static_cast<float>(source->mirror ? rig_->canvas.x - rig_->root.x : rig_->root.x), static_cast<float>(rig_->root.y)));
      }

      const std::string &Problem() const { return problem_; }
      int Frames() const { return clip_ != nullptr ? clip_->frames : 0; }
      CharacterPoint Canvas() const { return rig_ != nullptr ? rig_->canvas : CharacterPoint{}; }

      std::optional<Bitmap> Frame(int frame, PageImages &pages, std::string &problem) {
        if (!problem_.empty() || frame < 0 || frame >= Frames()) {
          problem = problem_.empty() ? "the action has no frame " + std::to_string(frame) : problem_;
          return std::nullopt;
        }
        (void)actor_.Restart();
        animations_.AdvanceGroup(1, (static_cast<float>(frame) + 0.5f) / clip_->fps);
        (void)actor_.TakeMarks();
        Bitmap canvas(rig_->canvas.x, rig_->canvas.y);
        for (const CharacterDrawFragment &fragment : actor_.Fragments()) {
          const Bitmap *page = pages.Page(*catalog_, fragment.page, problem);
          if (page == nullptr) {
            return std::nullopt;
          }
          Blit(canvas, *page, fragment);
        }
        return canvas;
      }
    };
  } // namespace

  const Bitmap *PageImages::Page(const CharacterCatalog2D &catalog, std::size_t page, std::string &problem) {
    if (const auto found = pages_.find(page); found != pages_.end()) {
      return &found->second;
    }
    if (page >= catalog.Pages().size()) {
      problem = "the catalog has no page " + std::to_string(page);
      return nullptr;
    }
    const std::string &texture = catalog.Pages()[page].texture;
    std::string reason;
    std::optional<Bitmap> image = ReadPng(content_ / "Textures" / AeProject::Text::PathFromUtf8(texture), reason);
    if (!image) {
      problem = "Textures/" + texture + ": " + reason;
      return nullptr;
    }
    return &pages_.emplace(page, std::move(*image)).first->second;
  }

  std::optional<Bitmap> ComposeFrame(const std::shared_ptr<const CharacterCatalog2D> &catalog, PageImages &pages, std::string_view definition, std::string_view action,
                                     CharacterView view, int frame, std::string &problem) {
    if (!catalog) {
      problem = "there is no catalog to draw";
      return std::nullopt;
    }
    Composer composer(catalog, definition, action, view);
    return composer.Frame(frame, pages, problem);
  }

  std::optional<Bitmap> ContactSheet(const std::shared_ptr<const CharacterCatalog2D> &catalog, const std::filesystem::path &content, std::string_view definition,
                                     std::string_view action, CharacterView view, int scale, std::string &problem) {
    if (!catalog) {
      problem = "there is no catalog to draw";
      return std::nullopt;
    }
    if (scale < 1 || scale > MAX_REVIEW_SCALE) {
      problem = "a contact sheet is drawn at a scale from 1 to " + std::to_string(MAX_REVIEW_SCALE);
      return std::nullopt;
    }
    Composer composer(catalog, definition, action, view);
    if (!composer.Problem().empty()) {
      problem = composer.Problem();
      return std::nullopt;
    }
    PageImages pages(content);
    const CharacterPoint canvas = composer.Canvas();
    const int frames = composer.Frames();
    Bitmap sheet((canvas.x * frames + (frames - 1)) * scale, canvas.y * scale);
    for (int frame = 0; frame < frames; ++frame) {
      const std::optional<Bitmap> drawn = composer.Frame(frame, pages, problem);
      if (!drawn) {
        return std::nullopt;
      }
      const int left = frame * (canvas.x + 1) * scale;
      for (int y = 0; y < canvas.y * scale; ++y) {
        for (int x = 0; x < canvas.x * scale; ++x) {
          sheet.Set(left + x, y, drawn->At(x / scale, y / scale));
        }
      }
    }
    return sheet;
  }

  Bitmap StackSheets(const Bitmap &before, const Bitmap &after) {
    Bitmap stacked(std::max(before.Width(), after.Width()), before.Height() + after.Height() + 1);
    for (int y = 0; y < before.Height(); ++y) {
      for (int x = 0; x < before.Width(); ++x) {
        stacked.Set(x, y, before.At(x, y));
      }
    }
    for (int y = 0; y < after.Height(); ++y) {
      for (int x = 0; x < after.Width(); ++x) {
        stacked.Set(x, before.Height() + 1 + y, after.At(x, y));
      }
    }
    return stacked;
  }

  bool ClipPlayer::Start(const CharacterClip2D &clip) {
    Stop();
    clip_ = clip;
    handle_ = animations_.Create(1);
    pending_ = clip_.entryMarks;
    if (!animations_.Configure(handle_, {0, clip_.frames, clip_.fps}, clip_.loop ? SpritePlaybackMode::Loop : SpritePlaybackMode::Once, [this](int frame) {
          for (const CharacterMark2D &mark : clip_.marks) {
            if (mark.frame == frame) {
              pending_.push_back(mark.id);
            }
          }
        })) {
      Stop();
      return false;
    }
    return true;
  }

  void ClipPlayer::Stop() {
    animations_.Clear();
    handle_ = INVALID_ANIMATION;
    pending_.clear();
  }

  SampledStep ClipPlayer::Advance(float seconds) {
    SampledStep taken;
    if (!Started()) {
      return taken;
    }
    animations_.AdvanceGroup(1, seconds);
    const SpriteAnimator *animator = animations_.Get(handle_);
    taken.frame = animator != nullptr ? animator->CurrentFrame(clip_.frames) : 0;
    taken.marks = std::exchange(pending_, {});
    taken.finished = animator != nullptr && animator->IsFinished();
    return taken;
  }

  std::vector<SampledStep> SampleClip(const CharacterClip2D &clip, const std::vector<float> &steps) {
    std::vector<SampledStep> sampled;
    ClipPlayer player;
    if (!player.Start(clip)) {
      return sampled;
    }
    for (const float step : steps) {
      sampled.push_back(player.Advance(step));
    }
    return sampled;
  }
} // namespace AeCharacterLab
