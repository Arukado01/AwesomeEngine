#include "CharacterLab/Appearance.h"

#include <algorithm>
#include <utility>

namespace AeCharacterLab {
  bool DrawnForRig(const CharacterRig2D &rig, const CharacterPart2D &art) {
    // El arte de una perspectiva no vale en un rig de otra (04 §11.2); el que no dice la suya vale en cualquiera.
    if (!art.projection.empty() && art.projection != rig.projection) {
      return false;
    }
    return !art.fragments.empty() && std::ranges::all_of(art.fragments, [&](const CharacterFragment2D &fragment) {
      return std::ranges::find(rig.layers, fragment.layer) != rig.layers.end() &&
             std::ranges::any_of(rig.sockets, [&](const CharacterSocket2D &socket) { return socket.id == fragment.socket; });
    });
  }

  std::vector<std::string> CompatibleParts(const CharacterCatalog2D &catalog, const CharacterDefinition &definition, std::string_view slot) {
    std::vector<std::string> parts;
    const auto representation = definition.representations.find("2d");
    const CharacterRig2D *rig = representation != definition.representations.end() ? catalog.FindRig(representation->second) : nullptr;
    if (rig == nullptr || definition.FindSlot(slot) == nullptr) {
      return parts;
    }
    for (const CharacterPart &part : catalog.Model().Parts()) {
      const CharacterPart2D *art = catalog.FindArt(part.id);
      if (part.slot == slot && std::ranges::find(part.families, definition.family) != part.families.end() && art != nullptr && DrawnForRig(*rig, *art)) {
        parts.push_back(part.id);
      }
    }
    return parts;
  }

  std::string SlotOf(const CharacterDefinition &definition, const CharacterProblem &problem) {
    constexpr std::string_view prefix = "slots.";
    if (!problem.field.starts_with(prefix)) {
      return {};
    }
    // El más largo que encaja: con «tool» y «tool.right», «slots.tool.right.visible» es de «tool.right».
    const std::string_view rest = std::string_view(problem.field).substr(prefix.size());
    std::string found;
    for (const CharacterSlot &slot : definition.slots) {
      const bool names = rest == slot.id || (rest.starts_with(slot.id) && rest.size() > slot.id.size() && rest[slot.id.size()] == '.');
      if (names && slot.id.size() > found.size()) {
        found = slot.id;
      }
    }
    return found;
  }

  std::vector<CoverageRow> Coverage(const CharacterCatalog2D &catalog, const CharacterAppearance &validated, std::vector<std::string> &problems) {
    std::vector<CoverageRow> rows;
    const CharacterRig2D *rig = catalog.RigOf(validated.definition);
    if (rig == nullptr) {
      problems.push_back("the definition '" + validated.definition + "' has no 2D rig in " + catalog.Identity());
      return rows;
    }
    // Lo equipado como lo ve el actor: también las piezas ocultas, que siguen eligiendo la geometría del conjunto.
    std::vector<CharacterEquipped2D> equipped;
    std::vector<std::string> names; // pieza y variante de cada una, para los problemas
    for (const CharacterResolvedSlot &slot : catalog.Model().Resolve(validated)) {
      equipped.push_back({catalog.FindArt(slot.part->id), slot.selection->variant});
      names.push_back(slot.part->id + "/" + slot.selection->variant);
    }
    for (const auto &[action, clipId] : rig->actions) {
      CoverageRow row{action, clipId, 0, {}};
      const CharacterClip2D *clip = catalog.FindClip(clipId);
      row.frames = clip != nullptr ? clip->frames : 0;
      for (const CharacterView view : rig->Outputs()) {
        CoverageCell cell{view, std::nullopt};
        bool first = true;
        for (const CharacterTrack2D &track : rig->tracks) {
          if (!track.Admits(action)) {
            continue;
          }
          const std::optional<CharacterViewSource> source = catalog.ResolveView(*rig, action, view, equipped, &track);
          if (first) {
            cell.source = source;
            first = false;
          }
          if (source || clip == nullptr) {
            continue;
          }
          // Las alternativas de esa vista, como las prueba el Character System: la autorada y las que el rig declara para la acción.
          std::vector<std::pair<CharacterView, bool>> candidates;
          if (rig->Pose(action, view) != nullptr) {
            candidates.emplace_back(view, false);
          }
          for (const CharacterFallback2D &fallback : rig->fallbacks) {
            const bool applies = fallback.actions.empty() || std::ranges::find(fallback.actions, action) != fallback.actions.end();
            if (fallback.view == view && applies && rig->Pose(action, fallback.from) != nullptr) {
              candidates.emplace_back(fallback.from, fallback.mirror);
            }
          }
          // Las piezas que no cubren ninguna; si cada una cubre alguna, ninguna alternativa las cubre a la vez.
          std::string uncovered;
          for (std::size_t i = 0; i < equipped.size(); ++i) {
            const bool covers = std::ranges::any_of(candidates, [&](const auto &candidate) {
              return CharacterCatalog2D::Covers(*rig, *clip, equipped[i], action, view, candidate.first, candidate.second, &track);
            });
            if (!covers) {
              uncovered += (uncovered.empty() ? "" : ", ") + names[i];
            }
          }
          std::string where = "action '" + action + "' (clip '" + clipId + "', " + std::to_string(row.frames) + " frames), view " + std::string(CharacterViewName(view));
          if (!track.id.empty()) {
            where += ", track '" + track.id + "'";
          }
          problems.push_back(where + (uncovered.empty() ? ": no single alternative is covered by all the parts together"
                                                        : ": no authored art, alternative or permitted mirror covers " + uncovered));
        }
        row.cells.push_back(cell);
      }
      rows.push_back(std::move(row));
    }
    return rows;
  }

