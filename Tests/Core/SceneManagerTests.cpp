#include "Managers/SceneManager.h"
#include "TestSupport.h"

int main() {
  // 1. Sin registro se acepta cualquier nombre, como antes; el primer cambio del frame gana.
  {
    SceneManager scenes;
    EXPECT_TRUE(scenes.ChangeScene("Anything"));
    EXPECT_FALSE(scenes.ChangeScene("Other"));
  }

  // 2. Con registro, un nombre desconocido se rechaza y no bloquea un cambio válido.
  {
    SceneManager scenes;
    scenes.SetRegisteredScenes({"Menu", "Runner"});
    EXPECT_FALSE(scenes.ChangeScene("Ghost"));
    EXPECT_TRUE(scenes.ChangeScene("Runner"));
    EXPECT_FALSE(scenes.ChangeScene("Menu")); // ya hay uno pendiente
  }

  // 3. El nombre distingue mayúsculas: "runner" no es "Runner".
  {
    SceneManager scenes;
    scenes.SetRegisteredScenes({"Runner"});
    EXPECT_FALSE(scenes.ChangeScene("runner"));
  }

  // 4. Reiniciar antes de la primera escena no programa un nombre vacío.
  {
    SceneManager scenes;
    scenes.SetRegisteredScenes({"Menu"});
    scenes.RestartCurrentScene();
    EXPECT_TRUE(scenes.ChangeScene("Menu"));
  }

  return TestSupport::Result();
}
