#include "CharacterLab/RigParts.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <optional>

namespace AeCharacterLab {
  namespace {
    std::string ViewText(CharacterView view) { return std::string(CharacterViewName(view)); }

    const CharacterFragment2D *FindFragment(const CharacterPart2D &art, std::string_view fragment) {
      const auto found = std::ranges::find_if(art.fragments, [&](const CharacterFragment2D &candidate) { return candidate.id == fragment; });
      return found != art.fragments.end() ? &*found : nullptr;
    }

    // Dónde se midió un extremo: para decir qué dos cuadros no caben en el mismo dibujo.
    struct Measure {
      int value = 0;
      std::string action;
      CharacterView view = CharacterView::S;
      std::size_t frame = 0;
    };

    std::string Where(const Measure &measure) {
      return "action '" + measure.action + "', view " + ViewText(measure.view) + ", frame " + std::to_string(measure.frame);
    }

    // Los extremos que pide cada cuadro para una región: el menor y el mayor en cada eje.
    struct Span {
      bool used = false;
      Measure minX, maxX, minY, maxY;
    };

    void Widen(Span &span, CharacterPoint point, const std::string &action, CharacterView view, std::size_t frame) {
      const Measure x{point.x, action, view, frame};
      const Measure y{point.y, action, view, frame};
      if (!span.used) {
        span.used = true;
        span.minX = span.maxX = x;
        span.minY = span.maxY = y;
        return;
      }
      if (x.value < span.minX.value) {
        span.minX = x;
      }
      if (x.value > span.maxX.value) {
        span.maxX = x;
      }
      if (y.value < span.minY.value) {
        span.minY = y;
      }
      if (y.value > span.maxY.value) {
        span.maxY = y;
      }
    }
  } // namespace

  std::vector<std::string> PartsOn(const CharacterCatalog2D &catalog, std::string_view rig) {
    std::vector<std::string> parts;
    for (const CharacterDefinition &definition : catalog.Model().Definitions()) {
      const CharacterRig2D *used = catalog.RigOf(definition.id);
      if (used == nullptr || used->id != rig) {
        continue;
      }
      for (const CharacterSlot &slot : definition.slots) {
        for (const std::string &reference : slot.accepts) {
          if (catalog.FindArt(reference) != nullptr && std::ranges::find(parts, reference) == parts.end()) {
            parts.push_back(reference);
          }
        }
      }
    }
    return parts;
  }

  std::vector<RigFragment> FragmentsOn(const CharacterCatalog2D &catalog, std::string_view rig) {
    std::vector<RigFragment> fragments;
    for (const std::string &part : PartsOn(catalog, rig)) {
      for (const CharacterFragment2D &fragment : catalog.FindArt(part)->fragments) {
        fragments.push_back(RigFragment{part, fragment.id, fragment.socket, fragment.layer});
      }
    }
    return fragments;
  }

