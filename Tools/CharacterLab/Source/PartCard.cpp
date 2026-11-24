#include "CharacterLab/PartCard.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Raster.h"
#include "CharacterLab/SavedAppearance.h"

#include "ProjectGenerator/Files.h"
#include "ProjectGenerator/Text.h"

#include <algorithm>
#include <exception>

namespace AeCharacterLab {
  namespace {
    namespace fs = std::filesystem;

    bool Has(const std::vector<std::string> &list, std::string_view value) { return std::ranges::find(list, value) != list.end(); }

    // Las alternativas de una vista en una acción, como las prueba el Character System: la autorada y las que declara el rig.
    std::vector<CharacterViewSource> Candidates(const CharacterRig2D &rig, std::string_view action, CharacterView view) {
      std::vector<CharacterViewSource> candidates;
      if (rig.Pose(action, view) != nullptr) {
        candidates.push_back({view, view, false});
      }
      for (const CharacterFallback2D &fallback : rig.fallbacks) {
        const bool applies = fallback.actions.empty() || Has(fallback.actions, action);
        if (fallback.view == view && applies && rig.Pose(action, fallback.from) != nullptr) {
          candidates.push_back({view, fallback.from, fallback.mirror});
        }
      }
      return candidates;
    }
  } // namespace

  std::optional<PartCard> CardOf(const fs::path &root, std::string_view project, const CharacterCatalog2D &catalog, std::string_view part) {
    const CharacterPart *found = catalog.Model().FindPart(part);
    if (found == nullptr) {
      return std::nullopt;
    }
    PartCard card;
    card.id = found->id;
    card.slot = found->slot;
    card.families = found->families;
    card.variants = found->variants;
    card.channels = found->channels;
    card.visibilityEditable = found->visibilityEditable;
    card.excludes = found->excludes;
    card.local = CharacterIds::Alias(found->id).empty();
    if (const CharacterPart2D *art = catalog.FindArt(found->id)) {
      card.mirror = art->mirror;
      card.hides = art->hides;
      for (const CharacterRig2D &rig : catalog.Rigs()) {
        if (DrawnForRig(rig, *art)) {
          card.rigs.push_back(rig.id);
        }
      }
      // Cada fragmento con sus poses: cuántos cuadros y el pivote del primero, y si los demás lo mueven.
      for (const CharacterFragment2D &fragment : art->fragments) {
        FragmentCard entry{fragment.id, fragment.layer, fragment.socket, fragment.channel, fragment.variants, {}};
        for (const auto &[action, views] : fragment.poses) {
          for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
            const std::vector<std::size_t> &frames = views[v];
            if (frames.empty() || frames.front() >= art->regions.size()) {
              continue;
            }
            FragmentPose pose{action, static_cast<CharacterView>(v), frames.size(), art->regions[frames.front()].pivot, false};
            pose.varies = std::ranges::any_of(frames, [&](std::size_t region) { return region < art->regions.size() && !(art->regions[region].pivot == pose.pivot); });
            entry.poses.push_back(std::move(pose));
          }
        }
        card.fragments.push_back(std::move(entry));
      }
    }
    // Dependencias (04 §10.2): las definiciones que la admiten y las apariencias guardadas que la llevan, de cualquier versión.
    for (const CharacterDefinition &definition : catalog.Model().Definitions()) {
      for (const CharacterSlot &slot : definition.slots) {
        if (Has(slot.accepts, found->id)) {
          card.accepted.emplace_back(definition.id, slot.id);
        }
      }
    }
    try {
      for (const std::string &name : SavedAppearances(root, project)) {
        const SavedAppearance saved = OpenAppearance(root, project, name);
        const bool wears = saved.appearance && saved.appearance->catalogId == catalog.Model().CatalogId() &&
                           std::ranges::any_of(saved.appearance->slots, [&](const auto &entry) { return entry.second.part == found->id; });
        if (wears) {
          card.appearances.push_back(name);
        }
      }
    } catch (const std::exception &) {
      // Las guardadas son informativas: si no se pueden leer, la ficha sigue sin ellas.
    }
    return card;
  }

  std::vector<CoverageRow> PartCoverage(const CharacterCatalog2D &catalog, const CharacterRig2D &rig, std::string_view part, std::string_view variant) {
    std::vector<CoverageRow> rows;
    const CharacterPart2D *art = catalog.FindArt(part);
    if (art == nullptr) {
      return rows;
    }
    const CharacterEquipped2D equipped{art, variant};
    for (const auto &[action, clipId] : rig.actions) {
      CoverageRow row{action, clipId, 0, {}};
      const CharacterClip2D *clip = catalog.FindClip(clipId);
      row.frames = clip != nullptr ? clip->frames : 0;
      for (const CharacterView view : rig.Outputs()) {
        CoverageCell cell{view, std::nullopt};
        for (const CharacterViewSource &candidate : clip != nullptr ? Candidates(rig, action, view) : std::vector<CharacterViewSource>{}) {
          if (CharacterCatalog2D::Covers(rig, *clip, equipped, action, view, candidate.from, candidate.mirror)) {
            cell.source = candidate;
            break;
          }
        }
        row.cells.push_back(cell);
      }
      rows.push_back(std::move(row));
    }
    return rows;
  }

  std::optional<PartSheet> SheetOfPart(const fs::path &content, const CharacterCatalog2D &catalog, std::string_view part, std::string &problem) {
    const CharacterPart *found = catalog.Model().FindPart(part);
    const CharacterPart2D *art = catalog.FindArt(part);
    if (found == nullptr || art == nullptr) {
      problem = "the catalog " + catalog.Identity() + " has no 2D part '" + std::string(part) + "'";
      return std::nullopt;
    }
    if (!CharacterIds::Alias(found->id).empty()) {
      problem = "'" + found->id + "' comes from an imported catalog: its art is edited in that catalog";
      return std::nullopt;
    }
    // Una hoja tiene una sola imagen: la página de la pieza.
    if (art->regions.empty()) {
      problem = "the part '" + found->id + "' has no region";
      return std::nullopt;
    }
    const std::size_t pageIndex = art->regions.front().page;
    if (pageIndex >= catalog.Pages().size() || std::ranges::any_of(art->regions, [&](const CharacterRegion2D &region) { return region.page != pageIndex; })) {
      problem = "the regions of '" + found->id + "' are on several pages; CharacterLab edits the art of a part that lives on one page";
      return std::nullopt;
    }
    PartSheet sheet;
    const CharacterPage2D &page = catalog.Pages()[pageIndex];
    sheet.source = page.texture;
    try {
      sheet.png = AeProject::Files::Read(content / "Textures" / AeProject::Text::PathFromUtf8(page.texture)).value_or("");
    } catch (const std::exception &cause) {
      problem = cause.what();
      return std::nullopt;
    }
    std::string reason;
    std::optional<Bitmap> image = sheet.png.empty() ? std::nullopt : ReadPngBytes(sheet.png, reason);
    if (!image) {
      problem = "Textures/" + page.texture + ": " + (reason.empty() ? std::string("does not exist") : reason);
      return std::nullopt;
    }
    sheet.image = std::move(*image);

    // El rig y la familia de la primera definición que la admite; si ninguna, el primer rig para el que está dibujada.
    PartSpec spec;
    spec.id = found->id;
    spec.slot = found->slot;
    spec.variants = found->variants;
    spec.channels = found->channels;
    spec.mirror = art->mirror;
    spec.family = found->families.empty() ? std::string() : found->families.front();
    for (const CharacterDefinition &definition : catalog.Model().Definitions()) {
      const CharacterRig2D *rig = catalog.RigOf(definition.id);
      const bool accepts = std::ranges::any_of(definition.slots, [&](const CharacterSlot &slot) { return Has(slot.accepts, found->id); });
      if (accepts && rig != nullptr) {
        spec.rig = rig->id;
        spec.family = Has(found->families, definition.family) ? definition.family : spec.family;
        break;
      }
    }
    for (const CharacterRig2D &rig : catalog.Rigs()) {
      if (spec.rig.empty() && DrawnForRig(rig, *art)) {
        spec.rig = rig.id;
      }
    }
    if (spec.rig.empty()) {
      problem = "no 2D rig of " + catalog.Identity() + " fits the part '" + found->id + "'";
      return std::nullopt;
    }

    // Un fragmento de una sola variante que lleva su nombre al final, como los que publica la mesa, vuelve a su fragmento base.
    for (const CharacterFragment2D &fragment : art->fragments) {
      std::string base = fragment.id;
      if (fragment.variants.size() == 1 && base.size() > fragment.variants.front().size() + 1 && base.ends_with("." + fragment.variants.front())) {
        base.resize(base.size() - fragment.variants.front().size() - 1);
      }
      const auto same = std::ranges::find_if(spec.fragments, [&](const FragmentSpec &known) { return known.id == base; });
      if (same == spec.fragments.end()) {
        spec.fragments.push_back({base, fragment.layer, fragment.socket, fragment.channel});
      } else if (same->layer != fragment.layer || same->socket != fragment.socket || same->channel != fragment.channel) {
        problem = "the fragments of '" + found->id + "' named '" + base + "' differ in layer, socket or channel; edit its metadata in the part card instead";
        return std::nullopt;
      }
      // Una celda por cuadro y por variante que lo lleva; un cuadro sostenido repite la región en varias celdas.
      const std::vector<std::string> variants = fragment.variants.empty() ? std::vector<std::string>{""} : fragment.variants;
      for (const auto &[action, views] : fragment.poses) {
        for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
          for (std::size_t frame = 0; frame < views[v].size(); ++frame) {
            if (views[v][frame] >= art->regions.size()) {
              continue;
            }
            const CharacterRegion2D &region = art->regions[views[v][frame]];
            for (const std::string &variant : variants) {
              ImportCell cell;
              cell.rect = CellRect{region.rect.left, region.rect.top, region.rect.width, region.rect.height};
              cell.pivot = Point{region.pivot.x, region.pivot.y};
              cell.blank = !OpaqueBounds(sheet.image, cell.rect).has_value(); // una oclusión publicada sigue siendo intencional
              cell.label = CellLabel{base, variant, action, static_cast<CharacterView>(v), static_cast<int>(frame)};
              sheet.cells.push_back(std::move(cell));
            }
          }
        }
      }
    }
    sheet.part = std::move(spec);
    return sheet;
  }
} // namespace AeCharacterLab
