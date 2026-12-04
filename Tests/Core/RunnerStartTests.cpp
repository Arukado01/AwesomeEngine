#include "Core/EngineConfig.h"
#include "TestSupport.h"
#include "Utils/LaunchFolder.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

// El arranque del runner, enlazado aquí como en un juego: qué Config.json leyó gConfig, que se construye antes de main, dice dónde se situó el ejecutable.
int main() {
  namespace fs = std::filesystem;
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false); // la prueba negativa comprueba que un fallo se ve
  }
  const char *raw = std::getenv("AE_RUNNER_START_CASE");
  const std::string mode = raw ? raw : "";
  const fs::path executable = LaunchFolder::Executable();
  EXPECT_TRUE(!executable.empty());
  EXPECT_TRUE(gConfig.issues.empty());
  EXPECT_TRUE(gConfig.windowTitle == "Fixture");

  if (mode == "own") {
    // Con su Content/ al lado y lanzado desde una carpeta que tiene otro: se situó en la suya y leyó el suyo, que no declara juegos ni primera escena.
    EXPECT_TRUE(fs::equivalent(fs::current_path(), executable.parent_path()));
    EXPECT_TRUE(fs::is_regular_file("Content/Config.json"));
    EXPECT_TRUE(gConfig.configuredGames == 0 && gConfig.games.size() == 1 && gConfig.games.front().name == "Generated");
    EXPECT_TRUE(gConfig.firstScene == "Menu");
    EXPECT_TRUE(gConfig.minimumWindowSize == sf::Vector2u(400, 300));
  } else if (mode == "bare") {
    // Sin Content/ al lado, como el ejecutable mínimo del motor: sigue en la carpeta desde la que se lanzó y lee el de ella, con sus dos juegos.
    EXPECT_TRUE(!fs::exists(executable.parent_path() / "Content"));
    EXPECT_TRUE(!fs::equivalent(fs::current_path(), executable.parent_path()));
    EXPECT_TRUE(fs::is_regular_file("Content/Config.json"));
    EXPECT_TRUE(gConfig.configuredGames == 2 && gConfig.games.size() == 3 && gConfig.games.front().name == "A");
    EXPECT_TRUE(gConfig.firstScene == "B");
    EXPECT_TRUE(gConfig.minimumWindowSize == sf::Vector2u(640, 480));
  } else {
    std::fprintf(stderr, "AE_RUNNER_START_CASE not recognized: %s\n", mode.c_str());
    return 1;
  }
  return TestSupport::Result();
}
