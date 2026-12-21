#include "Core/EngineConfig.h"
#include "TestSupport.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>

namespace {
  // Algún diagnóstico de config contiene todos los fragmentos.
  bool HasIssue(const EngineConfig &config, std::initializer_list<std::string_view> parts) {
    for (const std::string &issue : config.issues) {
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

  // Lo mismo sobre la configuración del arranque.
  bool HasIssue(std::initializer_list<std::string_view> parts) { return HasIssue(gConfig, parts); }

  // El archivo entero, tal cual.
  std::string ReadText(const char *path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }

  // Los valores por defecto son los de Content/Config.json.
  void ExpectDefaults() {
    EXPECT_TRUE(gConfig.windowTitle == "Awesome Engine");
    EXPECT_NEAR(gConfig.windowSize.x, 800, 0.001);
    EXPECT_NEAR(gConfig.windowSize.y, 800, 0.001);
    EXPECT_TRUE(gConfig.minimumWindowSize == sf::Vector2u(400, 400)); // la mitad del tamaño de diseño
    EXPECT_TRUE(gConfig.frameRateLimit == 120);
    EXPECT_TRUE(gConfig.disableSfmlLogs);
    EXPECT_NEAR(gConfig.maximumDeltaTime.asSeconds(), 0.03, 0.0001);
    EXPECT_NEAR(gConfig.globalVolume, 100, 0.001);
    EXPECT_TRUE(gConfig.backgroundColor == sf::Color(100, 100, 100));
    EXPECT_NEAR(gConfig.cursorSpeed, 800, 0.001);
    EXPECT_NEAR(gConfig.joystickDeadzone, 0.1, 0.0001);
    EXPECT_TRUE(gConfig.firstScene == "Menu"); // sin declararla, el ejecutable abre en el menú del motor
  }

  // El registro generado añade su entrada al final.
  void ExpectGeneratedLast(std::size_t configured) {
    EXPECT_TRUE(gConfig.configuredGames == configured);
    EXPECT_TRUE(gConfig.games.size() == configured + 1);
    if (gConfig.games.size() == configured + 1) {
      EXPECT_TRUE(gConfig.games.back().name == "Generated");
      EXPECT_TRUE(gConfig.games.back().title == "Generated title");
      EXPECT_TRUE(gConfig.games.back().controls == "Generated controls");
    }
  }
} // namespace

int main() {
  const char *raw = std::getenv("AE_CONFIG_CASE");
  const std::string mode = raw ? raw : "";

  if (mode == "valid" || mode == "minimal") {
    // El formato histórico se sigue leyendo igual y sin diagnósticos.
    EXPECT_TRUE(gConfig.issues.empty());
    EXPECT_TRUE(gConfig.windowTitle == "Fixture");
    EXPECT_NEAR(gConfig.windowSize.x, 800, 0.001);
    EXPECT_NEAR(gConfig.windowSize.y, 600, 0.001);
    EXPECT_TRUE(gConfig.disableSfmlLogs);
    EXPECT_NEAR(gConfig.maximumDeltaTime.asSeconds(), 0.25, 0.001);
    EXPECT_NEAR(gConfig.globalVolume, 0.5, 0.001);
    EXPECT_TRUE(gConfig.backgroundColor.r == 10);
    EXPECT_TRUE(gConfig.backgroundColor.g == 20);
    EXPECT_TRUE(gConfig.backgroundColor.b == 30);
    EXPECT_NEAR(gConfig.cursorSpeed, 500, 0.001);
    EXPECT_NEAR(gConfig.joystickDeadzone, 0.2, 0.001);
  }

  if (mode == "valid") {
    EXPECT_TRUE(gConfig.frameRateLimit == 60);
    EXPECT_NEAR(gConfig.cursorSize, 32, 0.001);
    EXPECT_TRUE(gConfig.firstScene == "B"); // el proyecto declara con qué escena abre
    EXPECT_TRUE(gConfig.minimumWindowSize == sf::Vector2u(640, 480)); // y hasta dónde se puede encoger su ventana
    ExpectGeneratedLast(2);
    if (gConfig.games.size() == 3) {
      EXPECT_TRUE(gConfig.games[0].name == "A");
      EXPECT_TRUE(gConfig.games[0].title == "Game A");
      EXPECT_TRUE(gConfig.games[0].controls == "A controls");
      EXPECT_TRUE(gConfig.games[1].name == "B");
      EXPECT_TRUE(gConfig.games[1].title == "Game B");
      EXPECT_TRUE(gConfig.games[1].controls == "B controls");
    }

    // Parse da lo mismo sin tocar gConfig.
    const EngineConfig same = EngineConfig::Parse(ReadText("Content/Config.json"));
    EXPECT_TRUE(same.issues.empty());
    EXPECT_TRUE(same.windowTitle == gConfig.windowTitle && same.windowSize == gConfig.windowSize);
    EXPECT_TRUE(same.frameRateLimit == gConfig.frameRateLimit && same.backgroundColor == gConfig.backgroundColor);
    EXPECT_TRUE(same.games.size() == 2 && same.configuredGames == 2);
    EXPECT_TRUE(same.firstScene == "B" && same.minimumWindowSize == sf::Vector2u(640, 480));

    // El título se decodifica como UTF-8.
    const EngineConfig accents = EngineConfig::Parse(std::string("{\"windowTitle\": \"Luci\xC3\xA9rnagas \xC2\xB7 noche\", ") +
                                                     R"("windowSize": [640, 480], "disableSfmlLogs": true, "maximumDeltaTime": 0.03,
      "globalVolume": 50, "backgroundColor": [1, 2, 3], "cursorSpeed": 800, "joystickDeadzone": 0.1})");
    EXPECT_TRUE(accents.issues.empty() && accents.windowTitle == "Luci\xC3\xA9rnagas \xC2\xB7 noche"); // el texto guardado sigue en UTF-8
    EXPECT_TRUE(accents.Title() == sf::String(U"Luciérnagas · noche") && accents.Title().getSize() == 19);
    EXPECT_TRUE(gConfig.Title() == sf::String("Fixture")); // en ASCII no cambia nada

    // Una escena inicial mal escrita deja el menú.
    const std::string base = R"("windowTitle": "Otro", "windowSize": [640, 480], "disableSfmlLogs": true, "maximumDeltaTime": 0.03,
      "globalVolume": 50, "backgroundColor": [1, 2, 3], "cursorSpeed": 800, "joystickDeadzone": 0.1)";
    const EngineConfig cover = EngineConfig::Parse("{" + base + R"(, "firstScene": "Cover"})");
    EXPECT_TRUE(cover.issues.empty() && cover.firstScene == "Cover");
    const EngineConfig none = EngineConfig::Parse("{" + base + "}");
    EXPECT_TRUE(none.issues.empty() && none.firstScene == "Menu");
    const EngineConfig blank = EngineConfig::Parse("{" + base + R"(, "firstScene": ""})");
    EXPECT_TRUE(blank.issues.size() == 1 && HasIssue(blank, {"Content/Config.json", "'firstScene'", "name of a scene", "empty"}));
    EXPECT_TRUE(blank.firstScene == "Menu");
    const EngineConfig list = EngineConfig::Parse("{" + base + R"(, "firstScene": ["Cover"]})");
    EXPECT_TRUE(list.issues.size() == 1 && HasIssue(list, {"'firstScene'", "name of a scene", "array"}));
    EXPECT_TRUE(list.firstScene == "Menu");

    // Sin mínimo declarado es la mitad del diseño.
    EXPECT_TRUE(none.minimumWindowSize == sf::Vector2u(320, 240));
    const EngineConfig odd = EngineConfig::Parse(R"({"windowTitle": "Otro", "windowSize": [801, 601], "disableSfmlLogs": true,
      "maximumDeltaTime": 0.03, "globalVolume": 50, "backgroundColor": [1, 2, 3], "cursorSpeed": 800, "joystickDeadzone": 0.1})");
    EXPECT_TRUE(odd.issues.empty() && odd.minimumWindowSize == sf::Vector2u(400, 300)); // la mitad entera
    const EngineConfig exact = EngineConfig::Parse("{" + base + R"(, "minimumWindowSize": [640, 480]})");
    EXPECT_TRUE(exact.issues.empty() && exact.minimumWindowSize == sf::Vector2u(640, 480)); // puede llegar al tamaño de diseño
    const EngineConfig wide = EngineConfig::Parse("{" + base + R"(, "minimumWindowSize": [641, 100]})");
    EXPECT_TRUE(wide.issues.size() == 1 && HasIssue(wide, {"Content/Config.json", "'minimumWindowSize'", "larger than windowSize"}));
    EXPECT_TRUE(wide.minimumWindowSize == sf::Vector2u(320, 240)); // mal escrito, queda el de siempre
    const EngineConfig shape = EngineConfig::Parse("{" + base + R"(, "minimumWindowSize": "640x480"})");
    EXPECT_TRUE(shape.issues.size() == 1 && HasIssue(shape, {"'minimumWindowSize'", "list of 2 numbers"}));
    const EngineConfig zero = EngineConfig::Parse("{" + base + R"(, "minimumWindowSize": [0, 240]})");
    EXPECT_TRUE(zero.issues.size() == 1 && HasIssue(zero, {"'minimumWindowSize[0]'", "between 1 and 16384"}));
    EXPECT_TRUE(shape.minimumWindowSize == sf::Vector2u(320, 240) && zero.minimumWindowSize == sf::Vector2u(320, 240));

