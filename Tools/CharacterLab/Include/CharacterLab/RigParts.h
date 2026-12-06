#pragma once

#include "CharacterLab/Publish.h"
#include "CharacterLab/RigDocument.h"

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Piezas sobre un rig, sus fragmentos y uniones.
namespace AeCharacterLab {
  // Piezas que dibujan sobre un rig publicado.
  std::vector<std::string> PartsOn(const CharacterCatalog2D &catalog, std::string_view rig);

  // Fragmento de una pieza con su socket y capa.
  struct RigFragment {
    std::string part;
    std::string fragment;
    std::string socket;
    std::string layer;

    bool operator==(const RigFragment &) const = default;
  };
  std::vector<RigFragment> FragmentsOn(const CharacterCatalog2D &catalog, std::string_view rig); // los de todas sus piezas, en su orden

  // Dibujo final de cada cuadro de un fragmento.
  std::vector<std::string> PieceFrames(const RigDraft &rig, const CharacterCatalog2D &catalog, std::string_view part, std::string_view fragment,
                                       std::string_view action, CharacterView view);

  // Unión abierta más allá de la tolerancia.
  struct OpenUnion {
    std::string part;
    std::string fragment;
    std::string region;
    std::string action;
    CharacterView view = CharacterView::S;
    std::size_t frame = 0;
    std::string socket; // el que debía tocar
    CharacterPoint end; // dónde cae el extremo, en el lienzo del rig
    CharacterPoint target; // dónde está ese socket en el cuadro
    int gap = 0; // píxeles que los separan, en el peor eje

    bool operator==(const OpenUnion &) const = default;
  };
  // Uniones que el rig en edición abre en las piezas.
  std::vector<OpenUnion> OpenUnions(const RigDraft &rig, const CharacterCatalog2D &catalog);

  // Une un fragmento a otro socket en todos sus cuadros.
  std::vector<EndChange> UnionEnds(const CharacterCatalog2D &catalog, const CharacterRig2D &rig, std::string_view part, std::string_view fragment,
                                   std::string_view target, std::vector<std::string> &problems);
  // Quita esa unión de los dibujos del fragmento.
  std::vector<EndChange> DropUnion(const CharacterCatalog2D &catalog, std::string_view part, std::string_view fragment, std::string_view target);
} // namespace AeCharacterLab
