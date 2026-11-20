// Lo que calculan sin ventana los paneles de los sistemas y Ajustes del proyecto (4C.8, ED-09).
// Percentiles de frame, controles en palabras, cargas fallidas, cambios de Save.json y el borrador de Content/Config.json.
#include "Core/EngineConfig.h"
#include "Editor/ProjectSettings.h"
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

  // La plantilla de ae-project (Templates/scene-basic@1/Config.json.in) con el título ya puesto, en LF.
  constexpr std::string_view TEMPLATE = "{\n"
                                        "    \"windowTitle\": \"Isla\",\n"
                                        "    \"windowSize\": [800, 800],\n"
                                        "    \"frameRateLimit\": 120,\n"
                                        "    \"disableSfmlLogs\": true,\n"
                                        "    \"maximumDeltaTime\": 0.03,\n"
                                        "    \"globalVolume\": 100,\n"
                                        "    \"backgroundColor\": [100, 100, 100],\n"
                                        "    \"cursorSize\": 21,\n"
                                        "    \"cursorSpeed\": 800,\n"
                                        "    \"joystickDeadzone\": 0.1,\n"
                                        "    \"games\": []\n"
                                        "}\n";

  std::string Read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }

  void Write(const fs::path &file, std::string_view bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  }

  std::string Crlf(std::string_view text) {
    std::string converted;
    for (const char c : text) {
      if (c == '\n') {
        converted += '\r';
      }
      converted += c;
    }
    return converted;
  }

  // Las líneas que cambian entre dos versiones del mismo archivo, sin contar los saltos de línea.
  std::vector<std::string> ChangedLines(const std::string &before, const std::string &after) {
    const auto lines = [](const std::string &text) {
      std::vector<std::string> list;
      std::istringstream in(text);
      for (std::string line; std::getline(in, line);) {
        list.push_back(line);
      }
      return list;
    };
    const std::vector<std::string> a = lines(before), b = lines(after);
    std::vector<std::string> changed;
    for (std::size_t i = 0; i < std::max(a.size(), b.size()); ++i) {
      if (i >= a.size() || i >= b.size() || a[i] != b[i]) {
        changed.push_back(i < b.size() ? b[i] : a[i]);
      }
    }
    return changed;
  }

  // Algún diagnóstico contiene todos los fragmentos: archivo, campo y causa.
  bool HasIssue(const std::vector<std::string> &issues, std::initializer_list<std::string_view> parts) {
    for (const std::string &issue : issues) {
      bool all = true;
      for (const std::string_view part : parts) {
        all = all && issue.find(part) != std::string::npos;
      }
      if (all) {
        return true;
      }
    }
    return false;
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

  // 6. Ajustes del proyecto: el archivo de la plantilla se lee y se vuelve a escribir igual, con LF o con CRLF.
  {
    TestSupport::TempWorkspace workspace("ae_editor_system_views");
    for (const std::string &bytes : {std::string(TEMPLATE), Crlf(TEMPLATE)}) {
      const fs::path root = workspace.Root() / (bytes.find('\r') != std::string::npos ? "crlf" : "lf");
      Write(root / "Content" / "Config.json", bytes);
      AeEditor::ConfigDraft draft;
      EXPECT_TRUE(draft.Load(root));
      EXPECT_TRUE(draft.Render() == bytes);
      EXPECT_FALSE(draft.Dirty());
      EXPECT_TRUE(draft.Issues().empty() && draft.LoadedIssues().empty());
      EXPECT_TRUE(draft.Text("windowTitle", "") == "Isla" && draft.Number("globalVolume", 0) == 100 && draft.Flag("disableSfmlLogs", false));
      EXPECT_TRUE(draft.Numbers("windowSize", {1, 1}) == std::vector<double>({800, 800}));
    }
  }

  // 7. Un valor inválido (ED-09): el motor lo diría con archivo, campo y causa, y no se guarda; uno válido cambia solo su línea.
  {
    TestSupport::TempWorkspace workspace("ae_editor_system_views");
    const fs::path root = workspace.Root() / "raiz";
    const fs::path file = root / "Content" / "Config.json";
    Write(file, Crlf(TEMPLATE));
    AeEditor::ConfigDraft draft;
    EXPECT_TRUE(draft.Load(root));
    draft.SetNumber("globalVolume", 150);
    EXPECT_TRUE(draft.Dirty());
    EXPECT_TRUE(draft.NewIssues().size() == 1);
    EXPECT_TRUE(HasIssue(draft.NewIssues(), {"Content/Config.json", "'globalVolume'", "between 0 and 100", "150"}));
    std::string message;
    EXPECT_TRUE(draft.Save(message) == AeEditor::ConfigSave::Invalid);
    EXPECT_TRUE(Read(file) == Crlf(TEMPLATE));

    draft.SetNumber("globalVolume", 35);
    draft.SetNumbers("windowSize", {640, 480});
    draft.SetText("windowTitle", "Isla ñandú");
    EXPECT_TRUE(draft.NewIssues().empty());
    EXPECT_TRUE(draft.Save(message) == AeEditor::ConfigSave::Saved && message.empty());
    const std::string saved = Read(file);
    EXPECT_TRUE(ChangedLines(Crlf(TEMPLATE), saved) ==
                std::vector<std::string>({"    \"windowTitle\": \"Isla ñandú\",\r", "    \"windowSize\": [640, 480],\r", "    \"globalVolume\": 35,\r"}));
    EXPECT_FALSE(draft.Dirty());
    EXPECT_TRUE(EngineConfig::Parse(saved).issues.empty());
    EXPECT_FALSE(fs::exists(file.string() + ".tmp") || fs::exists(file.string() + ".lock")); // la sustitución no deja nada

    // Otro escritor lo cambia: no se pisa y el borrador sigue ahí para volver a leer.
    Write(file, saved + "\r\n");
    draft.SetNumber("cursorSpeed", 900);
    EXPECT_TRUE(draft.Save(message) == AeEditor::ConfigSave::ChangedOutside && !message.empty());
    EXPECT_TRUE(Read(file) == saved + "\r\n");
    EXPECT_TRUE(draft.Dirty());
  }

  // 8. Lo que ya fallaba no impide editar lo demás, y lo que el panel no edita (la lista «games») se conserva.
  {
    TestSupport::TempWorkspace workspace("ae_editor_system_views");
    const fs::path root = workspace.Root() / "raiz";
    const fs::path file = root / "Content" / "Config.json";
    std::string text(TEMPLATE);
    text.replace(text.find("\"frameRateLimit\": 120"), std::string_view("\"frameRateLimit\": 120").size(), "\"frameRateLimit\": \"fast\"");
    text.replace(text.find("\"games\": []"), std::string_view("\"games\": []").size(),
                 "\"games\": [\n        {\"name\": \"A\", \"title\": \"Juego A\", \"controls\": \"-\"}\n    ]");
    Write(file, text);
    AeEditor::ConfigDraft draft;
    EXPECT_TRUE(draft.Load(root));
    EXPECT_TRUE(draft.Render() == text); // una lista de objetos, uno por línea
    EXPECT_TRUE(HasIssue(draft.LoadedIssues(), {"'frameRateLimit'", "whole number"}));
    draft.SetFlag("disableSfmlLogs", false);
    EXPECT_TRUE(draft.NewIssues().empty());
    std::string message;
    EXPECT_TRUE(draft.Save(message) == AeEditor::ConfigSave::Saved);
    EXPECT_TRUE(ChangedLines(text, Read(file)) == std::vector<std::string>({"    \"disableSfmlLogs\": false,"}));
    EXPECT_TRUE(EngineConfig::Parse(Read(file)).games.size() == 1);
  }

  // 9. Lo que no se puede leer campo a campo no se edita: falta el archivo o no es JSON.
  {
    TestSupport::TempWorkspace workspace("ae_editor_system_views");
    AeEditor::ConfigDraft draft;
    EXPECT_FALSE(draft.Load(workspace.Root() / "sin-config"));
    EXPECT_TRUE(!draft.Loaded() && draft.Problem().find("Content/Config.json") != std::string::npos);
    Write(workspace.Root() / "rota" / "Content" / "Config.json", "{ \"windowTitle\": ");
    EXPECT_FALSE(draft.Load(workspace.Root() / "rota"));
    EXPECT_TRUE(draft.Problem().find("invalid JSON") != std::string::npos);
    std::string message;
    EXPECT_TRUE(draft.Save(message) == AeEditor::ConfigSave::Unchanged);
  }

  return TestSupport::Result();
}