    // Un valor inválido avisa y el resto se lee.
    const EngineConfig volume = EngineConfig::Parse(R"({"windowTitle": "Otro", "windowSize": [640, 480], "disableSfmlLogs": true,
      "maximumDeltaTime": 0.03, "globalVolume": 150, "backgroundColor": [1, 2, 3], "cursorSpeed": 800, "joystickDeadzone": 0.1})");
    EXPECT_TRUE(volume.issues.size() == 1);
    EXPECT_TRUE(HasIssue(volume, {"Content/Config.json", "'globalVolume'", "between 0 and 100", "150"}));
    EXPECT_NEAR(volume.globalVolume, 100, 0.001);
    EXPECT_TRUE(volume.windowTitle == "Otro" && volume.windowSize == sf::Vector2f(640.f, 480.f));
    EXPECT_TRUE(volume.games.empty() && volume.configuredGames == 0);

    // Los mismos diagnósticos que al arrancar.
    const EngineConfig broken = EngineConfig::Parse("{\"windowTitle\": ");
    EXPECT_TRUE(broken.issues.size() == 1 && HasIssue(broken, {"Content/Config.json", "invalid JSON"}));
    const EngineConfig empty = EngineConfig::Parse("{}");
    EXPECT_TRUE(HasIssue(empty, {"'joystickDeadzone'", "is missing"}) && HasIssue(empty, {"'windowTitle'", "is missing"}));
    EXPECT_TRUE(gConfig.issues.empty() && gConfig.windowTitle == "Fixture"); // gConfig sigue siendo el del arranque
  } else if (mode == "minimal") {
    // Las entradas opcionales ausentes no son un error.
    EXPECT_TRUE(gConfig.frameRateLimit == 120);
    EXPECT_NEAR(gConfig.cursorSize, 24, 0.001);
    EXPECT_TRUE(gConfig.firstScene == "Menu");
    EXPECT_TRUE(gConfig.minimumWindowSize == sf::Vector2u(400, 300)); // la mitad de 800 x 600
    ExpectGeneratedLast(0); // sin lista en Config.json el menú solo tiene lo generado
  } else if (mode == "missing") {
    // Sin archivo arranca con valores por defecto.
    EXPECT_TRUE(gConfig.issues.size() == 1);
    EXPECT_TRUE(HasIssue({"Content/Config.json", "cannot open"}));
    ExpectDefaults();
    ExpectGeneratedLast(0); // el registro generado se añade aunque falte el archivo
  } else if (mode == "invalid") {
    // Un JSON cortado se diagnostica sin excepción.
    EXPECT_TRUE(gConfig.issues.size() == 1);
    EXPECT_TRUE(HasIssue({"Content/Config.json", "invalid JSON", "line"}));
    ExpectDefaults();
    ExpectGeneratedLast(0);
  } else if (mode == "types") {
    // Un diagnóstico por campo y lo válido se conserva.
    EXPECT_TRUE(HasIssue({"Content/Config.json", "'windowTitle'", "string"}));
    EXPECT_TRUE(HasIssue({"'windowSize'", "list of 2"}));
    EXPECT_TRUE(HasIssue({"'frameRateLimit'", "whole number"}));
    EXPECT_TRUE(HasIssue({"'disableSfmlLogs'", "true or false"}));
    EXPECT_TRUE(HasIssue({"'maximumDeltaTime'", "between"}));
    EXPECT_TRUE(HasIssue({"'globalVolume'", "between"}));
    EXPECT_TRUE(HasIssue({"'backgroundColor[2]'"}));
    EXPECT_TRUE(HasIssue({"'cursorSpeed'", "between"}));
    EXPECT_TRUE(HasIssue({"'joystickDeadzone'", "is missing"})); // obligatorio y ausente
    EXPECT_TRUE(HasIssue({"'games[1].name'", "skipped"}));
    EXPECT_TRUE(HasIssue({"'games[2].name'", "skipped"}));
    EXPECT_TRUE(HasIssue({"'firstScene'", "name of a scene", "number"}));
    EXPECT_TRUE(HasIssue({"'minimumWindowSize'", "larger than windowSize"})); // 900 no cabe en el ancho por defecto
    EXPECT_TRUE(gConfig.issues.size() == 13);
    ExpectDefaults();
    EXPECT_NEAR(gConfig.cursorSize, 64, 0.001);
    ExpectGeneratedLast(1);
    EXPECT_TRUE(!gConfig.games.empty() && gConfig.games[0].name == "A");
  } else {
    std::fprintf(stderr, "AE_CONFIG_CASE no reconocido: %s\n", mode.c_str());
    ++TestSupport::failures;
  }

  if (TestSupport::failures > 0) {
    for (const std::string &issue : gConfig.issues) {
      std::fprintf(stderr, "diagnóstico: %s\n", issue.c_str()); // ayuda a ver qué se leyó
    }
  }
  return TestSupport::Result();
}
