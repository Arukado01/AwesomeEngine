#include "Managers/SceneManager.h"
#include "TestSupport.h"

int main() {
  // Sin registro vale cualquier nombre.
  {
    SceneManager scenes;
    EXPECT_TRUE(scenes.ChangeScene("Anything"));
    EXPECT_FALSE(scenes.ChangeScene("Other"));
  }

  // Con registro se rechaza un nombre desconocido.
  {
    SceneManager scenes;
    scenes.SetRegisteredScenes({"Menu", "Runner"});
    EXPECT_FALSE(scenes.ChangeScene("Ghost"));
    EXPECT_TRUE(scenes.ChangeScene("Runner"));
    EXPECT_FALSE(scenes.ChangeScene("Menu")); // ya hay uno pendiente
  }

  // El nombre distingue mayúsculas.
  {
    SceneManager scenes;
    scenes.SetRegisteredScenes({"Runner"});
    EXPECT_FALSE(scenes.ChangeScene("runner"));
  }

  // Reiniciar sin escena no programa nada.
  {
    SceneManager scenes;
    scenes.SetRegisteredScenes({"Menu"});
    scenes.RestartCurrentScene();
    EXPECT_TRUE(scenes.ChangeScene("Menu"));
  }

  return TestSupport::Result();
}
