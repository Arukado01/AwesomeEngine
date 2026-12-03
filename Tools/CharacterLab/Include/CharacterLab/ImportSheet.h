#pragma once

#include "CharacterLab/Bitmap.h"
#include "CharacterLab/Raster.h"

#include "Graphics/Characters/CharacterCatalog2D.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Mesa de importación que corta y etiqueta hojas.
namespace AeCharacterLab {
  inline constexpr std::size_t MAX_CELLS = CHARACTER_MAX_REGIONS; // las regiones que admite una pieza
  inline constexpr std::size_t MAX_LAYOUT_FIELDS = 6; // campos de una distribución en cada eje
  inline constexpr std::size_t MAX_PART_FRAGMENTS = 64; // fragmentos de una pieza, como en el Character System
  inline constexpr std::size_t MAX_LABEL_BYTES = 64; // un ID del catálogo

  // Rectángulo de la hoja en píxeles.
  struct CellRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool Contains(int px, int py) const { return px >= x && py >= y && px < x + width && py < y + height; }
    bool operator==(const CellRect &) const = default;
  };

  // Rejilla regular de la hoja.
  struct GridSpec {
    int originX = 0;
    int originY = 0;
    int cellWidth = 32;
    int cellHeight = 32;
    int spacingX = 0;
    int spacingY = 0;
    int columns = 1;
    int rows = 1;

    bool operator==(const GridSpec &) const = default;
  };

  GridSpec FitGrid(int imageWidth, int imageHeight, GridSpec spec); // las columnas y filas enteras que caben desde el origen
  CellRect GridCell(const GridSpec &spec, int column, int row);
  int IncompleteCells(const GridSpec &spec, int imageWidth, int imageHeight); // celdas que se salen de la imagen
  // Regiones con alfa, en orden de lectura y hasta limit.
  std::vector<CellRect> AlphaRegions(const Bitmap &image, std::size_t limit = MAX_CELLS);
  std::optional<CellRect> OpaqueBounds(const Bitmap &image, const CellRect &rect); // vacío si no tiene ningún píxel visible

  // Cómo se cortaron las celdas por última vez.
  enum class CutMode : std::uint8_t { Whole, Grid, Manual, Alpha };
  std::string_view CutModeName(CutMode mode); // "whole", "grid", "manual" o "alpha"
  std::optional<CutMode> ParseCutMode(std::string_view name);

  // Lo que es una celda dentro de la pieza.
  struct CellLabel {
    std::string fragment; // fragmentId, o el primero de la pieza
    std::string variant; // vacío en todas las variantes
    std::string action; // acción del rig, vacía sin etiquetar
    std::optional<CharacterView> view;
    int frame = -1; // -1 sin cuadro

    bool Complete() const { return !action.empty() && view.has_value() && frame >= 0; }
    bool operator==(const CellLabel &) const = default;
  };

  struct ImportCell {
    CellRect rect; // en la hoja, sin recortar
    int column = -1; // en la rejilla, o -1
    int row = -1;
    bool kept = true; // false si se descarta
    bool blank = false; // vacía a propósito, se publica transparente
    std::optional<Point> pivot; // en la celda, o el de la hoja
    CellLabel label;

    bool operator==(const ImportCell &) const = default;
  };

  // Fragmento con capa, socket y canal de tinte.
  struct FragmentSpec {
    std::string id;
    std::string layer;
    std::string socket;
    std::string channel; // vacío sin tinte

    bool operator==(const FragmentSpec &) const = default;
  };

  // Pieza que se prepara y su rig de vista previa.
  struct PartSpec {
    std::string id; // partId
    std::string slot;
    std::string family;
    std::string rig; // rigId de la definición de vista previa
    std::vector<std::string> variants; // declaradas, o "standard" si no hay
    std::vector<std::string> channels;
    bool mirror = false; // admite reflejar sus vistas
    std::vector<FragmentSpec> fragments;

    bool operator==(const PartSpec &) const = default;
  };

  // Distribución que descompone filas y columnas en campos.
  enum class FieldRole : std::uint8_t { Frame, Action, View, Variant, Fragment, Pick, Ignore };
  std::string_view FieldRoleName(FieldRole role); // "frame", "action", "view", "variant", "fragment", "pick" o "ignore"
  std::optional<FieldRole> ParseFieldRole(std::string_view name);

  struct LayoutField {
    std::string name; // nombre que usa la hoja
    int count = 1; // valores del campo
    FieldRole role = FieldRole::Ignore;
    std::vector<std::string> values; // nombre de cada valor
    int pick = 0; // con Pick, el valor que entra

    bool operator==(const LayoutField &) const = default;
  };

  // Campos del más rápido al más lento en filas y columnas.
  struct SheetLayout {
    std::vector<LayoutField> columns;
    std::vector<LayoutField> rows;

    bool operator==(const SheetLayout &) const = default;
  };

  // Arte recortado de una celda con su pivote.
  struct CellRegion {
    CellRect rect;
    Point pivot;
  };

  // Región del registro y su origen en la hoja.
  struct PreparedRegion {
    std::string id;
    CellRect rect; // en la hoja, ya recortado
    bool blank = false; // vacía a propósito, siempre transparente
  };

  // Registro de la pieza en formato de catálogo.
  struct PreparedPart {
    std::string bytes; // JSON canónico
    std::size_t regions = 0;
    std::vector<std::string> variants; // las que declara
    std::vector<PreparedRegion> rects; // una por región, en el orden del registro
  };

  class ImportSheet {
  private:
    Bitmap image_;
    std::string source_; // nombre del archivo original, solo para mostrarlo
    std::string sha256_; // huella de los bytes del PNG importado
    CutMode mode_ = CutMode::Whole;
    GridSpec grid_;
    Point pivot_; // el de la hoja, en cada celda
    bool trim_ = true; // recorta la transparencia de cada celda conservando su pivote
    std::vector<ImportCell> cells_;
    PartSpec part_;
    SheetLayout layout_;
    std::uint64_t revision_ = 0; // sube con cada cambio

    ImportSheet() = default;
    bool Changed(bool changed); // sube la revisión si cambió algo y lo devuelve
    std::vector<std::size_t> Valid(std::vector<std::size_t> indices) const; // sin repetir, ordenados y dentro de la lista
    bool InImage(const CellRect &rect) const;

  public:
    // Hoja nueva con una celda y el pivote abajo.
    static std::optional<ImportSheet> Create(Bitmap image, std::string source, std::string sha256, std::string &problem);
    // Hoja leída de un borrador y comprobada.
    static std::optional<ImportSheet> Restore(Bitmap image, std::string source, std::string sha256, CutMode mode, GridSpec grid, Point pivot, bool trim,
                                              std::vector<ImportCell> cells, PartSpec part, SheetLayout layout, std::string &problem);

    const Bitmap &Image() const { return image_; }
    const std::string &Source() const { return source_; }
    const std::string &Sha256() const { return sha256_; }
    CutMode Mode() const { return mode_; }
    const GridSpec &Grid() const { return grid_; }
    Point DefaultPivot() const { return pivot_; }
    bool Trim() const { return trim_; }
    const std::vector<ImportCell> &Cells() const { return cells_; }
    const PartSpec &Part() const { return part_; }
    const SheetLayout &Layout() const { return layout_; }
    std::uint64_t Revision() const { return revision_; }

    // Cada corte sustituye celdas y etiquetas.
    bool CutWhole();
    bool CutGrid(const GridSpec &spec, std::string &problem); // solo celdas enteras
    bool CutAlpha(std::string &problem); // una celda por componente visible

    // Retoques manuales de celdas.
    bool AddCell(const CellRect &rect, std::string &problem);
    bool SetCellRect(std::size_t index, const CellRect &rect, std::string &problem);
    bool RemoveCells(std::vector<std::size_t> indices);
    bool MergeCells(std::vector<std::size_t> indices, std::string &problem); // une en una caja con la etiqueta de la primera
    bool SplitCell(std::size_t index, bool vertical, int at, std::string &problem); // corta en la columna o fila at de la celda
    bool SetKept(std::vector<std::size_t> indices, bool kept);
    bool SetBlank(std::vector<std::size_t> indices, bool blank);
    std::size_t DiscardEmpty(); // descarta celdas sin píxeles visibles

    // Recortar en (dx, dy) desplaza el pivote igual.
    bool SetDefaultPivot(Point pivot);
    bool SetPivot(std::vector<std::size_t> indices, std::optional<Point> pivot); // vacío vuelve al de la hoja
    bool SetTrim(bool trim);
    Point PivotOf(std::size_t index) const; // en la celda
    std::optional<CellRegion> RegionOf(std::size_t index) const; // vacío si la celda no tiene arte

    // Etiquetas de un conjunto de celdas, corregibles cuadro a cuadro.
    bool SetFragment(std::vector<std::size_t> indices, const std::string &fragment);
    bool SetVariant(std::vector<std::size_t> indices, const std::string &variant);
    bool SetAction(std::vector<std::size_t> indices, const std::string &action);
    bool SetView(std::vector<std::size_t> indices, std::optional<CharacterView> view);
    bool Number(std::vector<std::size_t> indices, int first); // cuadros first, first + 1... en orden de lectura
    // Numera las celdas sin cuadro de cada pose.
    std::size_t NumberUnframed();
    bool ClearLabels(std::vector<std::size_t> indices);

    bool SetPart(PartSpec part);
    bool SetLayout(SheetLayout layout);
    // Aplica la distribución a las celdas de la rejilla.
    bool ApplyLayout(std::string &problem);
    std::string CheckLayout(const SheetLayout &layout) const; // vacío si sirve para esta rejilla

    // Construye el registro de la pieza desde las celdas.
    std::optional<PreparedPart> BuildPart(std::string_view pageId, std::vector<std::string> &problems) const;
  };

  std::string RegionId(const std::string &fragment, const CellLabel &label); // "<fragmento>.<acción>.<vista>.<cuadro>", en minúsculas
} // namespace AeCharacterLab