  std::optional<AppearanceDraft> AppearanceDraft::Start(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition,
                                                        CharacterProblems &problems) {
    if (!catalog) {
      return std::nullopt;
    }
    const std::optional<CharacterAppearance> initial = catalog->Model().DefaultAppearance(definition, problems);
    const std::optional<CharacterAppearance> validated = initial ? catalog->Model().Validate(*initial, problems) : std::nullopt;
    if (!validated) {
      return std::nullopt;
    }
    AppearanceDraft draft;
    draft.catalog_ = std::move(catalog);
    draft.applied_ = *validated;
    draft.editing_ = *validated;
    return draft;
  }

  const CharacterDefinition *AppearanceDraft::Definition() const { return catalog_ ? catalog_->Model().FindDefinition(applied_.definition) : nullptr; }

  CharacterSelection *AppearanceDraft::Selection(std::string_view slot) {
    const auto found = editing_.slots.find(std::string(slot));
    return found != editing_.slots.end() ? &found->second : nullptr;
  }

  void AppearanceDraft::SetPart(std::string_view slot, std::string_view part) {
    if (part.empty()) {
      editing_.slots.erase(std::string(slot));
      return;
    }
    CharacterSelection &selection = editing_.slots[std::string(slot)];
    if (selection.part == part) {
      return;
    }
    // Otra pieza: su primera variante y solo los colores de los canales que tiene.
    selection.part = std::string(part);
    const CharacterPart *found = catalog_->Model().FindPart(part);
    selection.variant = found != nullptr && !found->variants.empty() ? found->variants.front() : std::string();
    std::erase_if(selection.colors, [&](const auto &entry) { return found == nullptr || !found->HasChannel(entry.first); });
  }

  void AppearanceDraft::SetVariant(std::string_view slot, std::string_view variant) {
    if (CharacterSelection *selection = Selection(slot)) {
      selection->variant = std::string(variant);
    }
  }

  void AppearanceDraft::SetColor(std::string_view slot, std::string_view channel, CharacterColor color) {
    if (CharacterSelection *selection = Selection(slot)) {
      selection->colors[std::string(channel)] = color;
    }
  }

  void AppearanceDraft::SetVisible(std::string_view slot, bool visible) {
    if (CharacterSelection *selection = Selection(slot)) {
      selection->visible = visible;
    }
  }

  bool AppearanceDraft::Apply(CharacterProblems &problems) {
    const std::optional<CharacterAppearance> validated = catalog_->Model().Validate(editing_, problems);
    if (!validated) {
      return false;
    }
    applied_ = *validated;
    editing_ = *validated;
    return true;
  }

  bool AppearanceDraft::Load(const CharacterAppearance &appearance, CharacterProblems &problems) {
    if (appearance.definition != applied_.definition) {
      problems.push_back({"definition-change", catalog_->Identity(), "", "definitionId", appearance.definition,
                          "the actor uses the definition '" + applied_.definition + "'; choose that definition first"});
      return false;
    }
    const std::optional<CharacterAppearance> validated = catalog_->Model().Validate(appearance, problems);
    if (!validated) {
      return false;
    }
    applied_ = *validated;
    editing_ = *validated;
    return true;
  }

  void AppearanceDraft::Cancel() { editing_ = applied_; }

  bool AppearanceDraft::Rebase(std::shared_ptr<const CharacterCatalog2D> catalog, CharacterProblems &problems) {
    if (!catalog) {
      return false;
    }
    // Lo aplicado y lo que se edita, con la versión nueva; lo aplicado tiene que validar en ella para conservarse.
    const auto moved = [&](CharacterAppearance appearance) {
      appearance.catalogId = catalog->Model().CatalogId();
      appearance.catalogVersion = catalog->Model().CatalogVersion();
      return appearance;
    };
    CharacterProblems ignored;
    const std::optional<CharacterAppearance> validated = catalog->Model().Validate(moved(applied_), ignored);
    if (!validated) {
      std::optional<AppearanceDraft> fresh = Start(catalog, applied_.definition, problems);
      if (fresh) {
        *this = std::move(*fresh);
      }
      return false;
    }
    editing_ = moved(editing_);
    applied_ = *validated;
    catalog_ = std::move(catalog);
    return true;
  }
} // namespace AeCharacterLab
