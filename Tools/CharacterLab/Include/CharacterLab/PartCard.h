#pragma once

#include "CharacterLab/Appearance.h"
#include "CharacterLab/ImportSheet.h"

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// La ficha de una pieza publicada (5C.3, Docs 04 §10.2): identidad, fragmentos, cuadros, cobertura y dependencias, antes de editarla.
namespace AeCharacterLab {
  // Una pose de un fragmento: cuántos cuadros dibuja y el pivote del primero; varies dice si los demás lo cambian.
  struct FragmentPose {
    std::string action;
    CharacterView view = CharacterView::S;
    std::size_t frames = 0;
    CharacterPoint pivot;
    bool varies = false;
  };

  struct FragmentCard {
    std::string id;
    std::string layer;
    std::string socket;
    std::string channel; // vacío: no se tinta
    std::vector<std::string> variants; // vacío: todas
    std::vector<FragmentPose> poses; // por acción y en el orden del selector
  };

  struct PartCard {
    std::string id;
    std::string slot;
    std::vector<std::string> families;
    std::vector<std::string> variants;
    std::vector<std::string> channels;
    bool visibilityEditable = false;
    bool mirror = false;
    std::vector<std::string> hides;
    std::vector<std::string> excludes;
    bool local = false; // del propio catálogo; una importada se edita en el suyo
    std::vector<std::string> rigs; // los del catálogo para los que está dibujada
    std::vector<FragmentCard> fragments;
    std::vector<std::pair<std::string, std::string>> accepted; // definición y slot que la admiten
    std::vector<std::string> appearances; // las guardadas del proyecto que la llevan
  };

  // La ficha de una pieza del catálogo abierto, con las apariencias guardadas del proyecto que la llevan; vacía si no existe.
  std::optional<PartCard> CardOf(const std::filesystem::path &root, std::string_view project, const CharacterCatalog2D &catalog, std::string_view part);

  // La cobertura de la pieza sola en un rig y una variante: por acción y salida del selector, la primera alternativa que cubre.
  std::vector<CoverageRow> PartCoverage(const CharacterCatalog2D &catalog, const CharacterRig2D &rig, std::string_view part, std::string_view variant);

  // El arte publicado de una pieza como hoja de la mesa (04 §9.1, «Editar pieza existente»): su página y una celda por cuadro con su pivote.
  struct PartSheet {
    std::string png; // los bytes de la página
    Bitmap image;
    std::string source; // la clave de la página, solo para mostrarla
    std::vector<ImportCell> cells;
    PartSpec part;
  };

  std::optional<PartSheet> SheetOfPart(const std::filesystem::path &content, const CharacterCatalog2D &catalog, std::string_view part, std::string &problem);
} // namespace AeCharacterLab
