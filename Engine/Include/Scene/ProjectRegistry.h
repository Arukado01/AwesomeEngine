#pragma once

#include "Scene/SceneFactory.h"

#include <memory>
#include <optional>
#include <span>
#include <string_view>

// Puente entre el motor y el registro que ae-project genera para cada ejecutable.
namespace GeneratedProjects {
  // Catálogo de personajes de un proyecto (se rellena desde la fase 5); sin catálogo no hay fila.
  struct CatalogReference {
    std::string_view projectId; // escena dueña del catálogo
    std::string_view catalogId; // identidad del catálogo, por ejemplo "plaguefront"
    std::string_view catalogVersion; // versión exacta del arte
    std::string_view manifest; // ruta relativa a Content/
  };

  // Las define el registro generado (Generated/ProjectRegistry.cpp) de cada ejecutable.
  void RegisterScenes(SceneFactory::Scenes &scenes, EngineContext &context); // registra cada escena una sola vez
  std::span<const CatalogReference> CatalogReferences(); // tabla inmutable ordenada por projectId

  // Las define el motor.
  void AddScene(SceneFactory::Scenes &scenes, std::string_view name, std::unique_ptr<Scene> scene); // lanza ante un nombre repetido
  std::optional<CatalogReference> FindCatalog(std::string_view projectId); // vacío: el proyecto no tiene catálogo
} // namespace GeneratedProjects
