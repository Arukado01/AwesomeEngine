// Paletas e imágenes de CharacterLab (5B.2, Docs 04 §9.1): formato propio, GIMP (.gpl) y .hex, y PNG de ida y vuelta.
#include "CharacterLab/DrawingFile.h"
#include "CharacterLab/Palette.h"
#include "CharacterLab/Workbench.h"
#include "ProjectGenerator/Text.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;

  constexpr Rgba RED{255, 0, 0, 255};

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void Write(const fs::path &file, const std::string &bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << bytes;
  }

  void TestColors() {
    EXPECT_TRUE(FormatColor(Rgba{30, 62, 118, 255}) == "#1e3e76ff");
    EXPECT_TRUE(ParseColor("#1E3E76") == (Rgba{30, 62, 118, 255}) && ParseColor("1e3e7680") == (Rgba{30, 62, 118, 128}));
    for (const char *bad : {"", "#12345", "#1234567", "#12345g", "123456789"}) {
      EXPECT_FALSE(ParseColor(bad).has_value());
    }
    EXPECT_TRUE(DefaultPalette().colors.size() == 16 && DefaultPalette().name == "Basica");
  }

  void TestOwnFormat() {
    const Palette palette{"Ceniza", {Rgba{30, 62, 118, 255}, Rgba{0, 0, 0, 0}}};
    const std::string bytes = WritePalette(palette);
    EXPECT_TRUE(bytes == "{\n  \"format\": \"awesome-characterlab-palette\",\n  \"schemaVersion\": 1,\n  \"colors\": [\n    \"#1e3e76ff\",\n    \"#00000000\"\n  ]\n}\n");
    std::string problem;
    EXPECT_TRUE(ReadPalette(bytes, "Ceniza", problem) == palette);
    const auto rejects = [](const std::string &text, const std::string &expected) {
      std::string problem;
      const bool read = ReadPalette(text, "x", problem).has_value();
      EXPECT_TRUE(!read && Contains(problem, expected));
      if (read || !Contains(problem, expected)) {
        std::fprintf(stderr, "  se esperaba \"%s\" y llegó \"%s\"\n", expected.c_str(), problem.c_str());
      }
    };
    rejects("[]", "not a JSON object");
    rejects(R"({"format": "otra", "schemaVersion": 1, "colors": []})", "not a CharacterLab palette");
    rejects(R"({"format": "awesome-characterlab-palette", "schemaVersion": 2, "colors": []})", "newer CharacterLab");
    rejects(R"({"format": "awesome-characterlab-palette", "schemaVersion": 1, "colors": [], "name": "x"})", "unknown field 'name'");
    rejects(R"({"format": "awesome-characterlab-palette", "schemaVersion": 1, "colors": ["#ff0000"]})", "colors[0] must be \"#rrggbbaa\"");
    rejects(R"({"format": "awesome-characterlab-palette", "schemaVersion": 1})", "field 'colors' must be an array");
    std::string many = R"({"format": "awesome-characterlab-palette", "schemaVersion": 1, "colors": [)";
    for (int i = 0; i <= static_cast<int>(MAX_PALETTE_COLORS); ++i) {
      many += std::string(i == 0 ? "" : ",") + "\"#000000ff\"";
    }
    rejects(many + "]}", "at most 256 colors");
  }

  void TestExternalFormats() {
    // GIMP, Aseprite y Krita: cabecera, Name, Columns, comentarios y nombres de color; con BOM y CRLF.
    std::string problem;
    const std::optional<Palette> gpl = ImportGpl("\xEF\xBB\xBFGIMP Palette\r\nName: Corona\r\nColumns: 4\r\n# ceniza\r\n 30  62 118\tAzul\r\n255 255 255\r\n\r\n", "Corona", problem);
    EXPECT_TRUE(gpl && gpl->colors == (std::vector<Rgba>{{30, 62, 118, 255}, {255, 255, 255, 255}}) && gpl->name == "Corona");
    EXPECT_FALSE(ImportGpl("Paleta\n0 0 0\n", "x", problem).has_value());
    EXPECT_TRUE(Contains(problem, "line 1"));
    EXPECT_FALSE(ImportGpl("GIMP Palette\n0 0 256\n", "x", problem).has_value());
    EXPECT_TRUE(Contains(problem, "line 2: expected three values from 0 to 255"));
    EXPECT_FALSE(ImportGpl("GIMP Palette\n10 20\n", "x", problem).has_value());
    const std::optional<Palette> hex = ImportHex("1e3e76\n#FFFFFF\n\n", "Hex", problem);
    EXPECT_TRUE(hex && hex->colors.size() == 2 && hex->colors[1] == (Rgba{255, 255, 255, 255}));
    EXPECT_FALSE(ImportHex("1e3e76\nazul\n", "x", problem).has_value());
    EXPECT_TRUE(Contains(problem, "line 2"));
    // Exportar: lo que se escribe se vuelve a leer igual (sin alfa: los dos formatos no lo guardan).
    const Palette palette{"Pacto", {{87, 28, 50, 255}, {169, 46, 76, 255}}};
    EXPECT_TRUE(ExportGpl(palette) == "GIMP Palette\nName: Pacto\nColumns: 8\n#\n 87  28  50\t#571c32\n169  46  76\t#a92e4c\n");
    EXPECT_TRUE(ExportHex(palette) == "571c32\na92e4c\n");
    EXPECT_TRUE(ImportGpl(ExportGpl(palette), "Pacto", problem) == palette && ImportHex(ExportHex(palette), "Pacto", problem) == palette);
  }

  // Nombres sacados de un archivo: letras sin tilde ni diéresis, el resto a «_», y «Imagen» si no queda nada válido.
  void TestNames() {
    const auto stem = [](const std::string &name) { return FileStem(AeProject::Text::PathFromUtf8(name), 44); };
    EXPECT_TRUE(stem("Cañón azul.png") == "Canon_azul" && stem("Pingüino ÁÉÍÓÚ.png") == "Pinguino_AEIOU");
    EXPECT_TRUE(stem("2×2.png") == "2_2" && stem("日本.png") == "Imagen" && stem("--ojo.png") == "ojo");
    EXPECT_TRUE(stem(std::string(60, 'a') + ".png") == std::string(44, 'a'));
  }

  void TestFiles(const TestSupport::TempWorkspace &workspace) {
    const fs::path root = workspace.Root() / "Raiz";
    EXPECT_TRUE(PalettesFolder(root, "Isla") == root / "Games" / "Projects" / ".ae-characterlab" / "Isla" / "palettes");
    EXPECT_TRUE(ExportsFolder(root, "Isla") == root / "Games" / "Projects" / ".ae-characterlab" / "Isla" / "exports");
    const fs::path folder = PalettesFolder(root, "Isla");
    const Palette palette{"Ceniza", {RED}};
    EXPECT_TRUE(SavePalette(folder / "Ceniza.json", palette).empty() && Read(folder / "Ceniza.json") == WritePalette(palette));
    std::string problem;
    EXPECT_TRUE(LoadPalette(folder / "Ceniza.json", problem) == palette);
    Write(folder / "rota.json", "{");
    EXPECT_FALSE(LoadPalette(folder / "rota.json", problem).has_value());
    EXPECT_TRUE(Contains(problem, "rota.json: not a JSON object"));
    EXPECT_TRUE(ListPalettes(folder) == (std::vector<std::string>{"Ceniza", "rota"}));
  }

  // La sesión: paletas del proyecto e imágenes del dibujo abierto.
  void TestWorkbench(const TestSupport::TempWorkspace &workspace) {
    const fs::path root = workspace.Root() / "Taller";
    fs::create_directories(root / "Content");
    AeProject::Descriptor game;
    game.id = "Isla";
    game.characterCatalog = AeProject::CharacterCatalogRef{"isla", "1.0.0", "Characters/Isla/1.0.0/catalog.json"}; // sin manifiesto: da igual para dibujar
    std::vector<std::pair<bool, std::string>> said; // lo que la sesión manda a la Consola: (error, texto)
    Workbench bench([&said](bool error, const std::string &text) { said.emplace_back(error, text); });
    bench.Sync(root, {game}, 1);
    EXPECT_TRUE(bench.Select("Isla"));
    // Sin paletas guardadas, la básica; guardarla la escribe y nombres libres no repiten.
    EXPECT_TRUE(bench.Palettes().size() == 1 && bench.Palettes()[0].name == "Basica" && !fs::exists(PalettesFolder(root, "Isla") / "Basica.json"));
    std::string problem;
    EXPECT_TRUE(bench.StorePalette(bench.Palettes()[0], problem) && fs::exists(PalettesFolder(root, "Isla") / "Basica.json"));
    EXPECT_TRUE(bench.NewPaletteName("Basica") == "Basica-2" && bench.NewPaletteName("Nueva paleta") == "Nueva_paleta");
    EXPECT_FALSE(bench.StorePalette(Palette{"con", {}}, problem)); // nombre reservado de Windows
    // Importar .gpl, .hex y propias con el nombre del archivo; otra extensión no.
    Write(workspace.Root() / "fuera" / "Corona.gpl", "GIMP Palette\n30 62 118\n");
    Write(workspace.Root() / "fuera" / "Basica.hex", "ffffff\n");
    Write(workspace.Root() / "fuera" / "foto.png", "no");
    EXPECT_TRUE(bench.ImportPalette(workspace.Root() / "fuera" / "Corona.gpl", problem) && bench.ImportPalette(workspace.Root() / "fuera" / "Basica.hex", problem));
    EXPECT_TRUE(bench.Palettes().size() == 3 && bench.Palettes()[1].name == "Basica-2" && bench.Palettes()[2].name == "Corona");
    EXPECT_FALSE(bench.ImportPalette(workspace.Root() / "fuera" / "foto.png", problem));
    EXPECT_TRUE(Contains(problem, "only .gpl, .hex and CharacterLab palettes"));
    const std::optional<fs::path> exported = bench.ExportPalette(bench.Palettes()[2], problem);
    EXPECT_TRUE(exported && Read(*exported) == ExportGpl(bench.Palettes()[2]) && fs::exists(ExportsFolder(root, "Isla") / "Corona.hex"));

    // Un PNG como dibujo nuevo: su tamaño y su nombre (la capa, tal cual); otro igual se llama -2; uno mayor que el lienzo no entra.
    Bitmap art(5, 3);
    art.Set(4, 2, RED);
    EXPECT_TRUE(WritePng(workspace.Root() / "fuera" / "Ojo izquierdo.png", art).empty());
    EXPECT_TRUE(bench.CreateFromImage(workspace.Root() / "fuera" / "Ojo izquierdo.png", problem) && bench.DrawingName() == "Ojo_izquierdo");
    EXPECT_TRUE(bench.Document()->Width() == 5 && bench.Document()->Composite().At(4, 2) == RED && bench.Document()->ActiveLayer()->name == "Ojo izquierdo");
    EXPECT_TRUE(bench.CreateFromImage(workspace.Root() / "fuera" / "Ojo izquierdo.png", problem) && bench.DrawingName() == "Ojo_izquierdo-2");
    EXPECT_TRUE(WritePng(workspace.Root() / "fuera" / "Grande.png", Bitmap(MAX_SIDE + 1, 2)).empty());
    EXPECT_FALSE(bench.CreateFromImage(workspace.Root() / "fuera" / "Grande.png", problem));
    EXPECT_TRUE(Contains(problem, "at most 512x512"));
    // Un PNG como capa: encima de la activa y recortado al lienzo, con un aviso si no cabe.
    Bitmap wide(9, 1, RED);
    EXPECT_TRUE(WritePng(workspace.Root() / "fuera" / "Ceja.png", wide).empty());
    said.clear();
    EXPECT_TRUE(bench.ImportLayer(workspace.Root() / "fuera" / "Ceja.png", problem) && bench.Document()->Layers().Count() == 2);
    EXPECT_TRUE(bench.Document()->ActiveLayer()->name == "Ceja" && bench.Document()->Composite().At(4, 0) == RED);
    EXPECT_TRUE(said.size() == 1 && said[0].first && Contains(said[0].second, "cut to the 5x3 canvas; the image is 9x1"));
    EXPECT_FALSE(bench.ImportLayer(workspace.Root() / "fuera" / "foto.png", problem));
    EXPECT_TRUE(Contains(problem, "not a PNG image"));
    // Exportar el dibujo compuesto y la capa activa: PNG que se vuelven a leer igual.
    const std::optional<fs::path> drawing = bench.ExportImage(false, problem);
    const std::optional<fs::path> layer = bench.ExportImage(true, problem);
    EXPECT_TRUE(drawing && drawing->filename() == "Ojo_izquierdo-2.png" && layer && layer->filename() == "Ojo_izquierdo-2-Ceja.png");
    const std::optional<Bitmap> back = drawing ? ReadPng(*drawing, problem) : std::nullopt;
    EXPECT_TRUE(back && *back == bench.Document()->Composite());
    // Exportar dos veces da los mismos bytes.
    const std::string first = drawing ? Read(*drawing) : std::string();
    (void)bench.ExportImage(false, problem);
    EXPECT_TRUE(!first.empty() && drawing && Read(*drawing) == first);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  const TestSupport::TempWorkspace workspace("ae_characterlab_palettes");
  TestColors();
  TestOwnFormat();
  TestExternalFormats();
  TestNames();
  TestFiles(workspace);
  TestWorkbench(workspace);
  return TestSupport::Result();
}
