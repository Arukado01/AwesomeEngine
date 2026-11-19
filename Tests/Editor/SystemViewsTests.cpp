// Lo que calculan sin ventana los paneles de los sistemas (4C.8, ED-09).
// Percentiles de frame, controles en palabras, cargas fallidas y cambios de Save.json.
#include "Editor/SystemViews.h"
#include "TempWorkspace.h"
#include "TestSupport.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
  namespace fs = std::filesystem;

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }

  void Write(const fs::path &file, std::string_view bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // 1. Rendimiento: p50 y p95 de la sesión con la precisión de una casilla, sin guardar cada muestra.
  {
    AeEditor::FrameStats stats;
    EXPECT_TRUE(stats.Count() == 0 && stats.Percentile(0.5f) == 0.f && stats.Mean() == 0.f);
    for (int sample = 1; sample <= 100; ++sample) {
      stats.Add(static_cast<float>(sample));
    }
    EXPECT_TRUE(stats.Count() == 100);
    EXPECT_NEAR(stats.Percentile(0.5f), 50.0, 0.011);
    EXPECT_NEAR(stats.Percentile(0.95f), 95.0, 0.011);
    EXPECT_NEAR(stats.Percentile(1.f), 100.0, 0.011);
    EXPECT_NEAR(stats.Max(), 100.0, 0.0001);
    EXPECT_NEAR(stats.Mean(), 50.5, 0.0001);
    EXPECT_NEAR(stats.Last(), 100.0, 0.0001);
    stats.Add(-1.f); // lo que no es un tiempo no cuenta
    stats.Add(std::numeric_limits<float>::quiet_NaN());
    EXPECT_TRUE(stats.Count() == 100);
    stats.Add(400.f); // más allá de la última casilla: el percentil más alto es el máximo visto
    EXPECT_NEAR(stats.Percentile(1.f), 400.0, 0.0001);
    stats.Reset();
    EXPECT_TRUE(stats.Count() == 0 && stats.Max() == 0.f);
    for (int frame = 0; frame < 10; ++frame) {
      stats.Add(1.234f); // muestras iguales: cualquier percentil es esa muestra, no el borde de su casilla
    }
    EXPECT_NEAR(stats.Percentile(0.5f), 1.234, 0.0001);
  }

  // 2. Entrada: cada control en palabras, con el mando y la dirección del eje.
  {
    const std::string key = AeEditor::DescribeBinding(Input::Keyboard{sf::Keyboard::Scan::Space});
    EXPECT_TRUE(key.starts_with("Teclado: ") && key.size() > std::string_view("Teclado: ").size());
    EXPECT_TRUE(AeEditor::DescribeBinding(Input::Mouse{sf::Mouse::Button::Left}) == "Ratón: izquierdo");
    EXPECT_TRUE(AeEditor::DescribeBinding(Input::Gamepad{GamepadButton::South, 1}) == "Mando 1: Sur");
    EXPECT_TRUE(AeEditor::DescribeBinding(Input::Axis{sf::Joystick::Axis::X, -0.25f, 0}) == "Mando 0: eje X- (umbral 0.25)");
    EXPECT_TRUE(AeEditor::DescribeBinding(Input::Axis{sf::Joystick::Axis::PovY, 0.5f, 2}) == "Mando 2: eje PovY+ (umbral 0.50)");
  }

  // 3. Recursos: las cargas fallidas se reconocen en el registro con su tipo y su nombre; lo demás no.
  {
    using AeEditor::ParseResourceFailure;
    using AeEditor::ResourceFailure;
    EXPECT_TRUE(ParseResourceFailure("Failed to load texture: hero.png") == ResourceFailure({"texture", "hero.png"}));
    EXPECT_TRUE(ParseResourceFailure("Failed to load music: Isla/Tema: noche.ogg") == ResourceFailure({"music", "Isla/Tema: noche.ogg"}));
    EXPECT_TRUE(ParseResourceFailure("Failed to load sound: click.wav") == ResourceFailure({"sound", "click.wav"}));
    EXPECT_TRUE(ParseResourceFailure("Failed to load font: ui.otf") == ResourceFailure({"font", "ui.otf"}));
    EXPECT_FALSE(ParseResourceFailure("Failed to save screenshot to Screenshot_1.png").has_value());
    EXPECT_FALSE(ParseResourceFailure("Failed to load banana: x").has_value());
    EXPECT_FALSE(ParseResourceFailure("Failed to load texture: ").has_value());
    EXPECT_FALSE(ParseResourceFailure("Screenshot saved as x.png").has_value());
  }

  // 4. Guardado: el valor escrito a mano es JSON; lo que no lo es se rechaza con su causa.
  {
    std::string error;
    EXPECT_TRUE(AeEditor::ParseSaveValue("42", error) == nlohmann::json(42) && error.empty());
    EXPECT_TRUE(AeEditor::ParseSaveValue("\"ñandú\"", error) == nlohmann::json("ñandú"));
    EXPECT_TRUE(AeEditor::ParseSaveValue(R"({"a": [1, 2]})", error) == nlohmann::json({{"a", {1, 2}}}));
    EXPECT_FALSE(AeEditor::ParseSaveValue("hola", error).has_value());
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(AeEditor::ParseSaveValue("", error).has_value());
  }

  // 5. Un cambio confirmado pasa por la API pública y se escribe enseguida; con Save.json dañado no se toca nada.
  {
    TestSupport::TempWorkspace workspace("ae_editor_system_views");
    Write(workspace.Content() / "Save.json", R"({"Runner:High Distance":164})");
    {
      SaveManager save;
      EXPECT_TRUE(AeEditor::SaveEditable(save));
      EXPECT_TRUE(AeEditor::ApplySaveChange(save, {"Tetris:High Score", nlohmann::json(5200)}));
      EXPECT_FALSE(save.HasPendingChanges());
      EXPECT_TRUE(nlohmann::json::parse(Read(workspace.Content() / "Save.json")) ==
                  nlohmann::json({{"Runner:High Distance", 164}, {"Tetris:High Score", 5200}}));
      EXPECT_TRUE(AeEditor::ApplySaveChange(save, {"Runner:High Distance", std::nullopt}));
      EXPECT_TRUE(nlohmann::json::parse(Read(workspace.Content() / "Save.json")) == nlohmann::json({{"Tetris:High Score", 5200}}));
    }
    Write(workspace.Content() / "Save.json", "{ dañado");
    {
      SaveManager save;
      EXPECT_FALSE(AeEditor::SaveEditable(save));
      const SaveResult refused = AeEditor::ApplySaveChange(save, {"x", nlohmann::json(1)});
      EXPECT_TRUE(refused.status == SaveStatus::InvalidData && !refused.message.empty());
      EXPECT_FALSE(save.Has("x") || save.HasPendingChanges()); // ni en memoria: el juego no ve un cambio que no se escribió
    }
    EXPECT_TRUE(Read(workspace.Content() / "Save.json") == "{ dañado");
  }

  return TestSupport::Result();
}
