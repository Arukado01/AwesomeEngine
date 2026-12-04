#pragma once

#include "Graphics/Characters/CharacterAppearance.h"
#include "Graphics/Characters/CharacterCatalog2D.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Ensamblaje de personaje, se aplica solo si valida.
namespace AeCharacterLab {
  // La pieza usa capas y sockets de ese rig.
  bool DrawnForRig(const CharacterRig2D &rig, const CharacterPart2D &art);

  // Piezas que podrían ir en un slot.
  std::vector<std::string> CompatibleParts(const CharacterCatalog2D &catalog, const CharacterDefinition &definition, std::string_view slot);

  // Slot de un problema de validación, o vacío.
  std::string SlotOf(const CharacterDefinition &definition, const CharacterProblem &problem);

  // Origen de una salida del selector en una acción.
  struct CoverageCell {
    CharacterView view = CharacterView::S;
    std::optional<CharacterViewSource> source;
  };

  // Acción del rig con su clip y salidas.
  struct CoverageRow {
    std::string action;
    std::string clip;
    int frames = 0;
    std::vector<CoverageCell> cells;
  };

  // Cobertura de una apariencia validada.
  std::vector<CoverageRow> Coverage(const CharacterCatalog2D &catalog, const CharacterAppearance &validated, std::vector<std::string> &problems);

  class AppearanceDraft {
  private:
    std::shared_ptr<const CharacterCatalog2D> catalog_;
    CharacterAppearance applied_; // la última válida, la de los actores
    CharacterAppearance editing_; // la que se está tocando

    AppearanceDraft() = default;
    CharacterSelection *Selection(std::string_view slot); // nullptr si el slot no tiene pieza

  public:
    // Definición con su apariencia inicial.
    static std::optional<AppearanceDraft> Start(std::shared_ptr<const CharacterCatalog2D> catalog, std::string_view definition, CharacterProblems &problems);

    const std::shared_ptr<const CharacterCatalog2D> &Catalog() const { return catalog_; }
    const CharacterDefinition *Definition() const; // la de la apariencia, en el modelo del catálogo
    const CharacterAppearance &Applied() const { return applied_; }
    const CharacterAppearance &Editing() const { return editing_; }
    bool Dirty() const { return editing_ != applied_; }

    // Cambios en edición que se validan al aplicar.
    void SetPart(std::string_view slot, std::string_view part); // vacía deja el slot sin pieza
    void SetVariant(std::string_view slot, std::string_view variant);
    void SetColor(std::string_view slot, std::string_view channel, CharacterColor color);
    void SetVisible(std::string_view slot, bool visible);

    // Valida la edición y, si vale, pasa a aplicada.
    bool Apply(CharacterProblems &problems);
    // Abre una apariencia si es de la definición y valida.
    bool Load(const CharacterAppearance &appearance, CharacterProblems &problems);
    void Cancel(); // la que se edita vuelve a la última aplicada

    // Cambia de versión de catálogo conservando lo que valide.
    bool Rebase(std::shared_ptr<const CharacterCatalog2D> catalog, CharacterProblems &problems);
  };
} // namespace AeCharacterLab
