#include "CharacterLab/ImportSheet.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace AeCharacterLab {
  namespace {
    using OrderedJson = nlohmann::ordered_json;

    constexpr int MAX_GRID_SIDE = 16384; // columnas o filas de una rejilla
    constexpr int MAX_FIELD_COUNT = 4096; // valores de un campo de la distribución
    constexpr int MAX_PIVOT = 65536; // un pivote puede caer fuera de la celda, pero no tan lejos
    constexpr int MAX_FRAME = 255; // cuadros de una pose, como en el Character System
    constexpr std::size_t MAX_LIST = 64; // variantes o canales de una pieza
    constexpr std::size_t NAMED = 8; // celdas que se nombran una a una en un problema; del resto solo se cuentan

    constexpr std::string_view MODE_NAMES[] = {"whole", "grid", "manual", "alpha"};
    constexpr std::string_view ROLE_NAMES[] = {"frame", "action", "view", "variant", "fragment", "pick", "ignore"};

    std::string Lower(std::string_view text) {
      std::string lower(text);
      std::ranges::transform(lower, lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
      return lower;
    }

    // «celda 3», «celdas 3 y 7», «celdas 3, 7, 9 y 4 más».
    std::string CellList(const std::vector<std::size_t> &cells) {
      std::string text = cells.size() == 1 ? "cell " : "cells ";
      const std::size_t named = std::min(cells.size(), NAMED);
      for (std::size_t i = 0; i < named; ++i) {
        text += (i == 0 ? "" : (i + 1 == named && cells.size() == named ? " and " : ", ")) + std::to_string(cells[i]);
      }
      if (cells.size() > named) {
        text += " and " + std::to_string(cells.size() - named) + " more";
      }
      return text;
    }

    // Las etiquetas que le faltan a una celda (1 acción, 2 vista, 4 cuadro), en el orden de la pestaña Etiquetas: «view or frame».
    std::string MissingLabels(int mask) {
      std::vector<std::string> names;
      for (const auto &[bit, name] : {std::pair{1, "action"}, std::pair{2, "view"}, std::pair{4, "frame"}}) {
        if ((mask & bit) != 0) {
          names.emplace_back(name);
        }
      }
      std::string text;
      for (std::size_t i = 0; i < names.size(); ++i) {
        text += (i == 0 ? "" : (i + 1 == names.size() ? " or " : ", ")) + names[i];
      }
      return text;
    }

    bool FitsLabel(const std::string &text) { return text.size() <= MAX_LABEL_BYTES; }

    bool SaneGrid(const GridSpec &spec) {
      return spec.cellWidth >= 1 && spec.cellHeight >= 1 && spec.spacingX >= 0 && spec.spacingY >= 0 && spec.originX >= 0 && spec.originY >= 0 &&
             spec.columns >= 1 && spec.rows >= 1 && spec.columns <= MAX_GRID_SIDE && spec.rows <= MAX_GRID_SIDE && spec.cellWidth <= MAX_GRID_SIDE &&
             spec.cellHeight <= MAX_GRID_SIDE && spec.spacingX <= MAX_GRID_SIDE && spec.spacingY <= MAX_GRID_SIDE;
    }

    bool SanePivot(Point pivot) { return std::abs(pivot.x) <= MAX_PIVOT && std::abs(pivot.y) <= MAX_PIVOT; }

    bool SaneHash(const std::string &sha256) {
      return sha256.size() == 64 && std::ranges::all_of(sha256, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
    }

    // Una celda conservada y sin etiquetar con ese rectángulo.
    ImportCell CellOf(const CellRect &rect) {
      ImportCell cell;
      cell.rect = rect;
      return cell;
    }

    // El valor de cada campo para un índice de columna o de fila: el primero es el que cambia más deprisa.
    std::vector<int> Decompose(const std::vector<LayoutField> &fields, int index) {
      std::vector<int> values;
      for (const LayoutField &field : fields) {
        values.push_back(index % field.count);
        index /= field.count;
      }
      return values;
    }
  } // namespace

  GridSpec FitGrid(int imageWidth, int imageHeight, GridSpec spec) {
    spec.columns = 1;
    spec.rows = 1;
    if (spec.cellWidth < 1 || spec.cellHeight < 1 || spec.spacingX < 0 || spec.spacingY < 0 || spec.originX < 0 || spec.originY < 0) {
      return spec;
    }
    const auto fit = [](int size, int origin, int cell, int spacing) {
      return origin + cell > size ? 1 : std::min(MAX_GRID_SIDE, 1 + (size - origin - cell) / (cell + spacing));
    };
    spec.columns = fit(imageWidth, spec.originX, spec.cellWidth, spec.spacingX);
    spec.rows = fit(imageHeight, spec.originY, spec.cellHeight, spec.spacingY);
    return spec;
  }

  CellRect GridCell(const GridSpec &spec, int column, int row) {
    return {spec.originX + column * (spec.cellWidth + spec.spacingX), spec.originY + row * (spec.cellHeight + spec.spacingY), spec.cellWidth, spec.cellHeight};
  }

  int IncompleteCells(const GridSpec &spec, int imageWidth, int imageHeight) {
    if (!SaneGrid(spec)) {
      return 0;
    }
    int wholeColumns = 0;
    for (int column = 0; column < spec.columns; ++column) {
      wholeColumns += GridCell(spec, column, 0).x + spec.cellWidth <= imageWidth ? 1 : 0;
    }
    int wholeRows = 0;
    for (int row = 0; row < spec.rows; ++row) {
      wholeRows += GridCell(spec, 0, row).y + spec.cellHeight <= imageHeight ? 1 : 0;
    }
    const long long all = static_cast<long long>(spec.columns) * spec.rows;
    return static_cast<int>(std::min<long long>(all - static_cast<long long>(wholeColumns) * wholeRows, 1 << 30));
  }

  std::vector<CellRect> AlphaRegions(const Bitmap &image, std::size_t limit) {
    const int width = image.Width();
    const int height = image.Height();
    std::vector<std::uint8_t> seen(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0);
    std::vector<CellRect> regions;
    std::vector<Point> stack;
    const std::vector<Rgba> &pixels = image.Pixels();
    const auto at = [&](int x, int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); };
    for (int y = 0; y < height && regions.size() < limit; ++y) {
      for (int x = 0; x < width && regions.size() < limit; ++x) {
        if (seen[at(x, y)] != 0 || pixels[at(x, y)].a == 0) {
          continue;
        }
        // Relleno con pila y ocho vecinos: la caja del componente entero.
        int left = x, top = y, right = x, bottom = y;
        seen[at(x, y)] = 1;
        stack.push_back({x, y});
        while (!stack.empty()) {
          const Point point = stack.back();
          stack.pop_back();
          left = std::min(left, point.x);
          right = std::max(right, point.x);
          top = std::min(top, point.y);
          bottom = std::max(bottom, point.y);
          for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
              const int nx = point.x + dx;
              const int ny = point.y + dy;
              if ((dx != 0 || dy != 0) && nx >= 0 && ny >= 0 && nx < width && ny < height && seen[at(nx, ny)] == 0 && pixels[at(nx, ny)].a != 0) {
                seen[at(nx, ny)] = 1;
                stack.push_back({nx, ny});
              }
            }
          }
        }
        regions.push_back({left, top, right - left + 1, bottom - top + 1});
      }
    }
    std::ranges::sort(regions, [](const CellRect &a, const CellRect &b) { return std::tie(a.y, a.x, a.height, a.width) < std::tie(b.y, b.x, b.height, b.width); });
    return regions;
  }

  std::optional<CellRect> OpaqueBounds(const Bitmap &image, const CellRect &rect) {
    const int x0 = std::max(0, rect.x);
    const int y0 = std::max(0, rect.y);
    const int x1 = std::min(image.Width(), rect.x + rect.width);
    const int y1 = std::min(image.Height(), rect.y + rect.height);
    int left = x1, top = y1, right = x0 - 1, bottom = y0 - 1;
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        if (image.At(x, y).a != 0) {
          left = std::min(left, x);
          right = std::max(right, x);
          top = std::min(top, y);
          bottom = std::max(bottom, y);
        }
      }
    }
    if (right < left) {
      return std::nullopt;
    }
    return CellRect{left, top, right - left + 1, bottom - top + 1};
  }

  std::string_view CutModeName(CutMode mode) { return MODE_NAMES[static_cast<std::size_t>(mode)]; }

  std::optional<CutMode> ParseCutMode(std::string_view name) {
    for (std::size_t i = 0; i < std::size(MODE_NAMES); ++i) {
      if (MODE_NAMES[i] == name) {
        return static_cast<CutMode>(i);
      }
    }
    return std::nullopt;
  }

  std::string_view FieldRoleName(FieldRole role) { return ROLE_NAMES[static_cast<std::size_t>(role)]; }

  std::optional<FieldRole> ParseFieldRole(std::string_view name) {
    for (std::size_t i = 0; i < std::size(ROLE_NAMES); ++i) {
      if (ROLE_NAMES[i] == name) {
        return static_cast<FieldRole>(i);
      }
    }
    return std::nullopt;
  }

  std::string RegionId(const std::string &fragment, const CellLabel &label) {
    const std::string view = label.view ? Lower(CharacterViewName(*label.view)) : std::string("x");
    return fragment + "." + label.action + "." + view + "." + std::to_string(label.frame);
  }

  bool ImportSheet::Changed(bool changed) {
    if (changed) {
      ++revision_;
    }
    return changed;
  }

  std::vector<std::size_t> ImportSheet::Valid(std::vector<std::size_t> indices) const {
    std::ranges::sort(indices);
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    std::erase_if(indices, [&](std::size_t index) { return index >= cells_.size(); });
    return indices;
  }

  bool ImportSheet::InImage(const CellRect &rect) const {
    return rect.width >= 1 && rect.height >= 1 && rect.x >= 0 && rect.y >= 0 && rect.x + rect.width <= image_.Width() && rect.y + rect.height <= image_.Height();
  }

  std::optional<ImportSheet> ImportSheet::Create(Bitmap image, std::string source, std::string sha256, std::string &problem) {
    if (image.Width() < 1 || image.Height() < 1) {
      problem = "the image is empty";
      return std::nullopt;
    }
    if (!SaneHash(sha256)) {
      problem = "the image fingerprint must be 64 lowercase hexadecimal digits";
      return std::nullopt;
    }
    ImportSheet sheet;
    sheet.source_ = std::move(source);
    sheet.sha256_ = std::move(sha256);
    sheet.pivot_ = {image.Width() / 2, image.Height() - 1}; // abajo en el centro: los pies de un dibujo suelto
    sheet.grid_ = FitGrid(image.Width(), image.Height(), GridSpec{0, 0, std::min(32, image.Width()), std::min(32, image.Height()), 0, 0, 1, 1});
    sheet.image_ = std::move(image);
    sheet.cells_.push_back(CellOf({0, 0, sheet.image_.Width(), sheet.image_.Height()}));
    return sheet;
  }

  std::optional<ImportSheet> ImportSheet::Restore(Bitmap image, std::string source, std::string sha256, CutMode mode, GridSpec grid, Point pivot, bool trim,
                                                  std::vector<ImportCell> cells, PartSpec part, SheetLayout layout, std::string &problem) {
    std::optional<ImportSheet> sheet = Create(std::move(image), std::move(source), std::move(sha256), problem);
    if (!sheet) {
      return std::nullopt;
    }
    if (!SaneGrid(grid)) {
      problem = "the grid needs cells of at least 1x1, no negative origin or spacing and 1 to 16384 columns and rows";
      return std::nullopt;
    }
    if (!SanePivot(pivot)) {
      problem = "the sheet pivot is too far from its cells";
      return std::nullopt;
    }
    if (cells.size() > MAX_CELLS) {
      problem = "a sheet has at most " + std::to_string(MAX_CELLS) + " cells";
      return std::nullopt;
    }
    for (std::size_t i = 0; i < cells.size(); ++i) {
      const ImportCell &cell = cells[i];
      const std::string where = "cell " + std::to_string(i) + ": ";
      if (!sheet->InImage(cell.rect)) {
        problem = where + "its rectangle must be at least 1x1 and inside the " + std::to_string(sheet->image_.Width()) + "x" +
                  std::to_string(sheet->image_.Height()) + " image";
        return std::nullopt;
      }
      if ((cell.column < 0) != (cell.row < 0) || cell.column < -1 || cell.row < -1) {
        problem = where + "its grid position needs both a column and a row, or neither";
        return std::nullopt;
      }
      if (cell.pivot && !SanePivot(*cell.pivot)) {
        problem = where + "its pivot is too far from the cell";
        return std::nullopt;
      }
      const CellLabel &label = cell.label;
      if (!FitsLabel(label.fragment) || !FitsLabel(label.variant) || !FitsLabel(label.action) || label.frame < -1 || label.frame > MAX_FRAME) {
        problem = where + "its label needs IDs of at most 64 bytes and a frame from -1 to 255";
        return std::nullopt;
      }
    }
    if (part.fragments.size() > MAX_PART_FRAGMENTS || part.variants.size() > MAX_LIST || part.channels.size() > MAX_LIST) {
      problem = "a part has at most 64 fragments, 64 variants and 64 channels";
      return std::nullopt;
    }
    for (const std::string *text : {&part.id, &part.slot, &part.family, &part.rig}) {
      if (!FitsLabel(*text)) {
        problem = "the part IDs have at most 64 bytes";
        return std::nullopt;
      }
    }
    for (const auto *axis : {&layout.columns, &layout.rows}) {
      if (axis->size() > MAX_LAYOUT_FIELDS) {
        problem = "a layout has at most 6 fields for the columns and 6 for the rows";
        return std::nullopt;
      }
      for (const LayoutField &field : *axis) {
        if (field.count < 1 || field.count > MAX_FIELD_COUNT || field.values.size() > static_cast<std::size_t>(field.count) || field.pick < 0 ||
            field.pick >= field.count || field.name.size() > MAX_LABEL_BYTES) {
          problem = "layout field '" + field.name + "': it needs 1 to 4096 values, at most one name per value and a picked value among them";
          return std::nullopt;
        }
      }
    }
    sheet->mode_ = mode;
    sheet->grid_ = grid;
    sheet->pivot_ = pivot;
    sheet->trim_ = trim;
    sheet->cells_ = std::move(cells);
    sheet->part_ = std::move(part);
    sheet->layout_ = std::move(layout);
    return sheet;
  }

  bool ImportSheet::CutWhole() {
    std::vector<ImportCell> cells{CellOf({0, 0, image_.Width(), image_.Height()})};
    const bool changed = cells != cells_ || mode_ != CutMode::Whole;
    cells_ = std::move(cells);
    mode_ = CutMode::Whole;
    return Changed(changed);
  }

  bool ImportSheet::CutGrid(const GridSpec &spec, std::string &problem) {
    if (!SaneGrid(spec)) {
      problem = "the grid needs cells of at least 1x1, no negative origin or spacing and 1 to 16384 columns and rows";
      return false;
    }
    if (spec.originX >= image_.Width() || spec.originY >= image_.Height()) {
      problem = "the grid origin is outside the image";
      return false;
    }
    std::vector<ImportCell> cells;
    for (int row = 0; row < spec.rows; ++row) {
      for (int column = 0; column < spec.columns; ++column) {
        const CellRect rect = GridCell(spec, column, row);
        if (!InImage(rect)) {
          continue; // incompleta: se señaló antes de cortar
        }
        if (cells.size() == MAX_CELLS) {
          problem = "the grid has more than " + std::to_string(MAX_CELLS) + " whole cells";
          return false;
        }
        ImportCell cell;
        cell.rect = rect;
        cell.column = column;
        cell.row = row;
        cells.push_back(std::move(cell));
      }
    }
    if (cells.empty()) {
      problem = "no whole cell of the grid fits in the image";
      return false;
    }
    // Un pivote que no cae dentro de la celda, como el de la imagen entera al importarla, pasa a abajo en el centro de la celda: si no,
    // el motor dibujaría cada cuadro lejos de sus pies (recorrido de 5B.4). Uno que ya cae dentro, puesto a mano, se respeta.
    const bool outside = pivot_.x < 0 || pivot_.y < 0 || pivot_.x >= spec.cellWidth || pivot_.y >= spec.cellHeight;
    const Point pivot = outside ? Point{spec.cellWidth / 2, spec.cellHeight - 1} : pivot_;
    const bool changed = cells != cells_ || mode_ != CutMode::Grid || grid_ != spec || pivot != pivot_;
    cells_ = std::move(cells);
    grid_ = spec;
    mode_ = CutMode::Grid;
    pivot_ = pivot;
    return Changed(changed);
  }

  bool ImportSheet::CutAlpha(std::string &problem) {
    const std::vector<CellRect> regions = AlphaRegions(image_, MAX_CELLS + 1);
    if (regions.empty()) {
      problem = "the image has no visible pixel";
      return false;
    }
    if (regions.size() > MAX_CELLS) {
      problem = "the image has more than " + std::to_string(MAX_CELLS) + " separate shapes";
      return false;
    }
    std::vector<ImportCell> cells;
    for (const CellRect &rect : regions) {
      cells.push_back(CellOf(rect));
    }
    const bool changed = cells != cells_ || mode_ != CutMode::Alpha;
    cells_ = std::move(cells);
    mode_ = CutMode::Alpha;
    return Changed(changed);
  }

  bool ImportSheet::AddCell(const CellRect &rect, std::string &problem) {
    if (!InImage(rect)) {
      problem = "a cell must be at least 1x1 and inside the image";
      return false;
    }
    if (cells_.size() >= MAX_CELLS) {
      problem = "a sheet has at most " + std::to_string(MAX_CELLS) + " cells";
      return false;
    }
    cells_.push_back(CellOf(rect));
    mode_ = CutMode::Manual;
    return Changed(true);
  }

  bool ImportSheet::SetCellRect(std::size_t index, const CellRect &rect, std::string &problem) {
    if (index >= cells_.size()) {
      problem = "there is no cell " + std::to_string(index);
      return false;
    }
    if (!InImage(rect)) {
      problem = "a cell must be at least 1x1 and inside the image";
      return false;
    }
    if (cells_[index].rect == rect) {
      return false;
    }
    cells_[index].rect = rect;
    mode_ = CutMode::Manual;
    return Changed(true);
  }

  bool ImportSheet::RemoveCells(std::vector<std::size_t> indices) {
    indices = Valid(std::move(indices));
    for (auto index = indices.rbegin(); index != indices.rend(); ++index) {
      cells_.erase(cells_.begin() + static_cast<std::ptrdiff_t>(*index));
    }
    if (!indices.empty()) {
      mode_ = CutMode::Manual;
    }
    return Changed(!indices.empty());
  }

  bool ImportSheet::MergeCells(std::vector<std::size_t> indices, std::string &problem) {
    indices = Valid(std::move(indices));
    if (indices.size() < 2) {
      problem = "choose at least two cells to merge";
      return false;
    }
    ImportCell &first = cells_[indices.front()];
    int left = first.rect.x, top = first.rect.y, right = first.rect.x + first.rect.width, bottom = first.rect.y + first.rect.height;
    for (const std::size_t index : indices) {
      const CellRect &rect = cells_[index].rect;
      left = std::min(left, rect.x);
      top = std::min(top, rect.y);
      right = std::max(right, rect.x + rect.width);
      bottom = std::max(bottom, rect.y + rect.height);
    }
    // El pivote propio sigue en el mismo punto de la hoja aunque la caja crezca hacia arriba o a la izquierda.
    if (first.pivot) {
      first.pivot = Point{first.pivot->x + first.rect.x - left, first.pivot->y + first.rect.y - top};
    }
    first.rect = {left, top, right - left, bottom - top};
    indices.erase(indices.begin());
    for (auto index = indices.rbegin(); index != indices.rend(); ++index) {
      cells_.erase(cells_.begin() + static_cast<std::ptrdiff_t>(*index));
    }
    mode_ = CutMode::Manual;
    return Changed(true);
  }

  bool ImportSheet::SplitCell(std::size_t index, bool vertical, int at, std::string &problem) {
    if (index >= cells_.size()) {
      problem = "there is no cell " + std::to_string(index);
      return false;
    }
    if (cells_.size() >= MAX_CELLS) {
      problem = "a sheet has at most " + std::to_string(MAX_CELLS) + " cells";
      return false;
    }
    ImportCell first = cells_[index];
    const int size = vertical ? first.rect.width : first.rect.height;
    if (at < 1 || at >= size) {
      problem = "the cut must fall inside the cell, from 1 to " + std::to_string(size - 1);
      return false;
    }
    ImportCell second = first;
    if (vertical) {
      first.rect.width = at;
      second.rect.x += at;
      second.rect.width -= at;
    } else {
      first.rect.height = at;
      second.rect.y += at;
      second.rect.height -= at;
    }
    if (second.pivot) {
      second.pivot = Point{second.pivot->x - (vertical ? at : 0), second.pivot->y - (vertical ? 0 : at)}; // el mismo punto de la hoja
    }
    cells_[index] = std::move(first);
    cells_.insert(cells_.begin() + static_cast<std::ptrdiff_t>(index) + 1, std::move(second));
    mode_ = CutMode::Manual;
    return Changed(true);
  }

  bool ImportSheet::SetKept(std::vector<std::size_t> indices, bool kept) {
    bool changed = false;
    for (const std::size_t index : Valid(std::move(indices))) {
      changed |= std::exchange(cells_[index].kept, kept) != kept;
    }
    return Changed(changed);
  }

  bool ImportSheet::SetBlank(std::vector<std::size_t> indices, bool blank) {
    bool changed = false;
    for (const std::size_t index : Valid(std::move(indices))) {
      changed |= std::exchange(cells_[index].blank, blank) != blank;
    }
    return Changed(changed);
  }

  std::size_t ImportSheet::DiscardEmpty() {
    std::size_t discarded = 0;
    for (ImportCell &cell : cells_) {
      if (cell.kept && !cell.blank && !OpaqueBounds(image_, cell.rect)) {
        cell.kept = false;
        ++discarded;
      }
    }
    Changed(discarded > 0);
    return discarded;
  }

  bool ImportSheet::SetDefaultPivot(Point pivot) {
    if (!SanePivot(pivot) || pivot == pivot_) {
      return false;
    }
    pivot_ = pivot;
    return Changed(true);
  }

  bool ImportSheet::SetPivot(std::vector<std::size_t> indices, std::optional<Point> pivot) {
    if (pivot && !SanePivot(*pivot)) {
      return false;
    }
    bool changed = false;
    for (const std::size_t index : Valid(std::move(indices))) {
      changed |= std::exchange(cells_[index].pivot, pivot) != pivot;
    }
    return Changed(changed);
  }

  bool ImportSheet::SetTrim(bool trim) { return Changed(std::exchange(trim_, trim) != trim); }

  Point ImportSheet::PivotOf(std::size_t index) const { return index < cells_.size() ? cells_[index].pivot.value_or(pivot_) : pivot_; }

  std::optional<CellRegion> ImportSheet::RegionOf(std::size_t index) const {
    if (index >= cells_.size()) {
      return std::nullopt;
    }
    const ImportCell &cell = cells_[index];
    const Point pivot = PivotOf(index);
    if (cell.blank) {
      return CellRegion{cell.rect, pivot}; // una oclusión intencional se publica entera y transparente
    }
    const std::optional<CellRect> bounds = OpaqueBounds(image_, cell.rect);
    if (!bounds) {
      return std::nullopt;
    }
    if (!trim_) {
      return CellRegion{cell.rect, pivot};
    }
    // Recortar en (dx, dy) mueve el pivote local en sentido contrario: el pie sigue en el mismo píxel de la hoja.
    return CellRegion{*bounds, Point{pivot.x - (bounds->x - cell.rect.x), pivot.y - (bounds->y - cell.rect.y)}};
  }

  bool ImportSheet::SetFragment(std::vector<std::size_t> indices, const std::string &fragment) {
    bool changed = false;
    for (const std::size_t index : Valid(std::move(indices))) {
      changed |= std::exchange(cells_[index].label.fragment, fragment) != fragment;
    }
    return Changed(changed);
  }

  bool ImportSheet::SetVariant(std::vector<std::size_t> indices, const std::string &variant) {
    bool changed = false;
    for (const std::size_t index : Valid(std::move(indices))) {
      changed |= std::exchange(cells_[index].label.variant, variant) != variant;
    }
    return Changed(changed);
  }

  bool ImportSheet::SetAction(std::vector<std::size_t> indices, const std::string &action) {
    bool changed = false;
    for (const std::size_t index : Valid(std::move(indices))) {
      changed |= std::exchange(cells_[index].label.action, action) != action;
    }
    return Changed(changed);
  }

  bool ImportSheet::SetView(std::vector<std::size_t> indices, std::optional<CharacterView> view) {
    bool changed = false;
    for (const std::size_t index : Valid(std::move(indices))) {
      changed |= std::exchange(cells_[index].label.view, view) != view;
    }
    return Changed(changed);
  }

  bool ImportSheet::Number(std::vector<std::size_t> indices, int first) {
    indices = Valid(std::move(indices));
    if (first < 0 || first + static_cast<int>(indices.size()) - 1 > MAX_FRAME) {
      return false;
    }
    bool changed = false;
    int frame = first;
    for (const std::size_t index : indices) {
      const int value = frame++;
      changed |= std::exchange(cells_[index].label.frame, value) != value;
    }
    return Changed(changed);
  }

  std::size_t ImportSheet::NumberUnframed() {
    using PoseKey = std::tuple<std::string, std::string, std::string, CharacterView>; // fragmento, variante, acción y vista, como en BuildPart
    std::map<PoseKey, std::vector<std::size_t>> unframed;
    std::set<PoseKey> framed;
    for (std::size_t i = 0; i < cells_.size(); ++i) {
      const ImportCell &cell = cells_[i];
      if (!cell.kept || cell.label.action.empty() || !cell.label.view) {
        continue;
      }
      const std::string fragment = cell.label.fragment.empty() && !part_.fragments.empty() ? part_.fragments.front().id : cell.label.fragment;
      const PoseKey key{fragment, cell.label.variant, cell.label.action, *cell.label.view};
      if (cell.label.frame >= 0) {
        framed.insert(key);
      } else {
        unframed[key].push_back(i);
      }
    }
    std::size_t numbered = 0;
    for (const auto &[key, indices] : unframed) {
      if (framed.contains(key) || static_cast<int>(indices.size()) - 1 > MAX_FRAME) {
        continue;
      }
      int frame = 0;
      for (const std::size_t index : indices) {
        cells_[index].label.frame = frame++;
        ++numbered;
      }
    }
    (void)Changed(numbered > 0);
    return numbered;
  }

  bool ImportSheet::ClearLabels(std::vector<std::size_t> indices) {
    bool changed = false;
    for (const std::size_t index : Valid(std::move(indices))) {
      changed |= std::exchange(cells_[index].label, CellLabel{}) != CellLabel{};
    }
    return Changed(changed);
  }

  bool ImportSheet::SetPart(PartSpec part) {
    if (part.fragments.size() > MAX_PART_FRAGMENTS || part.variants.size() > MAX_LIST || part.channels.size() > MAX_LIST || part == part_) {
      return false;
    }
    part_ = std::move(part);
    return Changed(true);
  }

  bool ImportSheet::SetLayout(SheetLayout layout) {
    if (layout == layout_) {
      return false;
    }
    layout_ = std::move(layout);
    return Changed(true);
  }

  std::string ImportSheet::CheckLayout(const SheetLayout &layout) const {
    if (std::ranges::none_of(cells_, [](const ImportCell &cell) { return cell.column >= 0; })) {
      return "cut the sheet into a grid first: a layout labels grid cells";
    }
    std::set<FieldRole> roles;
    for (const auto &[axis, fields, size] : {std::tuple{"columns", &layout.columns, grid_.columns}, std::tuple{"rows", &layout.rows, grid_.rows}}) {
      if (fields->size() > MAX_LAYOUT_FIELDS) {
        return std::string("the ") + axis + " have at most 6 fields";
      }
      long long product = 1;
      for (const LayoutField &field : *fields) {
        const std::string where = "field '" + field.name + "': ";
        if (field.count < 1 || field.count > MAX_FIELD_COUNT) {
          return where + "it needs 1 to 4096 values";
        }
        product *= field.count;
        if (field.role != FieldRole::Pick && field.role != FieldRole::Ignore && !roles.insert(field.role).second) {
          return where + "another field already gives the " + std::string(FieldRoleName(field.role));
        }
        if (field.role == FieldRole::Pick && (field.pick < 0 || field.pick >= field.count)) {
          return where + "the value to keep must be from 0 to " + std::to_string(field.count - 1);
        }
        const bool named = field.role == FieldRole::Action || field.role == FieldRole::View || field.role == FieldRole::Variant || field.role == FieldRole::Fragment;
        if (named && field.values.size() != static_cast<std::size_t>(field.count)) {
          return where + "it needs a name for each of its " + std::to_string(field.count) + " values, in order";
        }
        for (const std::string &value : named ? field.values : std::vector<std::string>{}) {
          if (value.empty() || value.size() > MAX_LABEL_BYTES) {
            return where + "its names have 1 to 64 bytes";
          }
          if (field.role == FieldRole::View && !ParseCharacterView(value)) {
            return where + "'" + value + "' is not a view (N, NE, E, SE, S, SW, W or NW)";
          }
        }
        if (field.role == FieldRole::Frame && field.count - 1 > MAX_FRAME) {
          return where + "a pose has at most 256 frames";
        }
      }
      if (product != size) {
        return std::string("the ") + axis + " fields describe " + std::to_string(product) + " " + axis + ", but the grid has " + std::to_string(size);
      }
    }
    return {};
  }

  bool ImportSheet::ApplyLayout(std::string &problem) {
    problem = CheckLayout(layout_);
    if (!problem.empty()) {
      return false;
    }
    bool changed = false;
    for (ImportCell &cell : cells_) {
      if (cell.column < 0 || cell.row < 0 || cell.column >= grid_.columns || cell.row >= grid_.rows) {
        continue;
      }
      CellLabel label = cell.label;
      bool kept = true;
      for (const auto &[fields, index] : {std::pair{&layout_.columns, cell.column}, std::pair{&layout_.rows, cell.row}}) {
        const std::vector<int> values = Decompose(*fields, index);
        for (std::size_t f = 0; f < fields->size(); ++f) {
          const LayoutField &field = (*fields)[f];
          const int value = values[f];
          switch (field.role) {
          case FieldRole::Frame:
            label.frame = value;
            break;
          case FieldRole::Action:
            label.action = field.values[static_cast<std::size_t>(value)];
            break;
          case FieldRole::View:
            label.view = ParseCharacterView(field.values[static_cast<std::size_t>(value)]);
            break;
          case FieldRole::Variant:
            label.variant = field.values[static_cast<std::size_t>(value)];
            break;
          case FieldRole::Fragment:
            label.fragment = field.values[static_cast<std::size_t>(value)];
            break;
          case FieldRole::Pick:
            kept = kept && value == field.pick;
            break;
          case FieldRole::Ignore:
            break;
          }
        }
      }
      changed |= label != cell.label || kept != cell.kept;
      cell.label = std::move(label);
      cell.kept = kept;
    }
    return Changed(changed);
  }

  std::optional<PreparedPart> ImportSheet::BuildPart(std::string_view pageId, std::vector<std::string> &problems) const {
    const std::size_t before = problems.size();
    if (part_.fragments.empty()) {
      problems.push_back("the part has no fragment: add one with its rig layer and socket");
    }
    std::set<std::string> fragmentIds;
    for (const FragmentSpec &fragment : part_.fragments) {
      if (fragment.id.empty() || !fragmentIds.insert(fragment.id).second) {
        problems.push_back("each fragment of the part needs its own ID; '" + fragment.id + "' is empty or repeated");
      }
    }
    // Variantes: las declaradas y, detrás, las que traen las celdas en el orden en que aparecen.
    std::vector<std::string> variants = part_.variants;
    for (const ImportCell &cell : cells_) {
      if (cell.kept && !cell.label.variant.empty() && std::ranges::find(variants, cell.label.variant) == variants.end()) {
        variants.push_back(cell.label.variant);
      }
    }
    if (variants.empty()) {
      variants.push_back("standard");
    }

    // Cada celda conservada ocupa un cuadro de una pose: fragmento con su variante, acción y vista.
    using PoseKey = std::tuple<std::string, std::string, std::string, CharacterView>; // fragmento, variante, acción y vista
    std::map<PoseKey, std::map<int, std::size_t>> poses;
    std::map<int, std::vector<std::size_t>> unlabeled; // lo que falta -> celdas: «sin cuadro» se dice aparte de «sin nada»
    std::vector<std::size_t> empty, unknown;
    std::vector<std::string> duplicates;
    std::size_t regions = 0;
    for (std::size_t i = 0; i < cells_.size(); ++i) {
      const ImportCell &cell = cells_[i];
      if (!cell.kept) {
        continue;
      }
      if (!cell.label.Complete()) {
        unlabeled[(cell.label.action.empty() ? 1 : 0) | (cell.label.view ? 0 : 2) | (cell.label.frame < 0 ? 4 : 0)].push_back(i);
        continue;
      }
      const std::string fragment = cell.label.fragment.empty() && !part_.fragments.empty() ? part_.fragments.front().id : cell.label.fragment;
      if (!fragmentIds.contains(fragment)) {
        unknown.push_back(i);
        continue;
      }
      if (!RegionOf(i)) {
        empty.push_back(i);
        continue;
      }
      auto &frames = poses[PoseKey{fragment, cell.label.variant, cell.label.action, *cell.label.view}];
      if (const auto [where, added] = frames.emplace(cell.label.frame, i); !added) {
        duplicates.push_back("cells " + std::to_string(where->second) + " and " + std::to_string(i) + " are both fragment '" + fragment + "'" +
                             (cell.label.variant.empty() ? std::string() : ", variant '" + cell.label.variant + "'") + ", action '" + cell.label.action +
                             "', view " + std::string(CharacterViewName(*cell.label.view)) + ", frame " + std::to_string(cell.label.frame));
      }
      ++regions;
    }
    for (const auto &[mask, cells] : unlabeled) {
      const std::string them = cells.size() == 1 ? "it" : "them";
      problems.push_back(CellList(cells) + (cells.size() == 1 ? " has" : " have") + " no " + MissingLabels(mask) + ": " +
                         (mask == 4 ? "number " : "label ") + them + ", or discard " + them);
    }
    if (!unknown.empty()) {
      problems.push_back(CellList(unknown) + (unknown.size() == 1 ? " names" : " name") + " a fragment the part does not have");
    }
    if (!empty.empty()) {
      problems.push_back(CellList(empty) + (empty.size() == 1 ? " has" : " have") + " no visible pixel: discard them or mark them blank on purpose");
    }
    for (std::size_t i = 0; i < std::min(duplicates.size(), NAMED); ++i) {
      problems.push_back(duplicates[i]);
    }
    if (duplicates.size() > NAMED) {
      problems.push_back(std::to_string(duplicates.size() - NAMED) + " more cells repeat a frame");
    }
    // Los cuadros de cada pose van seguidos desde 0: un hueco no se puede escribir.
    std::size_t gaps = 0;
    for (const auto &[key, frames] : poses) {
      int expected = 0;
      for (const auto &[frame, cell] : frames) {
        if (frame != expected) {
          if (++gaps <= NAMED) {
            const auto &[fragment, variant, action, view] = key;
            problems.push_back("fragment '" + fragment + "'" + (variant.empty() ? std::string() : ", variant '" + variant + "'") + ", action '" + action +
                               "', view " + std::string(CharacterViewName(view)) + ": frame " + std::to_string(expected) + " is missing");
          }
          break;
        }
        ++expected;
      }
    }
    if (gaps > NAMED) {
      problems.push_back(std::to_string(gaps - NAMED) + " more poses miss a frame");
    }
    if (regions == 0 && problems.size() == before) {
      problems.push_back("no kept cell is labeled: there is nothing to prepare");
    }
    if (regions > MAX_CELLS) {
      problems.push_back("the part would have " + std::to_string(regions) + " regions; a part has at most " + std::to_string(MAX_CELLS));
    }
    if (problems.size() != before) {
      return std::nullopt;
    }

    // Registro de la pieza, con las claves en el orden de los fixtures del catálogo.
    PreparedPart prepared;
    OrderedJson regionsJson = OrderedJson::object();
    std::map<std::pair<std::string, std::string>, OrderedJson> posesJson; // fragmento y variante -> acción -> vista -> regiones
    for (const auto &[key, frames] : poses) {
      const auto &[fragment, variant, action, view] = key;
      const std::string fragmentId = variant.empty() ? fragment : fragment + "." + variant;
      OrderedJson list = OrderedJson::array();
      for (const auto &[frame, index] : frames) {
        const std::optional<CellRegion> region = RegionOf(index);
        const std::string id = RegionId(fragmentId, cells_[index].label);
        if (regionsJson.contains(id)) {
          problems.push_back("two cells would share the region ID '" + id + "': rename a fragment or a variant");
          return std::nullopt;
        }
        regionsJson[id] = OrderedJson{{"page", std::string(pageId)},
                                      {"rect", {region->rect.x, region->rect.y, region->rect.width, region->rect.height}},
                                      {"pivot", {region->pivot.x, region->pivot.y}}};
        prepared.rects.push_back(PreparedRegion{id, region->rect, cells_[index].blank});
        list.push_back(id);
      }
      posesJson[{fragment, variant}][action][std::string(CharacterViewName(view))] = std::move(list);
    }
    OrderedJson fragments = OrderedJson::array();
    for (const FragmentSpec &spec : part_.fragments) {
      // Sin variante primero y luego las variantes en el orden de la pieza: el mismo borrador da el mismo orden.
      std::vector<std::string> order{""};
      order.insert(order.end(), variants.begin(), variants.end());
      for (const std::string &variant : order) {
        const auto found = posesJson.find({spec.id, variant});
        if (found == posesJson.end()) {
          continue;
        }
        // Las vistas de cada acción en el orden del selector.
        OrderedJson byAction = OrderedJson::object();
        for (auto &[action, views] : found->second.items()) {
          OrderedJson sorted = OrderedJson::object();
          for (std::size_t v = 0; v < CHARACTER_VIEW_COUNT; ++v) {
            const std::string name(CharacterViewName(static_cast<CharacterView>(v)));
            if (views.contains(name)) {
              sorted[name] = views[name];
            }
          }
          byAction[action] = std::move(sorted);
        }
        OrderedJson fragment;
        fragment["fragmentId"] = variant.empty() ? spec.id : spec.id + "." + variant;
        fragment["layer"] = spec.layer;
        fragment["socket"] = spec.socket;
        if (!spec.channel.empty()) {
          fragment["channel"] = spec.channel;
        }
        if (!variant.empty()) {
          fragment["variants"] = OrderedJson::array({variant});
        }
        fragment["poses"] = std::move(byAction);
        fragments.push_back(std::move(fragment));
      }
    }
    OrderedJson art;
    art["mirror"] = part_.mirror;
    art["hides"] = OrderedJson::array();
    art["regions"] = std::move(regionsJson);
    art["fragments"] = std::move(fragments);
    OrderedJson json;
    json["partId"] = part_.id;
    json["slot"] = part_.slot;
    json["families"] = OrderedJson::array({part_.family});
    json["variants"] = variants;
    json["channels"] = part_.channels;
    json["visibilityEditable"] = false;
    json["representations"] = OrderedJson{{"2d", std::move(art)}};
    prepared.bytes = json.dump(2) + "\n";
    prepared.regions = regions;
    prepared.variants = std::move(variants);
    return prepared;
  }
} // namespace AeCharacterLab
