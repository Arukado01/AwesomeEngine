// Borradores de CharacterLab (5B.1, Docs 04 §9.2): bytes canónicos, lectura estricta, nombres y guardado atómico.
#include "CharacterLab/Base64.h"
#include "CharacterLab/DrawingFile.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <SFML/Graphics/Image.hpp>

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
  namespace fs = std::filesystem;
  using namespace AeCharacterLab;
  using Json = nlohmann::ordered_json;

  constexpr Rgba RED{255, 0, 0, 255};

  bool Contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  // Un dibujo con todo lo que se guarda: dos capas, una oculta, bloqueada y a medias, colores raros y el espejo movido.
  DrawingDocument Sample() {
    std::string problem;
    DrawingDocument document = std::move(*DrawingDocument::Create(5, 3, problem));
    document.Paint(0, 0, RED);
    document.Paint(4, 2, Rgba{1, 2, 3, 4}); // casi transparente
    document.Paint(2, 1, Rgba{200, 100, 50, 0}); // transparente con color: el PNG lo conserva igual
    document.AddLayer("Ojos ñ");
    document.Paint(1, 1, Rgba{10, 20, 30, 128});
    document.SetLayerOpacity(document.Active(), 40);
    document.SetLayerVisible(document.Active(), false);
    document.SetLayerLocked(document.Active(), true);
    document.SetSymmetry(Symmetry{true, true, 3, 6});
    return document;
  }

  std::string Write(const DrawingDocument &document) {
    std::string problem;
    const std::optional<std::string> bytes = WriteDrawing(document, problem);
    if (!bytes) {
      std::fprintf(stderr, "WriteDrawing: %s\n", problem.c_str());
    }
    return bytes.value_or(std::string());
  }

  bool SameLayers(const DrawingDocument &a, const DrawingDocument &b) {
    const std::vector<Layer> &left = a.Layers().Layers();
    const std::vector<Layer> &right = b.Layers().Layers();
    if (left.size() != right.size()) {
      return false;
    }
    for (std::size_t i = 0; i < left.size(); ++i) {
      if (left[i].id != right[i].id || left[i].name != right[i].name || left[i].visible != right[i].visible || left[i].locked != right[i].locked ||
          left[i].opacity != right[i].opacity || !(*left[i].pixels == *right[i].pixels)) {
        return false;
      }
    }
    return a.Active() == b.Active() && a.Mirror() == b.Mirror() && a.Width() == b.Width() && a.Height() == b.Height();
  }

  void TestCanonicalBytes() {
    const DrawingDocument document = Sample();
    const std::string bytes = Write(document);
    EXPECT_TRUE(!bytes.empty() && bytes == Write(document)); // el mismo dibujo, los mismos bytes
    EXPECT_TRUE(bytes.rfind("{\n  \"format\": \"awesome-characterlab-drawing\",\n  \"schemaVersion\": 1,\n  \"width\": 5,\n  \"height\": 3,\n", 0) == 0);
    EXPECT_TRUE(bytes.size() > 2 && bytes.substr(bytes.size() - 2) == "}\n");
    const std::size_t symmetry = bytes.find("\"symmetry\"");
    const std::size_t active = bytes.find("\"active\"");
    const std::size_t layers = bytes.find("\"layers\"");
    EXPECT_TRUE(symmetry < active && active < layers); // claves en orden fijo
    EXPECT_TRUE(Contains(bytes, "\"name\": \"Ojos ñ\"") && Contains(bytes, "\"opacity\": 40") && Contains(bytes, "\"axisX2\": 3"));
    // Leer y volver a escribir da los mismos bytes y las mismas capas, píxel a píxel.
    std::string problem;
    const std::optional<DrawingDocument> read = ReadDrawing(bytes, problem);
    EXPECT_TRUE(read.has_value() && problem.empty());
    if (read) {
      EXPECT_TRUE(SameLayers(document, *read) && Write(*read) == bytes);
      EXPECT_TRUE(read->Layers().Layers()[0].pixels->At(2, 1) == (Rgba{200, 100, 50, 0}) && read->Revision() == 0 && !read->CanUndo());
    }
  }

  // Cambia el JSON de un borrador bueno y comprueba que la lectura falla con esa causa.
  void Rejects(const std::function<void(Json &)> &change, const std::string &expected) {
    Json json = Json::parse(Write(Sample()));
    change(json);
    std::string problem;
    const bool read = ReadDrawing(json.dump(2), problem).has_value();
    EXPECT_TRUE(!read && Contains(problem, expected));
    if (read || !Contains(problem, expected)) {
      std::fprintf(stderr, "  se esperaba \"%s\" y llegó \"%s\"\n", expected.c_str(), problem.c_str());
    }
  }

  std::string PngOf(int width, int height) {
    const sf::Image image(sf::Vector2u(static_cast<unsigned>(width), static_cast<unsigned>(height)), sf::Color::Red);
    const std::optional<std::vector<std::uint8_t>> png = image.saveToMemory("png");
    return png ? EncodeBase64(*png) : std::string();
  }

  void TestStrictReading() {
    std::string problem;
    EXPECT_FALSE(ReadDrawing("no es JSON", problem).has_value());
    EXPECT_TRUE(Contains(problem, "not a JSON object"));
    Rejects([](Json &json) { json["format"] = "otra-cosa"; }, "not a CharacterLab drawing");
    Rejects([](Json &json) { json["schemaVersion"] = 2; }, "written by a newer CharacterLab (schemaVersion 2)");
    Rejects([](Json &json) { json["schemaVersion"] = 0; }, "schemaVersion 0 does not exist");
    Rejects([](Json &json) { json["extra"] = true; }, "unknown field 'extra'");
    Rejects([](Json &json) { json.erase("active"); }, "field 'active' is missing");
    Rejects([](Json &json) { json["width"] = 600; }, "between 1x1 and 512x512 pixels, not 600x3");
    Rejects([](Json &json) { json["width"] = 2.5; }, "field 'width' must be an integer");
    Rejects([](Json &json) { json["layers"] = Json::array(); }, "between 1 and 32 layers, not 0");
    Rejects([](Json &json) { json["symmetry"]["axisX2"] = 11; }, "symmetry axes must lie on the canvas");
    Rejects([](Json &json) { json["symmetry"]["mirror"] = 1; }, "symmetry: unknown field 'mirror'");
    Rejects([](Json &json) { json["symmetry"]["horizontal"] = 1; }, "symmetry: field 'horizontal' must be true or false");
    Rejects([](Json &json) { json["active"] = 9; }, "the active layer 9 does not exist");
    Rejects([](Json &json) { json["layers"][1]["id"] = 1; }, "layers[1]: layer id 1 is repeated");
    Rejects([](Json &json) { json["layers"][0]["id"] = 0; }, "layers[0]: field 'id' must be 1 or more");
    Rejects([](Json &json) { json["layers"][0]["opacity"] = 101; }, "opacity 101 is outside 0-100");
    Rejects([](Json &json) { json["layers"][0]["name"] = ""; }, "printable UTF-8");
    Rejects([](Json &json) { json["layers"][0]["name"] = 7; }, "fields 'name' and 'png' must be text");
    Rejects([](Json &json) { json["layers"][0]["png"] = "no*es*base64"; }, "layers[0]: field 'png' is not valid Base64");
    Rejects([](Json &json) { json["layers"][0]["png"] = EncodeBase64(std::vector<std::uint8_t>{'G', 'I', 'F', '8', '9', 'a', 0, 0, 0}); },
            "does not hold a PNG image");
    Rejects([](Json &json) { json["layers"][0]["png"] = EncodeBase64(std::vector<std::uint8_t>{0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3}); },
            "holds a damaged PNG image");
    Rejects([](Json &json) { json["layers"][0]["png"] = PngOf(2, 2); }, "its PNG is 2x2, not the canvas 5x3");
    Rejects([](Json &json) { json["layers"][0]["locked"] = "no"; }, "layers[0]: field 'locked' must be true or false");
  }

  void TestNames() {
    std::string problem;
    for (const char *good : {"Cabeza", "torso_01", "a-b", "9vidas", "Con2"}) {
      EXPECT_TRUE(ValidDrawingName(good, problem));
    }
    for (const char *bad : {"", "-x", "_x", "a b", "ñandu", "a.b", "a/b", "..", "con", "NUL", "Com1", "lpt9"}) {
      EXPECT_FALSE(ValidDrawingName(bad, problem));
    }
    EXPECT_FALSE(ValidDrawingName(std::string(MAX_DRAWING_NAME + 1, 'a'), problem));
    EXPECT_TRUE(ValidDrawingName(std::string(MAX_DRAWING_NAME, 'a'), problem));
    EXPECT_TRUE(ValidDrawingName("aux", problem) == false && Contains(problem, "reserved by Windows"));
    EXPECT_TRUE(DrawingsFolder("R", "Isla") == fs::path("R") / "Games" / "Projects" / ".ae-characterlab" / "Isla" / "drawings");
  }

  void TestFiles() {
    const TestSupport::TempWorkspace workspace("ae_characterlab_drafts");
    const fs::path folder = DrawingsFolder(workspace.Root() / "Raiz", "Isla");
    const DrawingDocument document = Sample();
    // Guardar crea las carpetas, deja los bytes canónicos y ningún temporal.
    EXPECT_TRUE(SaveDrawing(folder / "Cabeza.json", document).empty());
    EXPECT_TRUE(Read(folder / "Cabeza.json") == Write(document) && !fs::exists(folder / "Cabeza.json.tmp"));
    std::string problem;
    const std::optional<DrawingDocument> loaded = LoadDrawing(folder / "Cabeza.json", problem);
    EXPECT_TRUE(loaded && SameLayers(document, *loaded));
    // Volver a guardar sustituye el archivo entero.
    std::string blank;
    const DrawingDocument small = std::move(*DrawingDocument::Create(2, 2, blank));
    EXPECT_TRUE(SaveDrawing(folder / "Cabeza.json", small).empty() && Read(folder / "Cabeza.json") == Write(small));
    // La lista: solo dibujos con nombre válido, sin temporales, bloqueos ni carpetas, sin distinguir mayúsculas.
    EXPECT_TRUE(SaveDrawing(folder / "brazo.json", small).empty() && SaveDrawing(folder / "Antebrazo.json", small).empty());
    std::ofstream(folder / "Pierna.json.tmp") << "a medias";
    std::ofstream(folder / "con.json") << "{}";
    std::ofstream(folder / "notas.txt") << "texto";
    fs::create_directories(folder / "Viejo.json");
    EXPECT_TRUE(ListDrawings(folder) == (std::vector<std::string>{"Antebrazo", "brazo", "Cabeza"}));
    EXPECT_TRUE(ListDrawings(workspace.Root() / "no-existe").empty());
    // Errores con la ruta del archivo delante.
    EXPECT_FALSE(LoadDrawing(folder / "Falta.json", problem).has_value());
    EXPECT_TRUE(Contains(problem, "Falta.json: does not exist"));
    std::ofstream(folder / "Rota.json", std::ios::binary) << "{ roto";
    EXPECT_FALSE(LoadDrawing(folder / "Rota.json", problem).has_value());
    EXPECT_TRUE(Contains(problem, "Rota.json: not a JSON object"));
    // Una carpeta donde iría el temporal impide guardar: se dice por qué y el dibujo anterior queda intacto.
    fs::create_directories(folder / "Cabeza.json.tmp");
    const std::string failure = SaveDrawing(folder / "Cabeza.json", document);
    EXPECT_TRUE(!failure.empty() && Read(folder / "Cabeza.json") == Write(small));
  }

  // H-56: con la caché de PNG por capa, los mismos bytes; solo se vuelve a codificar la capa que cambió y se olvida la que ya no está.
  void TestPngCache() {
    DrawingDocument document = Sample();
    (void)document.SetLayerLocked(document.Active(), false);
    (void)document.AddLayer("Pelo");
    LayerPngCache cache;
    std::string problem;
    const auto cached = [&] { return WriteDrawing(Snapshot(document), problem, &cache).value_or(std::string()); };
    EXPECT_TRUE(cached() == Write(document) && cache.Encoded() == 3 && cache.Size() == 3);
    EXPECT_TRUE(cached() == Write(document) && cache.Encoded() == 3); // nada cambió: no codifica nada
    EXPECT_TRUE(document.Paint(2, 2, RED));
    EXPECT_TRUE(cached() == Write(document) && cache.Encoded() == 4); // solo la capa pintada
    // Deshacer devuelve la imagen de antes: los bytes de antes, con lo ya codificado o codificándola otra vez.
    EXPECT_TRUE(document.Undo() && cached() == Write(document) && cache.Encoded() <= 5);
    EXPECT_TRUE(document.RemoveLayer(document.Active()) && cached() == Write(document) && cache.Size() == 2);
    // Una instantánea retiene sus imágenes: pintar después no cambia lo que escribe.
    const DrawingSnapshot before = Snapshot(document);
    const std::string expected = Write(document);
    EXPECT_TRUE(document.Paint(0, 1, RED));
    EXPECT_TRUE(WriteDrawing(before, problem, &cache).value_or(std::string()) == expected && Write(document) != expected);
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }
  TestCanonicalBytes();
  TestStrictReading();
  TestNames();
  TestFiles();
  TestPngCache();
  return TestSupport::Result();
}
