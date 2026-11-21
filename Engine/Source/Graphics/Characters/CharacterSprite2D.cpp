#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/ResourceManager.h"

#include <SFML/Graphics/RenderTarget.hpp>
#include <SFML/Graphics/Sprite.hpp>
#include <SFML/Graphics/Texture.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>

namespace {
  constexpr std::array<CharacterView, 4> FOUR = {CharacterView::N, CharacterView::E, CharacterView::S, CharacterView::W};
  constexpr std::array<CharacterView, 8> EIGHT = {CharacterView::N, CharacterView::NE, CharacterView::E, CharacterView::SE,
                                                  CharacterView::S, CharacterView::SW, CharacterView::W, CharacterView::NW};

  float Normalize(float degrees) {
    const float angle = std::fmod(degrees, 360.f);
    return angle < 0 ? angle + 360.f : angle;
  }

  // Distancia angular sin signo, de 0 a 180 grados.
  float Distance(float a, float b) {
    const float difference = std::fabs(a - b);
    return std::min(difference, 360.f - difference);
  }
} // namespace

CharacterDirectionSelector::CharacterDirectionSelector(int directions, float hysteresis, CharacterView initial)
    : directions_(directions == 8 ? 8 : 4), current_(initial) {
  const float half = 180.f / static_cast<float>(directions_);
  hysteresis_ = std::isfinite(hysteresis) ? std::clamp(hysteresis, 0.f, std::nextafter(half, 0.f)) : 0.f;
}

CharacterView CharacterDirectionSelector::Select(float degrees) {
  if (!std::isfinite(degrees)) {
    return current_;
  }
  const float step = 360.f / static_cast<float>(directions_);
  const float angle = Normalize(degrees);
  // Con historia, el sector anterior se conserva mientras la distancia a su centro sea menor que medio paso más la histéresis.
  if (history_) {
    const auto &views = directions_ == 8 ? std::span<const CharacterView>(EIGHT) : std::span<const CharacterView>(FOUR);
    const auto found = std::ranges::find(views, current_);
    if (found != views.end() && Distance(angle, static_cast<float>(found - views.begin()) * step) < step / 2.f + hysteresis_) {
      return current_;
    }
  }
  // Un empate cae en el sector siguiente en el sentido de las agujas del reloj.
  const int index = static_cast<int>(std::floor((angle + step / 2.f) / step)) % directions_;
  current_ = directions_ == 8 ? EIGHT[static_cast<std::size_t>(index)] : FOUR[static_cast<std::size_t>(index)];
  history_ = true;
  return current_;
}

CharacterView CharacterDirectionSelector::Select(sf::Vector2f heading) {
  if (heading.x == 0.f && heading.y == 0.f) {
    return current_; // sin movimiento se conserva el último rumbo válido
  }
  return Select(std::atan2(heading.x, -heading.y) * 180.f / std::numbers::pi_v<float>);
}

void CharacterDirectionSelector::ForgetHistory() { history_ = false; }

std::shared_ptr<const CharacterAtlas2D> CharacterAtlas2D::Load(std::shared_ptr<const CharacterCatalog2D> catalog, ResourceManager &resources,
                                                               CharacterProblems &problems) {
  if (!catalog) {
    return nullptr;
  }
  const std::size_t before = problems.size();
  auto atlas = std::shared_ptr<CharacterAtlas2D>(new CharacterAtlas2D());
  for (const CharacterPage2D &page : catalog->Pages()) {
    const sf::Texture *texture = resources.FetchTexture(page.texture);
    if (!texture) {
      problems.push_back({"missing-texture", page.catalog, "Textures/" + page.texture, "pages", page.id, "ResourceManager could not load the page"});
    } else if (texture->getSize() != sf::Vector2u(static_cast<unsigned>(page.size.x), static_cast<unsigned>(page.size.y))) {
      problems.push_back({"page-size-mismatch", page.catalog, "Textures/" + page.texture, "pages", page.id, "the loaded texture has another size"});
    }
    atlas->textures_.push_back(texture);
  }
  if (problems.size() != before) {
    return nullptr;
  }
  atlas->catalog_ = std::move(catalog);
  return atlas;
}

const sf::Texture *CharacterAtlas2D::Texture(std::size_t page) const { return page < textures_.size() ? textures_[page] : nullptr; }

// La cola de marcas vive en el montón: el reloj la llena desde AnimationManager sin conocer al actor.
struct CharacterSprite2D::Shared {
  std::vector<CharacterMarkEvent> marks;
  std::uint64_t generation = 0;
};

CharacterSprite2D::CharacterSprite2D(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition, AnimationManager &animations,
                                     AnimationGroup group, std::shared_ptr<const CharacterAtlas2D> atlas)
    : catalog_(std::move(catalog)), atlas_(std::move(atlas)), animations_(animations), shared_(std::make_shared<Shared>()) {
  if (!catalog_ || (atlas_ && &atlas_->Catalog() != catalog_.get())) {
    return;
  }
  CharacterProblems ignored;
  const std::optional<CharacterAppearance> initial = catalog_->Model().DefaultAppearance(definition, ignored);
  rig_ = catalog_->RigOf(definition);
  if (!initial || !rig_) {
    return;
  }
  appearance_ = *initial;
  selector_ = CharacterDirectionSelector(rig_->directions, rig_->hysteresis);
  requested_ = selector_.Current();
  handle_ = animations_.Create(group);
  valid_ = true;
  Rebuild();
}

