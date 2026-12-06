#pragma once

#include "CharacterLab/Publish.h"
#include "CharacterLab/RigDocument.h"

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Las piezas sobre un rig (5D.3, Docs 04 §12.1 y §18): cuáles dibujan en él, qué fragmentos cuelgan de cada socket, dónde se abre una unión
// en un cuadro del rig en edición y qué extremo de cada dibujo toca hoy otro socket.
namespace AeCharacterLab {
  // Las piezas que dibujan sobre un rig publicado: las que admiten las definiciones que lo usan, una vez cada una y en su orden.
  std::vector<std::string> PartsOn(const CharacterCatalog2D &catalog, std::string_view rig);

  // Un fragmento de una de esas piezas, con el socket y la capa donde va.
  struct RigFragment {
    std::string part;
    std::string fragment;
    std::string socket;
    std::string layer;

    bool operator==(const RigFragment &) const = default;
  };
  std::vector<RigFragment> FragmentsOn(const CharacterCatalog2D &catalog, std::string_view rig); // los de todas sus piezas, en su orden

  // El dibujo de cada cuadro de un fragmento en una acción y una vista del rig en edición (5E.2), como quedará al publicarlo: el elegido en la
  // línea de tiempo; si no, el publicado, siguiendo a los cuadros de su clip si cambiaron; y en una acción o una vista que el rig dibuja de
  // nuevo, su dibujo de reposo sostenido. Vacío si el fragmento no dibuja esa vista.
  std::vector<std::string> PieceFrames(const RigDraft &rig, const CharacterCatalog2D &catalog, std::string_view part, std::string_view fragment,
                                       std::string_view action, CharacterView view);

  // Una unión abierta: en un cuadro, el extremo de una región cae a más de CHARACTER_UNION_TOLERANCE píxeles del socket que debe tocar.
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
  // Las uniones que el rig en edición abre en las piezas publicadas que dibujan sobre él, como las dirá la validación (open-union), con el
  // dibujo que cada cuadro tendrá al publicarlo (PieceFrames).
  std::vector<OpenUnion> OpenUnions(const RigDraft &rig, const CharacterCatalog2D &catalog);

  // Une un fragmento a otro socket del rig publicado: para cada dibujo suyo, el punto que cae sobre target con su pivote en el socket del
  // fragmento, medido en todos los cuadros que lo usan. Si un dibujo no puede tocarlo en todos (el hueso cambia de largo más de lo que
  // admite la tolerancia), lo dice con sus cuadros: ese cuadro necesita su propio dibujo (04 §18).
  std::vector<EndChange> UnionEnds(const CharacterCatalog2D &catalog, const CharacterRig2D &rig, std::string_view part, std::string_view fragment,
                                   std::string_view target, std::vector<std::string> &problems);
  // Quita esa unión de los dibujos del fragmento que la tienen.
  std::vector<EndChange> DropUnion(const CharacterCatalog2D &catalog, std::string_view part, std::string_view fragment, std::string_view target);
} // namespace AeCharacterLab
