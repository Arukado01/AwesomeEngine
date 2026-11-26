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

  const std::string NO_ACTION; // lo que devuelve la acción de una pista que no existe o no tiene acción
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

// La cola de marcas vive en el montón: los relojes la llenan desde AnimationManager sin conocer al actor.
struct CharacterSprite2D::Shared {
  std::vector<CharacterMarkEvent> marks;
  std::vector<std::uint64_t> generations; // reproducción en curso de cada pista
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
  if (!initial || !rig_ || rig_->tracks.empty()) {
    return;
  }
  appearance_ = *initial;
  selector_ = CharacterDirectionSelector(rig_->directions, rig_->hysteresis);
  requested_ = selector_.Current();
  // Un reloj por pista, todos en el grupo de la escena: pausarla o acelerarla los mueve juntos.
  for (std::size_t i = 0; i < rig_->tracks.size(); ++i) {
    tracks_.push_back({animations_.Create(group), nullptr, {}});
  }
  shared_->generations.assign(rig_->tracks.size(), 0);
  valid_ = true;
  Rebuild();
}

CharacterSprite2D::~CharacterSprite2D() {
  for (const Track &track : tracks_) {
    if (track.handle != INVALID_ANIMATION) {
      animations_.Remove(track.handle);
    }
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

bool CharacterSprite2D::Play(std::size_t index, const CharacterClip2D &clip, const std::string &action) {
  Track &track = tracks_[index];
  const std::uint64_t generation = shared_->generations[index] + 1;
  const std::string trackId = rig_->tracks[index].id;
  // El reloj solo encola: lleva el estado compartido y el catálogo, nunca al actor, que puede desaparecer antes.
  const bool configured = animations_.Configure(track.handle, {0, clip.frames, clip.fps}, clip.loop ? SpritePlaybackMode::Loop : SpritePlaybackMode::Once,
                                                [shared = shared_, catalog = catalog_, clip = &clip, action, trackId, generation](int frame) {
                                                  for (const CharacterMark2D &mark : clip->marks) {
                                                    if (mark.frame == frame) {
                                                      shared->marks.push_back({action, mark.id, frame, false, generation, trackId});
                                                    }
                                                  }
                                                });
  if (!configured) {
    return false;
  }
  // Una interrupción descarta las marcas pendientes de la reproducción anterior de esa pista, no las de las demás (04 §5).
  shared_->generations[index] = generation;
  std::erase_if(shared_->marks, [&](const CharacterMarkEvent &mark) { return mark.track == trackId; });
  for (const std::string &mark : clip.entryMarks) {
    shared_->marks.push_back({action, mark, 0, true, generation, trackId});
  }
  track.action = action;
  track.clip = &clip;
  return true;
}

std::optional<std::size_t> CharacterSprite2D::FindTrack(std::string_view track, CharacterProblems *problems) const {
  const std::optional<std::size_t> index = valid_ ? rig_->TrackIndex(track) : std::nullopt;
  if (!index && valid_ && problems) {
    problems->push_back({"unknown-track", catalog_->Identity(), "", "track", std::string(track), "the rig '" + rig_->id + "' has no such track"});
  }
  return index;
}

bool CharacterSprite2D::SetAction(std::string_view action, CharacterProblems *problems) {
  if (!valid_) {
    return false;
  }
  const CharacterClip2D *clip = catalog_->ClipOf(*rig_, action);
  if (!clip) {
    if (problems) {
      problems->push_back({"unknown-action", catalog_->Identity(), "", "action", std::string(action), "the rig '" + rig_->id + "' has no such action"});
    }
    return false;
  }
  // Todas o ninguna: si una pista no la admite, ninguna cambia.
  for (const CharacterTrack2D &track : rig_->tracks) {
    if (!track.Admits(action)) {
      if (problems) {
        problems->push_back({"unknown-action", catalog_->Identity(), "", "action", std::string(action),
                             "the track '" + track.id + "' of rig '" + rig_->id + "' does not play this action"});
      }
      return false;
    }
  }
  const std::string name(action);
  bool played = true;
  for (std::size_t i = 0; i < tracks_.size(); ++i) {
    if (tracks_[i].clip && tracks_[i].action == name) {
      continue; // la misma acción sigue: orientar o equipar no reinicia el clip
    }
    played = Play(i, *clip, name) && played;
  }
  return played;
}

bool CharacterSprite2D::SetTrackAction(std::string_view track, std::string_view action, CharacterProblems *problems) {
  const std::optional<std::size_t> index = FindTrack(track, problems);
  if (!index) {
    return false;
  }
  const CharacterClip2D *clip = catalog_->ClipOf(*rig_, action);
  if (!clip || !rig_->tracks[*index].Admits(action)) {
    if (problems) {
      problems->push_back({"unknown-action", catalog_->Identity(), "", "action", std::string(action),
                           clip ? "the track '" + rig_->tracks[*index].id + "' of rig '" + rig_->id + "' does not play this action"
                                : "the rig '" + rig_->id + "' has no such action"});
    }
    return false;
  }
  if (tracks_[*index].clip && tracks_[*index].action == action) {
    return true;
  }
  return Play(*index, *clip, std::string(action));
}

bool CharacterSprite2D::Restart() {
  if (!valid_ || std::ranges::any_of(tracks_, [](const Track &track) { return track.clip == nullptr; })) {
    return false;
  }
  bool restarted = true;
  for (std::size_t i = 0; i < tracks_.size(); ++i) {
    const std::string action = tracks_[i].action;
    restarted = Play(i, *tracks_[i].clip, action) && restarted;
  }
  return restarted;
}

bool CharacterSprite2D::RestartTrack(std::string_view track) {
  const std::optional<std::size_t> index = FindTrack(track, nullptr);
  if (!index || !tracks_[*index].clip) {
    return false;
  }
  const std::string action = tracks_[*index].action;
  return Play(*index, *tracks_[*index].clip, action);
}

bool CharacterSprite2D::SetTrackPaused(std::string_view track, bool paused) {
  const std::optional<std::size_t> index = FindTrack(track, nullptr);
  return index && animations_.SetPaused(tracks_[*index].handle, paused);
}

const std::vector<CharacterTrack2D> &CharacterSprite2D::Tracks() const {
  static const std::vector<CharacterTrack2D> none;
  return valid_ ? rig_->tracks : none;
}

const std::string &CharacterSprite2D::Action() const { return tracks_.empty() ? NO_ACTION : tracks_.front().action; }

const std::string &CharacterSprite2D::TrackAction(std::string_view track) const {
  const std::optional<std::size_t> index = FindTrack(track, nullptr);
  return index ? tracks_[*index].action : NO_ACTION;
}

int CharacterSprite2D::FrameOf(std::size_t track) const {
  const SpriteAnimator *animator = track < tracks_.size() ? animations_.Get(tracks_[track].handle) : nullptr;
  return animator && tracks_[track].clip ? animator->CurrentFrame(tracks_[track].clip->frames) : 0;
}

int CharacterSprite2D::Frame() const { return FrameOf(0); }

int CharacterSprite2D::TrackFrame(std::string_view track) const {
  const std::optional<std::size_t> index = FindTrack(track, nullptr);
  return index ? FrameOf(*index) : 0;
}

bool CharacterSprite2D::Finished() const {
  const SpriteAnimator *animator = tracks_.empty() ? nullptr : animations_.Get(tracks_.front().handle);
  return animator && animator->IsFinished();
}

bool CharacterSprite2D::TrackFinished(std::string_view track) const {
  const std::optional<std::size_t> index = FindTrack(track, nullptr);
  const SpriteAnimator *animator = index ? animations_.Get(tracks_[*index].handle) : nullptr;
  return animator && animator->IsFinished();
}

void CharacterSprite2D::SetHeading(float degrees) { requested_ = selector_.Select(degrees); }

void CharacterSprite2D::SetHeading(sf::Vector2f heading) { requested_ = selector_.Select(heading); }

void CharacterSprite2D::SetView(CharacterView view) { requested_ = view; }

void CharacterSprite2D::ForgetHeadingHistory() { selector_.ForgetHistory(); }

std::optional<CharacterViewSource> CharacterSprite2D::SourceOf(std::size_t track) const {
  if (!valid_ || track >= tracks_.size() || !tracks_[track].clip) {
    return std::nullopt;
  }
  return catalog_->ResolveView(*rig_, tracks_[track].action, requested_, art_, &rig_->tracks[track]);
}

std::optional<CharacterViewSource> CharacterSprite2D::ResolvedView() const { return SourceOf(0); }

sf::Vector2f CharacterSprite2D::Advance() const {
  const std::optional<CharacterViewSource> source = SourceOf(0);
  if (!source) {
    return {};
  }
  const std::array<double, 2> advance = rig_->Advance(tracks_.front().action, source->from, source->mirror);
  return {static_cast<float>(advance[0]) * scale_, static_cast<float>(advance[1]) * scale_};
}

sf::Vector2f CharacterSprite2D::Velocity() const {
  const CharacterClip2D *clip = valid_ && !tracks_.empty() ? tracks_.front().clip : nullptr;
  if (!clip || clip->frames < 1 || clip->fps <= 0) {
    return {};
  }
  const sf::Vector2f advance = Advance();
  const float cycle = static_cast<float>(clip->frames) / clip->fps;
  return {advance.x / cycle, advance.y / cycle};
}

std::optional<CharacterViewSource> CharacterSprite2D::ResolvedView(std::string_view track) const {
  const std::optional<std::size_t> index = FindTrack(track, nullptr);
  return index ? SourceOf(*index) : std::nullopt;
}

CharacterPoint CharacterSprite2D::PointOf(const Placement &placement, std::size_t socket) const {
  CharacterPoint point = (*placement.pose)[placement.frame][socket];
  // El espejo refleja sobre el lienzo, x -> ancho - x; respecto de los pies es el mismo reflejo.
  if (placement.source.mirror) {
    point.x = rig_->canvas.x - point.x;
  }
  return point;
}

sf::Vector2f CharacterSprite2D::World(const Placement &placement, CharacterPoint point) const {
  return {placement.origin.x + static_cast<float>(point.x - placement.root.x) * scale_, placement.origin.y + static_cast<float>(point.y - placement.root.y) * scale_};
}

std::optional<CharacterSprite2D::Placement> CharacterSprite2D::Place(std::size_t track, std::size_t depth) const {
  const std::optional<CharacterViewSource> source = depth <= tracks_.size() ? SourceOf(track) : std::nullopt;
  const CharacterPoseFrames2D *pose = source ? rig_->Pose(tracks_[track].action, source->from) : nullptr;
  if (!pose) {
    return std::nullopt;
  }
  Placement placement{*source, pose, static_cast<std::size_t>(FrameOf(track)), rig_->root, feet_};
  if (source->mirror) {
    placement.root.x = rig_->canvas.x - placement.root.x;
  }
  // Unida a otra pista: su origen se desplaza para que el socket de la unión caiga donde cae en esa pista, en su cuadro actual (04 §17).
  const CharacterTrack2D &own = rig_->tracks[track];
  if (!own.anchorTrack.empty()) {
    const std::optional<std::size_t> target = rig_->TrackIndex(own.anchorTrack);
    const std::optional<std::size_t> socket = rig_->SocketIndex(own.anchorSocket);
    const std::optional<Placement> base = target && socket ? Place(*target, depth + 1) : std::nullopt;
    if (!base) {
      return std::nullopt; // sin la pista a la que se une, no hay dónde ponerla
    }
    const sf::Vector2f joint = World(*base, PointOf(*base, *socket));
    const sf::Vector2f mine = World(placement, PointOf(placement, *socket));
    placement.origin += joint - mine;
  }
  return placement;
}

std::optional<sf::Vector2f> CharacterSprite2D::SocketAt(std::size_t track, std::string_view socket) const {
  const std::optional<std::size_t> index = valid_ ? rig_->SocketIndex(socket) : std::nullopt;
  const std::optional<Placement> placement = index ? Place(track) : std::nullopt;
  if (!placement) {
    return std::nullopt;
  }
  return World(*placement, PointOf(*placement, *index));
}

std::optional<sf::Vector2f> CharacterSprite2D::Socket(std::string_view socket) const { return SocketAt(0, socket); }

std::optional<sf::Vector2f> CharacterSprite2D::Socket(std::string_view socket, std::string_view track) const {
  const std::optional<std::size_t> index = FindTrack(track, nullptr);
  return index ? SocketAt(*index, socket) : std::nullopt;
}

std::vector<CharacterMarkEvent> CharacterSprite2D::TakeMarks() { return std::exchange(shared_->marks, {}); }

const std::vector<CharacterDrawFragment> &CharacterSprite2D::Fragments() const {
  fragments_.clear();
  if (!valid_) {
    return fragments_;
  }
  std::vector<std::optional<Placement>> placements;
  for (std::size_t i = 0; i < tracks_.size(); ++i) {
    placements.push_back(Place(i));
  }
  // El orden de capas sale de la vista de la pista principal, o de la primera postura cuya pista hace una de sus acciones.
  const std::optional<Placement> &main = placements.front();
  const std::vector<std::string> *order = main ? rig_->Order(main->source.requested, main->source.from) : nullptr;
  for (const CharacterPosture2D &posture : rig_->postures) {
    const std::optional<std::size_t> owner = posture.track.empty() ? std::optional<std::size_t>(0) : rig_->TrackIndex(posture.track);
    if (main && owner && std::ranges::find(posture.actions, tracks_[*owner].action) != posture.actions.end()) {
      if (const std::vector<std::string> *own = posture.Order(main->source.requested, main->source.from)) {
        order = own; // tumbado, por ejemplo, el torso detrás de las piernas
      }
      break;
    }
  }
  if (!order) {
    return fragments_;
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
      const std::optional<std::size_t> track = rig_->TrackOfLayer(fragment.layer);
      if (hidden || !track || !placements[*track]) {
        continue; // tapado, o su pista no tiene vista ni pose para su acción
      }
      const Placement &placement = *placements[*track];
      // Reflejada: una pieza asimétrica usa su propio dibujo de la vista pedida, sin girar, en la geometría reflejada.
      const std::string &action = tracks_[*track].action;
      const std::vector<std::size_t> *frames = nullptr;
      bool flipped = false;
      if (!placement.source.mirror) {
        frames = fragment.Frames(action, placement.source.from);
      } else if ((frames = fragment.Frames(action, placement.source.requested)) == nullptr) {
        frames = fragment.Frames(action, placement.source.from);
        flipped = true;
      }
      const std::optional<std::size_t> socket = rig_->SocketIndex(fragment.socket);
      if (!frames || !socket || placement.frame >= frames->size()) {
        continue;
      }
      const CharacterRegion2D &region = equipped.art->regions[(*frames)[placement.frame]];
      const int pivotX = flipped ? region.rect.width - region.pivot.x : region.pivot.x;
      // Origen de la pista + socket - raíz - pivote, con la escala visual aplicada una vez (04 §4).
      const sf::Vector2f grip = World(placement, PointOf(placement, *socket));
      CharacterColor color;
      if (!fragment.channel.empty()) {
        const auto found = equipped.selection->colors.find(fragment.channel);
        color = found == equipped.selection->colors.end() ? CharacterColor{} : found->second;
      }
      fragments_.push_back({region.page, region.rect,
                            sf::Vector2f(grip.x - static_cast<float>(pivotX) * scale_, grip.y - static_cast<float>(region.pivot.y) * scale_), scale_, flipped,
                            color, equipped.part->id, fragment.id, fragment.layer, static_cast<std::size_t>(depth - order->begin()), rig_->tracks[*track].id});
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
