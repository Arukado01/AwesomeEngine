#include "CharacterLab/Strings.h"
#include "Panels.h"

#include "ProjectGenerator/Text.h"

#include <SFML/Graphics/Sprite.hpp>

#include <algorithm>

// Las piezas sobre el rig en edición (5D.3, 04 §12.1 y §12.2): las uniones que abre el borrador y el actor que compone el motor.
namespace AeCharacterLab {
  namespace {
    constexpr AnimationGroup PIECES_GROUP = 1; // el único actor del escenario tiene su propio reloj
  } // namespace

  RigPanel::~RigPanel() { DropActor(); }

  void RigPanel::DropActor() {
    actor_.reset(); // antes que su reloj
    animations_.Clear();
    actorCatalog_.reset();
    actorDefinition_.clear();
    actorAction_.clear();
    actorFrame_ = -1;
    pages_.clear();
  }

  const std::vector<OpenUnion> &RigPanel::Unions(Workbench &bench, const RigDocument &document) {
    const std::shared_ptr<const CharacterCatalog2D> &catalog = bench.Catalog().catalog;
    if (document.Revision() != unionsRevision_ || catalog != unionsCatalog_) {
      unionsRevision_ = document.Revision();
      unionsCatalog_ = catalog;
      unions_ = catalog ? OpenUnions(document.Rig(), *catalog) : std::vector<OpenUnion>{};
    }
    return unions_;
  }

  bool RigPanel::Pieces(Workbench &bench, const RigDraft &rig) {
    // El candidato de la última validación, si es de esta revisión del rig: es el catálogo que el motor cargó con el rig en edición.
    const RigCheck &check = bench.RigChecked();
    piecesUsers_.clear();
    if (!bench.RigCheckCurrent() || !check.catalog) {
      DropActor();
      return false;
    }
    const CharacterRig2D *published = check.catalog->FindRig(rig.id);
    for (const CharacterDefinition &definition : check.catalog->Model().Definitions()) {
      const CharacterRig2D *used = check.catalog->RigOf(definition.id);
      if (used != nullptr && used->id == rig.id) {
        piecesUsers_.push_back(definition.id);
      }
    }
    if (published == nullptr || piecesUsers_.empty()) {
      DropActor();
      return false;
    }
    if (std::ranges::find(piecesUsers_, piecesDefinition_) == piecesUsers_.end()) {
      piecesDefinition_ = piecesUsers_.front();
    }
    if (!actor_ || actorCatalog_ != check.catalog || actorDefinition_ != piecesDefinition_) {
      DropActor();
      actorCatalog_ = check.catalog;
      actorDefinition_ = piecesDefinition_;
      actor_ = std::make_unique<CharacterSprite2D>(check.catalog, piecesDefinition_, animations_, PIECES_GROUP);
      // Una pieza en cada slot que admite alguna: la reserva de los obligatorios y la primera admitida de los opcionales. Si esa
      // combinación no vale (dos piezas que se excluyen), se queda con la inicial de la definición.
      CharacterProblems problems;
      if (std::optional<AppearanceDraft> draft = actor_->Valid() ? AppearanceDraft::Start(check.catalog, piecesDefinition_, problems) : std::nullopt) {
        if (const CharacterDefinition *definition = draft->Definition()) {
          for (const CharacterSlot &slot : definition->slots) {
            if (!slot.required && !slot.accepts.empty()) {
              draft->SetPart(slot.id, slot.accepts.front());
            }
          }
        }
        (void)draft->Apply(problems);
        CharacterProblems applying;
        (void)actor_->ApplyAppearance(draft->Applied(), applying);
      }
    }
    if (!actor_->Valid()) {
      return false;
    }
    // El cuadro del escenario: la acción vuelve a empezar y su reloj avanza hasta la mitad de ese cuadro.
    if (actorAction_ != action_ || actorView_ != view_ || actorFrame_ != frame_) {
      (void)actor_->SetAction(action_);
      actor_->SetView(view_);
      (void)actor_->Restart();
      const CharacterClip2D *clip = check.catalog->ClipOf(*published, action_);
      const float fps = clip != nullptr && clip->fps > 0 ? static_cast<float>(clip->fps) : 1.f;
      animations_.AdvanceGroup(PIECES_GROUP, (static_cast<float>(frame_) + 0.5f) / fps);
      (void)actor_->TakeMarks();
      actorAction_ = action_;
      actorView_ = view_;
      actorFrame_ = frame_;
    }
    if (actor_->Action() != action_) {
      return false; // una pista del rig no hace esa acción: el actor enseñaría otra
    }
    // A escala 1 sobre el lienzo del rig, con los pies en su raíz: el escenario lo amplía con su zoom.
    const sf::Vector2u size(static_cast<unsigned>(std::max(1, rig.canvas.x)), static_cast<unsigned>(std::max(1, rig.canvas.y)));
    if (target_.getSize() != size && !target_.resize(size)) {
      return false;
    }
    target_.clear(sf::Color::Transparent);
    actor_->SetFeet(sf::Vector2f(static_cast<float>(rig.root.x), static_cast<float>(rig.root.y)));
    for (const CharacterDrawFragment &fragment : actor_->Fragments()) {
      auto page = pages_.find(fragment.page);
      if (page == pages_.end()) {
        // Las páginas del candidato, copiadas de Content/Textures/ con la clave que dice su manifiesto.
        std::unique_ptr<sf::Texture> texture;
        if (fragment.page < check.catalog->Pages().size()) {
          auto loaded = std::make_unique<sf::Texture>();
          if (loaded->loadFromFile(check.content / "Textures" / AeProject::Text::PathFromUtf8(check.catalog->Pages()[fragment.page].texture))) {
            texture = std::move(loaded);
          }
        }
        page = pages_.emplace(fragment.page, std::move(texture)).first;
      }
      if (!page->second) {
        continue;
      }
      sf::Sprite sprite(*page->second, sf::IntRect({fragment.rect.left, fragment.rect.top}, {fragment.rect.width, fragment.rect.height}));
      const float scale = fragment.scale;
      sprite.setScale(sf::Vector2f(fragment.flipped ? -scale : scale, scale));
      sprite.setPosition(fragment.flipped ? sf::Vector2f(fragment.position.x + static_cast<float>(fragment.rect.width) * scale, fragment.position.y) : fragment.position);
      sprite.setColor(sf::Color(fragment.color.r, fragment.color.g, fragment.color.b, fragment.color.a));
      target_.draw(sprite);
    }
    target_.display();
    return true;
  }
} // namespace AeCharacterLab