CharacterSprite2D::~CharacterSprite2D() {
  if (handle_ != INVALID_ANIMATION) {
    animations_.Remove(handle_);
  }
  shared_->marks.clear();
}

void CharacterSprite2D::Rebuild() {
  equipped_.clear();
  art_.clear();
  for (const CharacterResolvedSlot &slot : catalog_->Model().Resolve(appearance_)) {
    const CharacterPart2D *art = catalog_->FindArt(slot.part->id);
    equipped_.push_back({slot.slot, slot.part, art, slot.selection});
    art_.push_back({art, slot.selection->variant});
  }
}

bool CharacterSprite2D::ApplyAppearance(const CharacterAppearance &appearance, CharacterProblems &problems) {
  if (!valid_) {
    return false;
  }
  if (appearance.definition != appearance_.definition) {
    problems.push_back({"definition-change", catalog_->Identity(), "", "definitionId", appearance.definition,
                        "an actor keeps its definition '" + appearance_.definition + "'; create another sprite for another definition"});
    return false;
  }
  std::optional<CharacterAppearance> validated = catalog_->Model().Validate(appearance, problems);
  if (!validated) {
    return false;
  }
  appearance_ = std::move(*validated);
  Rebuild();
  return true;
}

bool CharacterSprite2D::SetAction(std::string_view action, CharacterProblems *problems) {
  if (!valid_) {
    return false;
  }
  if (clip_ && action == action_) {
    return true; // la misma acción sigue: orientar o equipar no reinicia el clip
  }
  const CharacterClip2D *clip = catalog_->ClipOf(*rig_, action);
  if (!clip) {
    if (problems) {
      problems->push_back({"unknown-action", catalog_->Identity(), "", "action", std::string(action), "the rig '" + rig_->id + "' has no such action"});
    }
    return false;
  }
  const std::uint64_t generation = shared_->generation + 1;
  const std::string name(action);
  // El reloj solo encola: lleva el estado compartido y el catálogo, nunca al actor, que puede desaparecer antes.
  const bool configured = animations_.Configure(handle_, {0, clip->frames, clip->fps}, clip->loop ? SpritePlaybackMode::Loop : SpritePlaybackMode::Once,
                                                [shared = shared_, catalog = catalog_, clip, name, generation](int frame) {
                                                  for (const CharacterMark2D &mark : clip->marks) {
                                                    if (mark.frame == frame) {
                                                      shared->marks.push_back({name, mark.id, frame, false, generation});
                                                    }
                                                  }
                                                });
  if (!configured) {
    return false;
  }
  // Una interrupción descarta las marcas pendientes de la reproducción anterior (04 §5).
  shared_->generation = generation;
  shared_->marks.clear();
  for (const std::string &mark : clip->entryMarks) {
    shared_->marks.push_back({name, mark, 0, true, generation});
  }
  action_ = name;
  clip_ = clip;
  return true;
}

bool CharacterSprite2D::Restart() {
  if (!clip_) {
    return false;
  }
  // Sin clip, SetAction no ve «la misma acción» y la configura de nuevo; si no puede, todo queda como estaba.
  const CharacterClip2D *previous = std::exchange(clip_, nullptr);
  if (!SetAction(std::string(action_))) {
    clip_ = previous;
    return false;
  }
  return true;
}

int CharacterSprite2D::Frame() const {
  const SpriteAnimator *animator = handle_ != INVALID_ANIMATION ? animations_.Get(handle_) : nullptr;
  return animator && clip_ ? animator->CurrentFrame(clip_->frames) : 0;
}

bool CharacterSprite2D::Finished() const {
  const SpriteAnimator *animator = handle_ != INVALID_ANIMATION ? animations_.Get(handle_) : nullptr;
  return animator && animator->IsFinished();
}

void CharacterSprite2D::SetHeading(float degrees) { requested_ = selector_.Select(degrees); }

void CharacterSprite2D::SetHeading(sf::Vector2f heading) { requested_ = selector_.Select(heading); }

void CharacterSprite2D::SetView(CharacterView view) { requested_ = view; }

void CharacterSprite2D::ForgetHeadingHistory() { selector_.ForgetHistory(); }

std::optional<CharacterViewSource> CharacterSprite2D::ResolvedView() const {
  if (!valid_ || !clip_) {
    return std::nullopt;
  }
  return catalog_->ResolveView(*rig_, action_, requested_, art_);
}

