#pragma once

#include "Graphics/Characters/CharacterAppearance.h"
#include "Graphics/Characters/CharacterCatalog2D.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Ensamblaje de un personaje (Docs 04 §6.2, pasos 4 a 9; 5C.1): la apariencia que se edita solo pasa a aplicada si el Character System la valida.
namespace AeCharacterLab {
  // Una pieza dibujada para ese rig: cada fragmento va a una de sus capas y a uno de sus sockets.
  bool DrawnForRig(const CharacterRig2D &rig, const CharacterPart2D &art);

  // Piezas del catálogo, en su orden, que podrían ir en un slot: lo ocupan, admiten la familia y están dibujadas para el rig; también las admitidas.
  std::vector<std::string> CompatibleParts(const CharacterCatalog2D &catalog, const CharacterDefinition &definition, std::string_view slot);

  // El slot de un problema de la validación («slots.<slot>.<campo>»), que puede llevar puntos como «tool.right»; vacío si no es de un slot.
  std::string SlotOf(const CharacterDefinition &definition, const CharacterProblem &problem);

  // De dónde sale una salida del selector en una acción, para todo lo equipado; vacío si nada la cubre.
  struct CoverageCell {
    CharacterView view = CharacterView::S;
    std::optional<CharacterViewSource> source;
  };

  // Una acción del rig con su clip y cada salida del selector, en su orden.
  struct CoverageRow {
    std::string action;
    std::string clip;
    int frames = 0;
    std::vector<CoverageCell> cells;
  };

  // La cobertura de una apariencia validada (04 §6.2, pasos 7 y 9); lo que no se resuelve deja la acción, su clip, la vista y las piezas.
  std::vector<CoverageRow> Coverage(const CharacterCatalog2D &catalog, const CharacterAppearance &validated, std::vector<std::string> &problems);

  class AppearanceDraft {
  private:
    std::shared_ptr<const CharacterCatalog2D> catalog_;
    CharacterAppearance applied_; // la última que validó: la que llevan los actores
    CharacterAppearance editing_; // la que se está tocando

    AppearanceDraft() = default;
    CharacterSelection *Selection(std::string_view slot); // nullptr si el slot no tiene pieza

  public:
    // Una definición del catálogo con su apariencia inicial: las reservas de los slots obligatorios, su primera variante y en blanco.
    static std::optional<AppearanceDraft> Start(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition, CharacterProblems &problems);

    const std::shared_ptr<const CharacterCatalog2D> &Catalog() const { return catalog_; }
    const CharacterDefinition *Definition() const; // la de la apariencia, en el modelo del catálogo
    const CharacterAppearance &Applied() const { return applied_; }
    const CharacterAppearance &Editing() const { return editing_; }
    bool Dirty() const { return editing_ != applied_; }

    // Cambios en la apariencia en edición; se validan al aplicar.
    void SetPart(std::string_view slot, std::string_view part); // vacía: el slot opcional se queda sin pieza; otra pieza, su primera variante
    void SetVariant(std::string_view slot, std::string_view variant);
    void SetColor(std::string_view slot, std::string_view channel, CharacterColor color);
    void SetVisible(std::string_view slot, bool visible);

    // Valida la que se edita con el Character System; si vale, pasa a aplicada ya normalizada. Si no, la aplicada no cambia.
    bool Apply(CharacterProblems &problems);
    // Una apariencia abierta (5C.2), aplicada y en edición, si es de la misma definición y valida con el catálogo; si no, nada cambia.
    bool Load(const CharacterAppearance &appearance, CharacterProblems &problems);
    void Cancel(); // la que se edita vuelve a la última aplicada

    // Otra versión del mismo catálogo, como la que nace al publicar: conserva lo elegido si valida en ella; si no, vuelve a la inicial.
    bool Rebase(std::shared_ptr<const CharacterCatalog2D> catalog, CharacterProblems &problems);
  };
} // namespace AeCharacterLab
