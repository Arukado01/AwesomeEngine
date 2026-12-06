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

  // Pausa y cierre vuelven al motor al cambiar.
  {
    SceneManager scenes;
    EXPECT_TRUE(scenes.GetPolicy() == ScenePolicy{});
    EXPECT_FALSE(scenes.GetPolicy().handlesPause || scenes.GetPolicy().handlesClose);
    scenes.SetPolicy({.handlesPause = true, .handlesClose = true});
    EXPECT_TRUE(scenes.GetPolicy().handlesPause && scenes.GetPolicy().handlesClose);
    scenes.SetPolicy({.handlesClose = true});
    EXPECT_TRUE(!scenes.GetPolicy().handlesPause && scenes.GetPolicy().handlesClose);
    scenes.ResetPolicy();
    EXPECT_TRUE(scenes.GetPolicy() == ScenePolicy{});
  }

  // Salir queda pendiente hasta que el motor lo atiende.
  {
    SceneManager scenes;
    EXPECT_FALSE(scenes.QuitRequested());
    scenes.RequestQuit();
    scenes.RequestQuit(); // pedirlo dos veces es pedirlo una
    EXPECT_TRUE(scenes.QuitRequested());
    EXPECT_TRUE(scenes.ChangeScene("Anything")); // salir no bloquea otros cambios
  }

  return TestSupport::Result();
}
