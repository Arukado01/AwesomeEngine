// Mesa de importación (5B.3, 04 §6.1): corte, retoques, pivotes con recorte, etiquetas, distribución, borradores, catálogo candidato
// y la forma de la hoja de unidades de Plaguefront (LAB-01) con una hoja sintética: su arte no entra en el repositorio.
#include "CharacterLab/Candidate.h"
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/ImportFile.h"
#include "CharacterLab/ImportSheet.h"
#include "CharacterLab/Workbench.h"
#include "Graphics/Characters/CharacterSprite2D.h"
#include "Managers/AnimationManager.h"
#include "TempWorkspace.h"
#include "TestSupport.h"
#include "Utils/Sha256.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using OrderedJson = nlohmann::ordered_json;

  constexpr Rgba INK{40, 60, 200, 255};
  const std::string HASH(64, 'a'); // huella de una hoja que no sale de un archivo

  // Contrato de la hoja de unidades de Plaguefront (Content/Plaguefront/art.json): celdas de 48 x 64 con el ancla de pies en (24, 56),
  // columna = estado x 8 + fase y fila = clase + 7 x equipo + 14 x dirección.
  constexpr int CELL_W = 48;
  constexpr int CELL_H = 64;
  constexpr Point ANCHOR{24, 56};
  const std::array<std::string, 6> STATES = {"idle", "walk", "attack", "hurt", "death", "cast"};
  const std::array<std::string, 2> TEAMS = {"blue_cross", "red_double_bar"};
  const std::array<CharacterView, 4> DIRECTIONS = {CharacterView::SE, CharacterView::SW, CharacterView::NE, CharacterView::NW};
  constexpr int CLASS = 2; // la que se importa (Lancer)

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  bool Any(const std::vector<std::string> &problems, const std::string &part) {
    for (const std::string &problem : problems) {
      if (Contains(problem, part)) {
        return true;
      }
    }
    return false;
  }

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void Write(const fs::path &file, const std::string &text) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    out << text;
  }

  void Fill(Bitmap &image, int x0, int y0, int x1, int y1, Rgba color) {
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        image.Set(x, y, color);
      }
    }
  }

  // El dibujo de cada celda: un cuerpo que cambia de anchura y de altura con la celda, apoyado en la fila 55, encima del ancla.
  struct Shape {
    int x0, y0, x1, y1; // en la celda, inclusivos
  };
  Shape ShapeOf(int state, int phase, int cls, int team, int direction) {
    return {8 + (phase % 4) + cls, 6 + state + direction, 38 - (phase / 4) - team, 55};
  }

  Bitmap UnitsSheet() {
    Bitmap image(CELL_W * 48, CELL_H * 56);
    for (int row = 0; row < 56; ++row) {
      for (int column = 0; column < 48; ++column) {
        const int state = column / 8, phase = column % 8, cls = row % 7, team = (row / 7) % 2, direction = row / 14;
        const Shape shape = ShapeOf(state, phase, cls, team, direction);
        const Rgba color{static_cast<std::uint8_t>(20 + state * 35), static_cast<std::uint8_t>(phase * 30), static_cast<std::uint8_t>(cls * 30 + team * 10),
                         255};
        Fill(image, column * CELL_W + shape.x0, row * CELL_H + shape.y0, column * CELL_W + shape.x1, row * CELL_H + shape.y1, color);
      }
    }
    return image;
  }

  SheetLayout UnitsLayout(int pick) {
    SheetLayout layout;
    layout.columns.push_back({"fase", 8, FieldRole::Frame, {}, 0});
    layout.columns.push_back({"estado", 6, FieldRole::Action, {STATES.begin(), STATES.end()}, 0});
    layout.rows.push_back({"clase", 7, FieldRole::Pick, {}, pick});
    layout.rows.push_back({"equipo", 2, FieldRole::Variant, {TEAMS.begin(), TEAMS.end()}, 0});
    layout.rows.push_back({"direccion", 4, FieldRole::View, {"SE", "SW", "NE", "NW"}, 0});
    return layout;
  }

  PartSpec UnitPart() {
    PartSpec part;
    part.id = "lancer";
    part.slot = "body";
    part.family = "unit";
    part.rig = "unit.v1";
    part.fragments.push_back({"body", "body", "base", ""});
    return part;
  }

  // Un catálogo como el de un juego táctico: un rig de ocho salidas con las cuatro diagonales dibujadas y seis clips de ocho cuadros.
  void WriteUnitsCatalog(const fs::path &content) {
    const fs::path folder = content / "Characters" / "Units" / "1.0.0";
    OrderedJson poses = OrderedJson::object();
    for (const std::string &state : STATES) {
      for (const char *view : {"SE", "SW", "NE", "NW"}) {
        OrderedJson frames = OrderedJson::array();
        for (int f = 0; f < 8; ++f) {
          frames.push_back(OrderedJson{{"base", {ANCHOR.x, ANCHOR.y}}});
        }
        poses[state][view] = std::move(frames);
      }
    }
    OrderedJson actions = OrderedJson::object();
    for (const std::string &state : STATES) {
      actions[state] = state;
    }
    OrderedJson rig;
    rig["rigId"] = "unit.v1";
    rig["revision"] = 1;
    rig["projection"] = "isometric";
    rig["scale"] = 1;
    rig["canvas"] = {CELL_W, CELL_H};
    rig["root"] = {ANCHOR.x, ANCHOR.y};
    rig["directions"] = 8;
    rig["hysteresis"] = 0;
    rig["sockets"] = OrderedJson::array({OrderedJson{{"socketId", "base"}}});
    rig["layers"] = OrderedJson::array({"body"});
    rig["order"] = OrderedJson{{"SE", {"body"}}, {"SW", {"body"}}, {"NE", {"body"}}, {"NW", {"body"}}};
    rig["actions"] = std::move(actions);
    rig["poses"] = std::move(poses);
    rig["fallbacks"] = OrderedJson::array({OrderedJson{{"view", "S"}, {"from", "SE"}, {"operation", "use"}}, OrderedJson{{"view", "E"}, {"from", "SE"}, {"operation", "use"}},
                                           OrderedJson{{"view", "N"}, {"from", "NE"}, {"operation", "use"}}, OrderedJson{{"view", "W"}, {"from", "SW"}, {"operation", "use"}}});
    Write(folder / "rigs" / "unit.v1.json", rig.dump(2) + "\n");
    OrderedJson clips = OrderedJson::array();
    for (const std::string &state : STATES) {
      const bool loop = state == "idle" || state == "walk";
      OrderedJson clip{{"clipId", state},       {"frames", 8},     {"fps", state == "walk" ? 28.57 : 8.0}, {"mode", loop ? "loop" : "once"},
                       {"mirror", false},       {"entryMarks", OrderedJson::array()}, {"marks", OrderedJson::array()}};
      Write(folder / "clips" / (state + ".json"), clip.dump(2) + "\n");
      clips.push_back("clips/" + state + ".json");
    }
    OrderedJson manifest{{"schemaVersion", 1},  {"catalogId", "fixture-units"}, {"catalogVersion", "1.0.0"}, {"shared", false},
                         {"imports", OrderedJson::array()}, {"definitions", OrderedJson::array()}, {"parts", OrderedJson::array()},
                         {"rigs2d", {"rigs/unit.v1.json"}}, {"clips2d", std::move(clips)}, {"pages", OrderedJson::array()}, {"migrations", OrderedJson::array()}};
    Write(folder / "catalog.json", manifest.dump(2) + "\n");
  }

  std::map<std::string, std::string> Fingerprints(const fs::path &folder) {
    std::map<std::string, std::string> files;
    for (const auto &entry : fs::recursive_directory_iterator(folder)) {
      if (entry.is_regular_file()) {
        files[entry.path().lexically_relative(folder).generic_string()] = Sha256Hex(Read(entry.path()));
      }
    }
    return files;
  }

  AeProject::Descriptor Game(const std::string &id, std::optional<AeProject::CharacterCatalogRef> catalog) {
    AeProject::Descriptor descriptor;
    descriptor.id = id;
    descriptor.characterCatalog = std::move(catalog);
    return descriptor;
  }

  // 1. Cortar: rejilla, celdas incompletas, regiones por alfa, la imagen entera y retoques a mano.
  void TestCut() {
    // Rejilla: solo las celdas enteras, en orden de lectura, con su columna y su fila.
    EXPECT_TRUE(FitGrid(100, 70, GridSpec{2, 3, 32, 32, 1, 1, 1, 1}) == (GridSpec{2, 3, 32, 32, 1, 1, 3, 2}));
    EXPECT_TRUE(IncompleteCells(GridSpec{2, 3, 32, 32, 1, 1, 4, 3}, 100, 70) == 6);
    std::string problem;
    std::optional<ImportSheet> sheet = ImportSheet::Create(Bitmap(100, 70), "grid.png", HASH, problem);
    EXPECT_TRUE(sheet && sheet->Cells().size() == 1 && sheet->Cells()[0].rect == (CellRect{0, 0, 100, 70}) && sheet->DefaultPivot() == (Point{50, 69}));
    EXPECT_TRUE(sheet->CutGrid(GridSpec{2, 3, 32, 32, 1, 1, 4, 3}, problem) && sheet->Cells().size() == 6 && sheet->Mode() == CutMode::Grid);
    EXPECT_TRUE(sheet->Cells()[4].rect == (CellRect{35, 36, 32, 32}) && sheet->Cells()[4].column == 1 && sheet->Cells()[4].row == 1);
    // El pivote de la imagen entera cae fuera de una celda de 32: pasa a abajo en el centro de la celda (recorrido de 5B.4). Uno que ya
    // cae dentro, puesto a mano, se respeta al volver a cortar.
    EXPECT_TRUE(sheet->DefaultPivot() == (Point{16, 31}));
    EXPECT_TRUE(sheet->SetDefaultPivot(Point{4, 30}) && sheet->CutGrid(GridSpec{2, 3, 32, 32, 1, 1, 3, 2}, problem) && sheet->DefaultPivot() == (Point{4, 30}));
    EXPECT_FALSE(sheet->CutGrid(GridSpec{0, 0, 0, 8, 0, 0, 1, 1}, problem));
    EXPECT_TRUE(Contains(problem, "at least 1x1"));
    EXPECT_FALSE(sheet->CutGrid(GridSpec{0, 0, 200, 8, 0, 0, 1, 1}, problem));
    EXPECT_TRUE(Contains(problem, "no whole cell"));

    // Regiones por alfa: ocho vecinos (la diagonal une) y orden de lectura por su esquina.
    Bitmap blobs(40, 30);
    Fill(blobs, 20, 2, 24, 6, INK);
    Fill(blobs, 2, 10, 5, 13, INK);
    blobs.Set(6, 14, INK); // toca en diagonal a la anterior: la misma región
    Fill(blobs, 30, 20, 31, 28, INK);
    const std::vector<CellRect> regions = AlphaRegions(blobs);
    EXPECT_TRUE(regions == (std::vector<CellRect>{{20, 2, 5, 5}, {2, 10, 5, 5}, {30, 20, 2, 9}}));
    EXPECT_TRUE(AlphaRegions(blobs, 2).size() == 2);
    EXPECT_TRUE(OpaqueBounds(blobs, {0, 0, 10, 10}) == std::nullopt && OpaqueBounds(blobs, {0, 0, 40, 30}) == (CellRect{2, 2, 30, 27}));
    sheet = ImportSheet::Create(blobs, "blobs.png", HASH, problem);
    EXPECT_TRUE(sheet->CutAlpha(problem) && sheet->Cells().size() == 3 && sheet->Mode() == CutMode::Alpha);
    EXPECT_FALSE(ImportSheet::Create(Bitmap(4, 4), "vacia.png", HASH, problem)->CutAlpha(problem));
    EXPECT_TRUE(Contains(problem, "no visible pixel"));

    // A mano: dentro de la imagen; unir da la caja de todas con la etiqueta de la primera; dividir conserva el punto del pivote.
    EXPECT_FALSE(sheet->AddCell({35, 25, 10, 10}, problem));
    EXPECT_TRUE(Contains(problem, "inside the image"));
    EXPECT_TRUE(sheet->AddCell({8, 20, 6, 6}, problem) && sheet->Cells().size() == 4 && sheet->Mode() == CutMode::Manual);
    EXPECT_TRUE(sheet->SetAction({0}, "idle") && sheet->SetPivot({0}, Point{2, 4}));
    EXPECT_TRUE(sheet->MergeCells({0, 3}, problem) && sheet->Cells().size() == 3);
    EXPECT_TRUE(sheet->Cells()[0].rect == (CellRect{8, 2, 17, 24}) && sheet->Cells()[0].label.action == "idle" && sheet->Cells()[0].pivot == (Point{14, 4}));
    EXPECT_FALSE(sheet->MergeCells({1}, problem));
    EXPECT_FALSE(sheet->SplitCell(2, true, 2, problem)); // dos columnas de ancho: el corte debe caer dentro
    EXPECT_TRUE(Contains(problem, "inside the cell"));
    EXPECT_TRUE(sheet->SetPivot({2}, Point{1, 8}) && sheet->SplitCell(2, false, 5, problem) && sheet->Cells().size() == 4);
    EXPECT_TRUE(sheet->Cells()[2].rect == (CellRect{30, 20, 2, 5}) && sheet->Cells()[3].rect == (CellRect{30, 25, 2, 4}) &&
                sheet->Cells()[3].pivot == (Point{1, 3}));
    EXPECT_TRUE(sheet->RemoveCells({3, 3, 99}) && sheet->Cells().size() == 3);
    EXPECT_TRUE(sheet->CutWhole() && sheet->Cells().size() == 1 && sheet->Mode() == CutMode::Whole);
    EXPECT_FALSE(sheet->CutWhole()); // ya estaba así: no hay paso que guardar
  }

  // 2. Pivote y recorte: el pie sigue en el mismo píxel de la hoja; las vacías se descartan o se marcan a propósito.
  void TestPivots() {
    std::string problem;
    Bitmap image(64, 32);
    Fill(image, 5, 4, 20, 28, INK); // celda 0: arte desplazado
    std::optional<ImportSheet> sheet = ImportSheet::Create(image, "pivote.png", HASH, problem);
    EXPECT_TRUE(sheet->CutGrid(GridSpec{0, 0, 32, 32, 0, 0, 2, 1}, problem) && sheet->SetDefaultPivot(Point{12, 30}));
    std::optional<CellRegion> region = sheet->RegionOf(0);
    EXPECT_TRUE(region && region->rect == (CellRect{5, 4, 16, 25}) && region->pivot == (Point{7, 26}));
    EXPECT_TRUE(region->rect.x + region->pivot.x == 0 + 12 && region->rect.y + region->pivot.y == 0 + 30);
    EXPECT_TRUE(sheet->SetTrim(false) && sheet->RegionOf(0)->rect == (CellRect{0, 0, 32, 32}) && sheet->RegionOf(0)->pivot == (Point{12, 30}));
    EXPECT_TRUE(sheet->SetTrim(true));
    // La celda 1 está vacía: no tiene región hasta que se descarta o se marca vacía a propósito, que conserva la celda entera.
    EXPECT_TRUE(!sheet->RegionOf(1));
    EXPECT_TRUE(sheet->SetBlank({1}, true) && sheet->RegionOf(1)->rect == (CellRect{32, 0, 32, 32}));
    EXPECT_TRUE(sheet->DiscardEmpty() == 0 && sheet->SetBlank({1}, false) && sheet->DiscardEmpty() == 1 && !sheet->Cells()[1].kept);
    EXPECT_TRUE(sheet->SetPivot({0}, Point{6, 28}) && sheet->PivotOf(0) == (Point{6, 28}) && sheet->RegionOf(0)->pivot == (Point{1, 24}));
    EXPECT_TRUE(sheet->SetPivot({0}, std::nullopt) && sheet->PivotOf(0) == (Point{12, 30}));
    EXPECT_FALSE(sheet->SetDefaultPivot(Point{1 << 20, 0}));
  }

  // 3. Etiquetas y registro de la pieza: un problema por causa antes de escribir nada; el Character System valida el resto.
  void TestPart() {
    std::string problem;
    Bitmap image(96, 32);
    for (int i = 0; i < 6; ++i) {
      Fill(image, i * 16 + 2, 4, i * 16 + 12, 30, INK);
    }
    std::optional<ImportSheet> sheet = ImportSheet::Create(image, "tira.png", HASH, problem);
    EXPECT_TRUE(sheet->CutGrid(GridSpec{0, 0, 16, 32, 0, 0, 6, 1}, problem) && sheet->DefaultPivot() == (Point{8, 31})); // abajo en el centro de la celda
    std::vector<std::string> problems;
    EXPECT_FALSE(sheet->BuildPart("hoja", problems));
    EXPECT_TRUE(Any(problems, "the part has no fragment") && Any(problems, "cells 0, 1, 2, 3, 4 and 5 have no action, view or frame"));
    PartSpec part;
    part.id = "tira";
    part.slot = "body";
    part.family = "unit";
    part.rig = "unit.v1";
    part.fragments.push_back({"body", "body", "base", ""});
    EXPECT_TRUE(sheet->SetPart(part) && !sheet->SetPart(part));
    // Con acción y vista pero sin cuadro, el problema dice que falta el cuadro, no las tres etiquetas (recorrido de 5B.4).
    EXPECT_TRUE(sheet->SetAction({0, 1, 2, 3}, "idle") && sheet->SetView({3, 2, 1, 0}, CharacterView::SE));
    problems.clear();
    EXPECT_FALSE(sheet->BuildPart("hoja", problems));
    EXPECT_TRUE(Any(problems, "cells 0, 1, 2 and 3 have no frame: number them, or discard them") && Any(problems, "cells 4 and 5 have no action, view or frame"));
    // Cuatro cuadros de idle en SE y dos de walk; numerar sigue el orden de lectura aunque la lista llegue desordenada.
    EXPECT_TRUE(sheet->Number({3, 1, 2, 0}, 0));
    EXPECT_TRUE(sheet->Cells()[3].label.frame == 3);
    // Los de walk se quedan sin numerar: lo hace la mesa al validar, por pose y en orden de lectura; los de idle no se tocan.
    EXPECT_TRUE(sheet->SetAction({4, 5}, "walk") && sheet->SetView({4, 5}, CharacterView::SE));
    EXPECT_TRUE(sheet->NumberUnframed() == 2 && sheet->Cells()[4].label.frame == 0 && sheet->Cells()[5].label.frame == 1 && sheet->Cells()[3].label.frame == 3);
    EXPECT_TRUE(sheet->NumberUnframed() == 0);
    // Si alguna celda de la pose ya tiene cuadro, las que no lo tienen no se numeran solas: el problema lo dice.
    ImportSheet mixed = *sheet;
    EXPECT_TRUE(mixed.ClearLabels({5}) && mixed.SetAction({5}, "walk") && mixed.SetView({5}, CharacterView::SE) && mixed.NumberUnframed() == 0);
    problems.clear();
    EXPECT_TRUE(!mixed.BuildPart("hoja", problems) && Any(problems, "cell 5 has no frame: number it, or discard it"));
    problems.clear();
    std::optional<PreparedPart> prepared = sheet->BuildPart("hoja", problems);
    EXPECT_TRUE(prepared && problems.empty() && prepared->regions == 6 && prepared->variants == (std::vector<std::string>{"standard"}));
    if (!prepared) {
      return; // sin registro no hay nada que mirar: la prueba ya falló arriba
    }
    nlohmann::json json = nlohmann::json::parse(prepared->bytes); // sin const: una clave que falte da null y la comprobación falla, no aborta
    EXPECT_TRUE(json["partId"] == "tira" && json["families"] == nlohmann::json::array({"unit"}) && json["representations"]["2d"]["regions"].size() == 6);
    EXPECT_TRUE(json["representations"]["2d"]["regions"]["body.idle.se.2"] == (nlohmann::json{{"page", "hoja"}, {"rect", {34, 4, 11, 27}}, {"pivot", {6, 27}}}));
    EXPECT_TRUE(json["representations"]["2d"]["fragments"][0]["poses"]["walk"]["SE"] == nlohmann::json::array({"body.walk.se.0", "body.walk.se.1"}));
    const std::optional<PreparedPart> again = sheet->BuildPart("hoja", problems);
    EXPECT_TRUE(again && again->bytes == prepared->bytes && prepared->bytes.back() == '\n');

    // Cuadros repetidos, huecos, fragmentos que no existen y celdas sin arte: cada causa con sus celdas.
    EXPECT_TRUE(sheet->Number({4, 5}, 1)); // walk empieza en 1: falta el 0
    EXPECT_TRUE(sheet->SetFragment({0}, "capa"));
    EXPECT_TRUE(sheet->Number({2}, 1)); // la celda 2 repite el cuadro 1 de la 1
    problems.clear();
    EXPECT_FALSE(sheet->BuildPart("hoja", problems));
    EXPECT_TRUE(Any(problems, "cell 0 names a fragment the part does not have"));
    EXPECT_TRUE(Any(problems, "cells 1 and 2 are both fragment 'body', action 'idle', view SE, frame 1"));
    EXPECT_TRUE(Any(problems, "action 'walk', view SE: frame 0 is missing"));
    EXPECT_TRUE(sheet->ClearLabels({0, 1, 2, 3, 4, 5}) && sheet->SetKept({0, 1, 2, 3, 4, 5}, false));
    problems.clear();
    EXPECT_FALSE(sheet->BuildPart("hoja", problems));
    EXPECT_TRUE(Any(problems, "no kept cell is labeled"));
    // Variantes: las de las celdas se añaden detrás de las declaradas, y cada una lleva su fragmento.
    EXPECT_TRUE(sheet->SetKept({0, 1}, true) && sheet->SetAction({0, 1}, "idle") && sheet->SetView({0, 1}, CharacterView::SE) && sheet->Number({0}, 0) &&
                sheet->Number({1}, 0) && sheet->SetVariant({1}, "rojo"));
    part.variants = {"azul"};
    EXPECT_TRUE(sheet->SetPart(part) && sheet->SetVariant({0}, "azul"));
    problems.clear();
    prepared = sheet->BuildPart("hoja", problems);
    EXPECT_TRUE(prepared.has_value());
    if (!prepared) {
      return;
    }
    nlohmann::json variants = nlohmann::json::parse(prepared->bytes);
    EXPECT_TRUE(variants["variants"] == nlohmann::json::array({"azul", "rojo"}) && variants["representations"]["2d"]["fragments"].size() == 2);
    EXPECT_TRUE(variants["representations"]["2d"]["fragments"][1]["fragmentId"] == "body.rojo" &&
                variants["representations"]["2d"]["fragments"][1]["variants"] == nlohmann::json::array({"rojo"}));
  }

  // 4. Distribución con contrato: la de la hoja de unidades descompone columna y fila y descarta las demás clases.
  void TestLayout() {
    std::string problem;
    std::optional<ImportSheet> sheet = ImportSheet::Create(Bitmap(CELL_W * 48, CELL_H * 56), "units.png", HASH, problem);
    EXPECT_TRUE(Contains(sheet->CheckLayout(UnitsLayout(CLASS)), "cut the sheet into a grid first"));
    EXPECT_TRUE(sheet->CutGrid(GridSpec{0, 0, CELL_W, CELL_H, 0, 0, 48, 56}, problem) && sheet->Cells().size() == 2688);
    EXPECT_TRUE(sheet->CheckLayout(UnitsLayout(CLASS)).empty());
    SheetLayout wrong = UnitsLayout(CLASS);
    wrong.columns[1].count = 5;
    wrong.columns[1].values.pop_back();
    EXPECT_TRUE(Contains(sheet->CheckLayout(wrong), "the columns fields describe 40 columns, but the grid has 48"));
    wrong = UnitsLayout(CLASS);
    wrong.rows[2].values[1] = "Suroeste";
    EXPECT_TRUE(Contains(sheet->CheckLayout(wrong), "'Suroeste' is not a view"));
    wrong = UnitsLayout(CLASS);
    wrong.rows[1].values.pop_back();
    EXPECT_TRUE(Contains(sheet->CheckLayout(wrong), "it needs a name for each of its 2 values"));
    wrong = UnitsLayout(CLASS);
    wrong.rows[0].role = FieldRole::Frame;
    EXPECT_TRUE(Contains(sheet->CheckLayout(wrong), "another field already gives the frame"));
    EXPECT_TRUE(sheet->SetLayout(UnitsLayout(CLASS)) && sheet->ApplyLayout(problem));
    // Celda de la columna 21 (estado 2, fase 5) y la fila 30 (clase 2, equipo 0, dirección 2): attack, NE, cuadro 5.
    const ImportCell &cell = sheet->Cells()[30 * 48 + 21];
    EXPECT_TRUE(cell.kept && cell.label.action == "attack" && cell.label.view == CharacterView::NE && cell.label.frame == 5 && cell.label.variant == TEAMS[0]);
    EXPECT_FALSE(sheet->Cells()[31 * 48 + 21].kept); // clase 3: otra pieza
    std::size_t kept = 0;
    for (const ImportCell &item : sheet->Cells()) {
      kept += item.kept ? 1 : 0;
    }
    EXPECT_TRUE(kept == 384); // 6 estados x 8 fases x 2 equipos x 4 direcciones
    EXPECT_FALSE(sheet->ApplyLayout(problem)); // otra vez lo mismo: no cambia nada
  }

  // 5. Borradores: bytes canónicos, ida y vuelta exacta y lectura estricta con un diagnóstico por causa.
  void TestDrafts() {
    std::string problem;
    Bitmap image(64, 32);
    Fill(image, 3, 3, 20, 30, INK);
    std::optional<ImportSheet> sheet = ImportSheet::Create(image, "borrador.png", HASH, problem);
    EXPECT_TRUE(sheet->CutGrid(GridSpec{0, 0, 32, 32, 0, 0, 2, 1}, problem) && sheet->SetPart(UnitPart()) && sheet->SetAction({0}, "idle") &&
                sheet->SetView({0}, CharacterView::SE) && sheet->Number({0}, 0) && sheet->SetPivot({0}, Point{10, 29}) && sheet->SetKept({1}, false) &&
                sheet->SetLayout(UnitsLayout(0)) && sheet->SetVariant({0}, "azul"));
    const std::optional<std::string> bytes = WriteImport(*sheet, problem);
    EXPECT_TRUE(bytes && WriteImport(*sheet, problem) == bytes && Contains(*bytes, "\n    {\"rect\":[0,0,32,32],\"grid\":[0,0],\"kept\":true"));
    std::optional<ImportSheet> read = ReadImport(*bytes, image, HASH, problem);
    EXPECT_TRUE(read && read->Cells() == sheet->Cells() && read->Part() == sheet->Part() && read->Layout() == sheet->Layout() &&
                read->Grid() == sheet->Grid() && read->Mode() == CutMode::Grid && read->DefaultPivot() == sheet->DefaultPivot() && read->Image() == image);
    EXPECT_TRUE(read && WriteImport(*read, problem) == bytes);

    const auto broken = [&](const std::string &from, const std::string &to) {
      std::string text = *bytes;
      const std::size_t at = text.find(from);
      EXPECT_TRUE(at != std::string::npos);
      text.replace(at, from.size(), to);
      problem.clear();
      EXPECT_FALSE(ReadImport(text, image, HASH, problem));
      return problem;
    };
    EXPECT_TRUE(Contains(broken("\"trim\": true", "\"trim\": 1"), "field 'trim' must be true or false"));
    EXPECT_TRUE(Contains(broken("{\n  \"format\"", "{\n  \"extra\": 0,\n  \"format\""), "unknown field 'extra'"));
    EXPECT_TRUE(Contains(broken("\"schemaVersion\": 1", "\"schemaVersion\": 2"), "schemaVersion 2 is not supported"));
    EXPECT_TRUE(Contains(broken("\"cut\": \"grid\"", "\"cut\": \"tijera\""), "'tijera' is not a way of cutting"));
    EXPECT_TRUE(Contains(broken("{\"rect\":[0,0,32,32]", "{\"rect\":[40,0,32,32]"), "cell 0: its rectangle must be at least 1x1 and inside"));
    EXPECT_TRUE(Contains(broken("\"view\":\"SE\"", "\"view\":\"Sur\""), "cell 0: field 'view' must be null or a view"));
    EXPECT_TRUE(Contains(broken("\"role\": \"view\"", "\"role\": \"giro\""), "'giro' is not a role"));
    problem.clear();
    EXPECT_FALSE(ReadImport(*bytes, image, std::string(64, 'b'), problem));
    EXPECT_TRUE(Contains(problem, "the image next to the draft changed"));
    EXPECT_FALSE(ReadImport(*bytes, Bitmap(32, 32), HASH, problem));
    EXPECT_TRUE(Contains(problem, "describes a 64x32 image, but it is 32x32"));
  }

  // 6. La sesión con la raíz y la forma de la hoja de unidades de Plaguefront, de la importación a la composición del motor.
  void TestUnitsSheet(const fs::path &root) {
    const fs::path content = root / "Content";
    WriteUnitsCatalog(content);
    const fs::path png = root / "Fuera" / "units.png";
    fs::create_directories(png.parent_path());
    const Bitmap units = UnitsSheet();
    EXPECT_TRUE(WritePng(png, units).empty());
    const AeProject::CharacterCatalogRef reference{"fixture-units", "1.0.0", "Characters/Units/1.0.0/catalog.json"};
    const std::vector<AeProject::Descriptor> games = {Game("Plaza", reference)};
    const std::map<std::string, std::string> before = Fingerprints(content);
    const fs::path folder = ImportsFolder(root, "Plaza");

    std::string problem;
    {
      Workbench bench;
      bench.Sync(root, games, 1);
      EXPECT_TRUE(bench.Select("Plaza") && bench.Catalog().catalog && bench.Imports().empty());
      EXPECT_FALSE(bench.CheckSheet()); // sin hoja no hay nada que comprobar

      // Importar: el PNG se copia intacto junto al borrador, fuera de Content/, con una pieza propuesta desde el rig del catálogo.
      EXPECT_TRUE(bench.CreateImport(png, problem) && bench.Sheet() && bench.SheetName() == "units" && !bench.SheetDirty());
      EXPECT_TRUE(Read(folder / "units.png") == Read(png) && fs::exists(folder / "units.json") && bench.Imports() == (std::vector<std::string>{"units"}));
      EXPECT_TRUE(bench.Sheet()->Sha256() == Sha256Hex(Read(png)) && bench.Sheet()->Image() == units);
      if (bench.Sheet() == nullptr) {
        return; // sin hoja no hay nada más que probar: la prueba ya falló arriba
      }
      EXPECT_TRUE(bench.Sheet()->Part().rig == "unit.v1" && bench.Sheet()->Part().fragments.size() == 1 &&
                  bench.Sheet()->Part().fragments[0].layer == "body" && bench.Sheet()->Part().fragments[0].socket == "base");

      // Corte en el orden del contrato y distribución: la clase 2 en sus cuatro direcciones, seis estados y dos equipos.
      ImportSheet &sheet = *bench.Sheet();
      EXPECT_TRUE(sheet.CutGrid(GridSpec{0, 0, CELL_W, CELL_H, 0, 0, 48, 56}, problem) && sheet.Cells().size() == 2688);
      for (const int index : {0, 47, 48, 2687}) {
        const ImportCell &cell = sheet.Cells()[static_cast<std::size_t>(index)];
        EXPECT_TRUE(cell.column == index % 48 && cell.row == index / 48 && cell.rect == (CellRect{(index % 48) * CELL_W, (index / 48) * CELL_H, CELL_W, CELL_H}));
      }
      EXPECT_TRUE(sheet.SetDefaultPivot(ANCHOR) && sheet.SetLayout(UnitsLayout(CLASS)) && sheet.ApplyLayout(problem) && sheet.SetPart(UnitPart()));
      EXPECT_TRUE(bench.SheetDirty());
      bench.Tick(10.0);
      bench.Tick(12.5); // autoguardado
      EXPECT_FALSE(bench.SheetDirty());

      // Validar: el catálogo candidato se escribe aparte y lo valida el Character System; el de la raíz no cambia.
      EXPECT_TRUE(bench.CheckSheet() && bench.CheckCurrent() && bench.Check().problems.empty() && bench.Check().regions == 384);
      EXPECT_TRUE(Fingerprints(content) == before);
      const CandidateCheck &check = bench.Check();
      if (!check.catalog) {
        for (const std::string &line : check.problems) {
          std::printf("candidate: %s\n", line.c_str());
        }
        return; // sin candidato no hay nada que componer: la prueba ya falló arriba y lo dice
      }
      EXPECT_TRUE(check.content == PreviewFolder(root, "Plaza") / "Content" && fs::exists(check.content / "Characters/Units/1.0.0/parts/characterlab-part.json"));
      EXPECT_TRUE(check.page < check.catalog->Pages().size() && check.catalog->Pages()[check.page].id == "characterlab.units" &&
                  check.catalog->Pages()[check.page].sha256 == Sha256Hex(Read(png)));

      // Composición del motor: cada cuadro de cada estado, dirección y equipo, con los pies en el ancla después del recorte.
      AnimationManager animations;
      CharacterSprite2D agent(check.catalog, PREVIEW_DEFINITION, animations, 1);
      EXPECT_TRUE(agent.Valid());
      const CharacterRig2D *rig = check.catalog->RigOf(PREVIEW_DEFINITION);
      const sf::Vector2f feet(300.f, 400.f);
      agent.SetFeet(feet);
      int checked = 0, wrong = 0, missed = 0;
      for (int team = 0; team < 2; ++team) {
        CharacterAppearance appearance = agent.Appearance();
        appearance.slots["body"].variant = TEAMS[static_cast<std::size_t>(team)];
        CharacterProblems problems;
        EXPECT_TRUE(agent.ApplyAppearance(appearance, problems));
        for (int state = 0; state < 6; ++state) {
          const std::string &action = STATES[static_cast<std::size_t>(state)];
          EXPECT_TRUE(agent.SetAction(action));
          const float fps = check.catalog->ClipOf(*rig, action)->fps;
          for (int direction = 0; direction < 4; ++direction) {
            agent.SetView(DIRECTIONS[static_cast<std::size_t>(direction)]);
            EXPECT_TRUE(agent.Restart());
            std::set<int> seen;
            for (int step = 0; step < 8; ++step) {
              const int frame = agent.Frame();
              seen.insert(frame);
              const Shape shape = ShapeOf(state, frame, CLASS, team, direction);
              const int column = state * 8 + frame;
              const int row = CLASS + 7 * team + 14 * direction;
              const std::vector<CharacterDrawFragment> &fragments = agent.Fragments();
              const CharacterRect expected{column * CELL_W + shape.x0, row * CELL_H + shape.y0, shape.x1 - shape.x0 + 1, shape.y1 - shape.y0 + 1};
              const sf::Vector2f position(feet.x - static_cast<float>(ANCHOR.x - shape.x0), feet.y - static_cast<float>(ANCHOR.y - shape.y0));
              const bool right = fragments.size() == 1 && fragments[0].page == check.page && fragments[0].rect == expected && fragments[0].position == position &&
                                 !fragments[0].flipped;
              wrong += right ? 0 : 1;
              ++checked;
              animations.AdvanceGroup(1, 1.001f / fps);
            }
            missed += seen.size() == 8 ? 0 : 1;
          }
        }
      }
      EXPECT_TRUE(checked == 384 && wrong == 0 && missed == 0);
      // Una vista que el rig no dibuja sale de su alternativa: S usa el arte de SE.
      EXPECT_TRUE(agent.SetAction("idle") && agent.Restart());
      agent.SetView(CharacterView::SE);
      const std::vector<CharacterDrawFragment> southEast = agent.Fragments();
      agent.SetView(CharacterView::S);
      EXPECT_TRUE(southEast.size() == 1 && agent.Fragments().size() == 1 && agent.Fragments()[0].rect == southEast[0].rect);

      // Una acción sin arte no pasa la cobertura del Character System: lo dice con la acción y la vista.
      std::vector<std::size_t> cast;
      for (std::size_t i = 0; i < sheet.Cells().size(); ++i) {
        if (sheet.Cells()[i].kept && sheet.Cells()[i].label.action == "cast") {
          cast.push_back(i);
        }
      }
      EXPECT_TRUE(cast.size() == 64 && sheet.SetKept(cast, false));
      EXPECT_FALSE(bench.CheckSheet());
      EXPECT_TRUE(bench.Checked() && bench.CheckCurrent() && Any(bench.Check().problems, "action 'cast'") && Any(bench.Check().problems, "[missing-coverage"));
      EXPECT_TRUE(sheet.SetKept(cast, true));
      // Un cuadro de menos: la pose ya no tiene los ocho cuadros del clip.
      std::vector<std::size_t> last;
      for (std::size_t i = 0; i < sheet.Cells().size(); ++i) {
        if (sheet.Cells()[i].kept && sheet.Cells()[i].label.action == "walk" && sheet.Cells()[i].label.frame == 7) {
          last.push_back(i);
        }
      }
      EXPECT_TRUE(last.size() == 8 && sheet.SetKept(last, false));
      EXPECT_FALSE(bench.CheckSheet());
      EXPECT_TRUE(Any(bench.Check().problems, "walk"));
      EXPECT_TRUE(sheet.SetKept(last, true) && bench.CheckSheet());
      EXPECT_TRUE(Fingerprints(content) == before);

      // Cerrar guarda; otra importación del mismo archivo no pisa la anterior.
      EXPECT_TRUE(bench.CloseImport(problem) && bench.Sheet() == nullptr && !bench.Checked());
      EXPECT_TRUE(bench.CreateImport(png, problem) && bench.SheetName() == "units-2" && bench.Imports() == (std::vector<std::string>{"units", "units-2"}));
    }

    // Reabrir en otra sesión: la hoja vuelve igual, con su pivote después del recorte y sus etiquetas.
    {
      Workbench bench;
      bench.Sync(root, games, 1);
      EXPECT_TRUE(bench.Select("Plaza") && bench.OpenImport("units", problem));
      if (bench.Sheet() == nullptr) {
        return;
      }
      const ImportSheet &sheet = *bench.Sheet();
      EXPECT_TRUE(sheet.Cells().size() == 2688 && sheet.DefaultPivot() == ANCHOR && sheet.Part() == UnitPart() && sheet.Layout() == UnitsLayout(CLASS));
      const std::size_t index = (CLASS + 14) * 48 + 13; // estado 1 (walk), fase 5, equipo 0, dirección SW
      const std::optional<CellRegion> region = sheet.RegionOf(index);
      const Shape shape = ShapeOf(1, 5, CLASS, 0, 1);
      EXPECT_TRUE(region && region->pivot == (Point{ANCHOR.x - shape.x0, ANCHOR.y - shape.y0}) &&
                  region->rect.x + region->pivot.x == sheet.Cells()[index].rect.x + ANCHOR.x);
      EXPECT_TRUE(sheet.Cells()[index].label.action == "walk" && sheet.Cells()[index].label.view == CharacterView::SW);
      EXPECT_TRUE(bench.CheckSheet() && bench.Check().regions == 384);
    }

    // Si el PNG de al lado cambia, el borrador no se abre y lo dice.
    Write(folder / "units-2.png", Read(png) + "x");
    {
      Workbench bench;
      bench.Sync(root, games, 1);
      EXPECT_TRUE(bench.Select("Plaza"));
      EXPECT_FALSE(bench.OpenImport("units-2", problem));
      EXPECT_TRUE(Contains(problem, "units-2.json") && Contains(problem, "the image next to the draft changed") && bench.Sheet() == nullptr);
    }
  }
  // 7. Ensayo opcional con la hoja real de unidades de Plaguefront (LAB-01), solo si AE_TEST_PLAGUEFRONT_UNITS da una copia de units.png:
  // las siete clases, cada una como pieza validada por el Character System y con los pies en el ancla en cada cuadro después del recorte.
  void TestRealUnits(const fs::path &root, const fs::path &png) {
    const std::array<std::string, 7> classes = {"saber", "archer", "lancer", "rider", "caster", "assassin", "berserker"};
    WriteUnitsCatalog(root / "Content");
    const AeProject::CharacterCatalogRef reference{"fixture-units", "1.0.0", "Characters/Units/1.0.0/catalog.json"};
    const std::vector<AeProject::Descriptor> games = {Game("Plaza", reference)};
    Workbench bench;
    bench.Sync(root, games, 1);
    std::string problem;
    EXPECT_TRUE(bench.Select("Plaza") && bench.CreateImport(png, problem));
    if (bench.Sheet() == nullptr) {
      std::printf("plaguefront units: %s could not be imported: %s\n", png.string().c_str(), problem.c_str());
      return;
    }
    ImportSheet &sheet = *bench.Sheet();
    std::printf("plaguefront units: %s, %dx%d, sha256 %s\n", png.filename().string().c_str(), sheet.Image().Width(), sheet.Image().Height(), sheet.Sha256().c_str());
    EXPECT_TRUE(sheet.Image().Width() == CELL_W * 48 && sheet.Image().Height() == CELL_H * 56);
    EXPECT_TRUE(sheet.CutGrid(GridSpec{0, 0, CELL_W, CELL_H, 0, 0, 48, 56}, problem) && sheet.Cells().size() == 2688 && sheet.SetDefaultPivot(ANCHOR));
    std::size_t empty = 0;
    for (const ImportCell &cell : sheet.Cells()) {
      empty += OpaqueBounds(sheet.Image(), cell.rect) ? 0 : 1;
    }
    std::printf("plaguefront units: 2688 cells cut in contract order, %d without any visible pixel\n", static_cast<int>(empty));
    for (int cls = 0; cls < 7; ++cls) {
      PartSpec part = UnitPart();
      part.id = classes[static_cast<std::size_t>(cls)];
      EXPECT_TRUE(sheet.SetLayout(UnitsLayout(cls)) && sheet.ApplyLayout(problem) && sheet.SetPart(part));
      const auto started = std::chrono::steady_clock::now();
      const bool valid = bench.CheckSheet();
      const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
      EXPECT_TRUE(valid);
      if (!valid) {
        for (std::size_t i = 0; i < std::min<std::size_t>(5, bench.Check().problems.size()); ++i) {
          std::printf("plaguefront units: class '%s': %s\n", part.id.c_str(), bench.Check().problems[i].c_str());
        }
        continue;
      }
      // Cada cuadro de la composición del motor: la región recortada de su celda, con el ancla (24, 56) de la celda en los pies.
      const CandidateCheck &check = bench.Check();
      AnimationManager animations;
      CharacterSprite2D agent(check.catalog, PREVIEW_DEFINITION, animations, 1);
      const CharacterRig2D *rig = check.catalog->RigOf(PREVIEW_DEFINITION);
      const sf::Vector2f feet(300.f, 400.f);
      agent.SetFeet(feet);
      int checked = 0, wrong = 0;
      for (int team = 0; team < 2; ++team) {
        CharacterAppearance appearance = agent.Appearance();
        appearance.slots["body"].variant = TEAMS[static_cast<std::size_t>(team)];
        CharacterProblems problems;
        EXPECT_TRUE(agent.ApplyAppearance(appearance, problems));
        for (int state = 0; state < 6; ++state) {
          EXPECT_TRUE(agent.SetAction(STATES[static_cast<std::size_t>(state)]));
          const float fps = check.catalog->ClipOf(*rig, STATES[static_cast<std::size_t>(state)])->fps;
          for (int direction = 0; direction < 4; ++direction) {
            agent.SetView(DIRECTIONS[static_cast<std::size_t>(direction)]);
            (void)agent.Restart();
            for (int step = 0; step < 8; ++step) {
              const int frame = agent.Frame();
              const CellRect cell{(state * 8 + frame) * CELL_W, (cls + 7 * team + 14 * direction) * CELL_H, CELL_W, CELL_H};
              const std::optional<CellRect> bounds = OpaqueBounds(sheet.Image(), cell);
              const std::vector<CharacterDrawFragment> &fragments = agent.Fragments();
              const bool right = bounds && fragments.size() == 1 && fragments[0].rect == CharacterRect{bounds->x, bounds->y, bounds->width, bounds->height} &&
                                 fragments[0].position.x + static_cast<float>(ANCHOR.x - (bounds->x - cell.x)) == feet.x &&
                                 fragments[0].position.y + static_cast<float>(ANCHOR.y - (bounds->y - cell.y)) == feet.y;
              wrong += right ? 0 : 1;
              ++checked;
              animations.AdvanceGroup(1, 1.001f / fps);
            }
          }
        }
      }
      EXPECT_TRUE(checked == 384 && wrong == 0);
      std::printf("plaguefront units: class '%s': valid, %d regions, %d frames composed, %d off the anchor, validated in %lld ms\n", part.id.c_str(),
                  static_cast<int>(check.regions), checked, wrong, static_cast<long long>(elapsed));
    }
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_import");
  TestCut();
  TestPivots();
  TestPart();
  TestLayout();
  TestDrafts();
  TestUnitsSheet(workspace.Root() / "Raiz");
  if (const char *units = std::getenv("AE_TEST_PLAGUEFRONT_UNITS"); units != nullptr && *units != '\0') {
    TestRealUnits(workspace.Root() / "Real", fs::path(units));
  }
  return TestSupport::Result();
}