std::optional<sf::Vector2f> CharacterSprite2D::Socket(std::string_view socket) const {
  const std::optional<CharacterViewSource> source = ResolvedView();
  const std::optional<std::size_t> index = rig_ ? rig_->SocketIndex(socket) : std::nullopt;
  const CharacterPoseFrames2D *pose = source ? rig_->Pose(action_, source->from) : nullptr;
  if (!pose || !index) {
    return std::nullopt;
  }
  CharacterPoint point = (*pose)[static_cast<std::size_t>(Frame())][*index];
  CharacterPoint root = rig_->root;
  // El espejo refleja sobre el lienzo, x -> ancho - x; respecto de los pies es el mismo reflejo.
  if (source->mirror) {
    point.x = rig_->canvas.x - point.x;
    root.x = rig_->canvas.x - root.x;
  }
  return sf::Vector2f(feet_.x + static_cast<float>(point.x - root.x) * scale_, feet_.y + static_cast<float>(point.y - root.y) * scale_);
}

std::vector<CharacterMarkEvent> CharacterSprite2D::TakeMarks() { return std::exchange(shared_->marks, {}); }

const std::vector<CharacterDrawFragment> &CharacterSprite2D::Fragments() const {
  fragments_.clear();
  const std::optional<CharacterViewSource> source = ResolvedView();
  const CharacterPoseFrames2D *pose = source ? rig_->Pose(action_, source->from) : nullptr;
  const std::vector<std::string> *order = source ? rig_->Order(source->requested, source->from) : nullptr;
  if (!pose || !order) {
    return fragments_;
  }
  const std::size_t frame = static_cast<std::size_t>(Frame());
  const std::vector<CharacterPoint> &sockets = (*pose)[frame];
  CharacterPoint root = rig_->root;
  if (source->mirror) {
    root.x = rig_->canvas.x - root.x;
  }
  for (const Equipped &equipped : equipped_) {
    if (!equipped.selection->visible || !equipped.art) {
      continue;
    }
    for (const CharacterFragment2D &fragment : equipped.art->fragments) {
      const auto depth = std::ranges::find(*order, fragment.layer);
      if (!fragment.AppliesTo(equipped.selection->variant) || depth == order->end()) {
        continue; // otra variante, o una capa que esta vista no dibuja
      }
      // Una pieza visible tapa las capas que declara de las demás, como el sombrero al pelo.
      const bool hidden = std::ranges::any_of(equipped_, [&](const Equipped &other) {
        return &other != &equipped && other.selection->visible && other.art && std::ranges::find(other.art->hides, fragment.layer) != other.art->hides.end();
      });
      if (hidden) {
        continue;
      }
      // Reflejada: una pieza asimétrica usa su propio dibujo de la vista pedida, sin girar, en la geometría reflejada.
      const std::vector<std::size_t> *frames = nullptr;
      bool flipped = false;
      if (!source->mirror) {
        frames = fragment.Frames(action_, source->from);
      } else if ((frames = fragment.Frames(action_, source->requested)) == nullptr) {
        frames = fragment.Frames(action_, source->from);
        flipped = true;
      }
      const std::optional<std::size_t> socket = rig_->SocketIndex(fragment.socket);
      if (!frames || !socket || frame >= frames->size()) {
        continue;
      }
      const CharacterRegion2D &region = equipped.art->regions[(*frames)[frame]];
      CharacterPoint point = sockets[*socket];
      if (source->mirror) {
        point.x = rig_->canvas.x - point.x;
      }
      const int pivotX = flipped ? region.rect.width - region.pivot.x : region.pivot.x;
      // Pies + socket - raíz - pivote, con la escala visual aplicada una vez (04 §4).
      const sf::Vector2f grip(feet_.x + static_cast<float>(point.x - root.x) * scale_, feet_.y + static_cast<float>(point.y - root.y) * scale_);
      CharacterColor color;
      if (!fragment.channel.empty()) {
        const auto found = equipped.selection->colors.find(fragment.channel);
        color = found == equipped.selection->colors.end() ? CharacterColor{} : found->second;
      }
      fragments_.push_back({region.page, region.rect,
                            sf::Vector2f(grip.x - static_cast<float>(pivotX) * scale_, grip.y - static_cast<float>(region.pivot.y) * scale_), scale_,
                            flipped, color, equipped.part->id, fragment.id, fragment.layer, static_cast<std::size_t>(depth - order->begin())});
    }
  }
  std::ranges::stable_sort(fragments_, {}, &CharacterDrawFragment::depth);
  return fragments_;
}

void CharacterSprite2D::draw(sf::RenderTarget &target, sf::RenderStates states) const {
  if (!atlas_) {
    return;
  }
  for (const CharacterDrawFragment &fragment : Fragments()) {
    const sf::Texture *texture = atlas_->Texture(fragment.page);
    if (!texture) {
      continue;
    }
    sf::Sprite sprite(*texture, sf::IntRect({fragment.rect.left, fragment.rect.top}, {fragment.rect.width, fragment.rect.height}));
    sprite.setColor(sf::Color(fragment.color.r, fragment.color.g, fragment.color.b, fragment.color.a));
    // Con escala negativa el dibujo crece hacia la izquierda: se coloca desde su borde derecho.
    const float width = static_cast<float>(fragment.rect.width) * fragment.scale;
    sprite.setPosition({fragment.flipped ? fragment.position.x + width : fragment.position.x, fragment.position.y});
    sprite.setScale({fragment.flipped ? -fragment.scale : fragment.scale, fragment.scale});
    target.draw(sprite, states);
  }
}
