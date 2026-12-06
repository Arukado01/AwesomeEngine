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

  // 5. Por defecto la pausa y el cierre son del motor; la escena pide los suyos y el motor los devuelve al cambiar de escena.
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

  // 6. Salir se pide y queda pendiente hasta que el motor lo atiende; no cambia la escena.
  {
    SceneManager scenes;
    EXPECT_FALSE(scenes.QuitRequested());
    scenes.RequestQuit();
    scenes.RequestQuit(); // pedirlo dos veces es pedirlo una
    EXPECT_TRUE(scenes.QuitRequested());
    EXPECT_TRUE(scenes.ChangeScene("Anything")); // sin registro se acepta, como antes: salir no bloquea nada
  }

  return TestSupport::Result();
}