  std::vector<OpenUnion> OpenUnions(const RigDraft &rig, const CharacterCatalog2D &catalog) {
    std::vector<OpenUnion> open;
    for (const std::string &part : PartsOn(catalog, rig.id)) {
      const CharacterPart2D &art = *catalog.FindArt(part);
      for (const CharacterFragment2D &fragment : art.fragments) {
        const std::optional<std::size_t> own = rig.SocketIndex(fragment.socket);
        if (!own) {
          continue; // un socket que el rig ya no tiene lo dice la validación
        }
        for (const auto &[action, views] : fragment.poses) {
          const auto posed = rig.poses.find(action);
          if (posed == rig.poses.end()) {
            continue;
          }
          for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
            const RigFrames &frames = posed->second[v];
            if (views[v].empty() || frames.size() != views[v].size()) {
              continue; // solo las vistas dibujadas que comparten la pieza y el rig
            }
            for (std::size_t f = 0; f < frames.size(); ++f) {
              if (views[v][f] >= art.regions.size() || *own >= frames[f].size()) {
                continue;
              }
              const CharacterRegion2D &region = art.regions[views[v][f]];
              for (const auto &[socket, point] : region.ends) {
                const std::optional<std::size_t> target = rig.SocketIndex(socket);
                if (!target || *target >= frames[f].size()) {
                  continue;
                }
                // La misma cuenta que el Character System: con el pivote sobre su socket, el extremo debe tocar el otro.
                const CharacterPoint end{frames[f][*own].x + point.x - region.pivot.x, frames[f][*own].y + point.y - region.pivot.y};
                const int gap = std::max(std::abs(end.x - frames[f][*target].x), std::abs(end.y - frames[f][*target].y));
                if (gap > CHARACTER_UNION_TOLERANCE) {
                  OpenUnion found;
                  found.part = part;
                  found.fragment = fragment.id;
                  found.region = region.id;
                  found.action = action;
                  found.view = static_cast<CharacterView>(v);
                  found.frame = f;
                  found.socket = socket;
                  found.end = end;
                  found.target = frames[f][*target];
                  found.gap = gap;
                  open.push_back(std::move(found));
                }
              }
            }
          }
        }
      }
    }
    return open;
  }

  std::vector<EndChange> UnionEnds(const CharacterCatalog2D &catalog, const CharacterRig2D &rig, std::string_view part, std::string_view fragment,
                                   std::string_view target, std::vector<std::string> &problems) {
    std::vector<EndChange> changes;
    const CharacterPart2D *art = catalog.FindArt(part);
    const CharacterFragment2D *found = art != nullptr ? FindFragment(*art, fragment) : nullptr;
    if (found == nullptr) {
      problems.push_back("the part '" + std::string(part) + "' has no fragment '" + std::string(fragment) + "'");
      return changes;
    }
    const std::optional<std::size_t> own = rig.SocketIndex(found->socket);
    const std::optional<std::size_t> other = rig.SocketIndex(target);
    if (!own || !other) {
      problems.push_back("the rig '" + rig.id + "' has no socket '" + (own ? std::string(target) : found->socket) + "'");
      return changes;
    }
    if (*own == *other) {
      problems.push_back("the fragment '" + found->id + "' already sits on the socket '" + std::string(target) + "': a union joins it to another one");
      return changes;
    }
    // Lo que pide cada cuadro para cada dibujo: el punto que cae sobre el otro socket con el pivote en el suyo.
    std::map<std::size_t, Span> spans;
    for (const auto &[action, views] : found->poses) {
      const auto posed = rig.poses.find(action);
      if (posed == rig.poses.end()) {
        continue;
      }
      for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
        const CharacterPoseFrames2D &frames = posed->second[v];
        if (views[v].empty() || frames.size() != views[v].size()) {
          continue;
        }
        for (std::size_t f = 0; f < frames.size(); ++f) {
          if (views[v][f] >= art->regions.size()) {
            continue;
          }
          const CharacterRegion2D &region = art->regions[views[v][f]];
          const CharacterPoint point{region.pivot.x + frames[f][*other].x - frames[f][*own].x, region.pivot.y + frames[f][*other].y - frames[f][*own].y};
          Widen(spans[views[v][f]], point, action, static_cast<CharacterView>(v), f);
        }
      }
    }
    if (spans.empty()) {
      problems.push_back("the fragment '" + found->id + "' has no drawing in a view the rig '" + rig.id + "' authors");
      return changes;
    }
    const int reach = 2 * CHARACTER_UNION_TOLERANCE; // el punto medio queda a la tolerancia de los dos extremos
    for (const auto &[index, span] : spans) {
      const CharacterRegion2D &region = art->regions[index];
      const bool wideX = span.maxX.value - span.minX.value > reach;
      const bool wideY = span.maxY.value - span.minY.value > reach;
      if (wideX || wideY) {
        const Measure &low = wideX ? span.minX : span.minY;
        const Measure &high = wideX ? span.maxX : span.maxY;
        problems.push_back("the drawing '" + region.id + "' of fragment '" + found->id + "' cannot reach the socket '" + std::string(target) + "' in every frame: it is " +
                           std::to_string(high.value - low.value) + " px further in " + Where(high) + " than in " + Where(low) + " (at most " + std::to_string(reach) +
                           "); give one of them its own drawing");
        continue;
      }
      EndChange change;
      change.region = region.id;
      change.socket = std::string(target);
      change.point = CharacterPoint{span.minX.value + (span.maxX.value - span.minX.value) / 2, span.minY.value + (span.maxY.value - span.minY.value) / 2};
      changes.push_back(std::move(change));
    }
    if (!problems.empty()) {
      changes.clear(); // o todos los dibujos del fragmento o ninguno: una unión a medias engaña
    }
    return changes;
  }

  std::vector<EndChange> DropUnion(const CharacterCatalog2D &catalog, std::string_view part, std::string_view fragment, std::string_view target) {
    std::vector<EndChange> changes;
    const CharacterPart2D *art = catalog.FindArt(part);
    const CharacterFragment2D *found = art != nullptr ? FindFragment(*art, fragment) : nullptr;
    if (found == nullptr) {
      return changes;
    }
    std::vector<std::size_t> seen;
    for (const auto &[action, views] : found->poses) {
      for (const std::vector<std::size_t> &frames : views) {
        for (const std::size_t index : frames) {
          if (index >= art->regions.size() || std::ranges::find(seen, index) != seen.end()) {
            continue;
          }
          seen.push_back(index);
          const CharacterRegion2D &region = art->regions[index];
          if (std::ranges::any_of(region.ends, [&](const auto &end) { return end.first == target; })) {
            EndChange change;
            change.region = region.id;
            change.socket = std::string(target);
            changes.push_back(std::move(change));
          }
        }
      }
    }
    return changes;
  }
} // namespace AeCharacterLab
