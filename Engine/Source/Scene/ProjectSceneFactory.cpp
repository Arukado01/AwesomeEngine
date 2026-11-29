#include "Scene/Menu/Menu.h"
#include "Scene/ProjectRegistry.h"
#include "Scene/SceneFactory.h"

// Fábrica de escenas de los proyectos externos.
namespace SceneFactory {
  Scenes CreateScenes(EngineContext &context) {
    Scenes scenes;
    scenes.emplace("Menu", std::make_unique<Menu::Game>(context));
    GeneratedProjects::RegisterScenes(scenes, context);
    return scenes;
  }
} // namespace SceneFactory
