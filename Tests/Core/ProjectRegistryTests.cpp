#include "Scene/ProjectRegistry.h"
#include "TestSupport.h"

#include <array>
#include <stdexcept>
#include <string>

// Tabla de prueba en lugar de la que genera ae-project: dos proyectos con catálogo, ordenados por projectId.
namespace GeneratedProjects {
  std::span<const CatalogReference> CatalogReferences() {
    static constexpr std::array<CatalogReference, 2> TABLE = {{
        {"Atlas", "atlas", "1.0.0", "Characters/Atlas/1.0.0/catalog.json"},
        {"Brujula", "brujula", "2.1.0", "Characters/Brujula/2.1.0/catalog.json"},
    }};
    return TABLE;
  }
} // namespace GeneratedProjects

int main() {
  // Un nombre repetido en el registro falla en voz alta y no sustituye la escena registrada.
  SceneFactory::Scenes scenes;
  GeneratedProjects::AddScene(scenes, "Alfa", nullptr);
  std::string message;
  try {
    GeneratedProjects::AddScene(scenes, "Alfa", nullptr);
  } catch (const std::logic_error &error) {
    message = error.what();
  }
  EXPECT_TRUE(message.find("'Alfa'") != std::string::npos);
  EXPECT_TRUE(scenes.size() == 1);
  GeneratedProjects::AddScene(scenes, "Beta", nullptr);
  EXPECT_TRUE(scenes.size() == 2 && scenes.contains("Beta"));

  // Búsqueda exacta por projectId: sin fila, el proyecto no tiene catálogo y sigue funcionando.
  const auto atlas = GeneratedProjects::FindCatalog("Atlas");
  EXPECT_TRUE(atlas && atlas->catalogId == "atlas" && atlas->catalogVersion == "1.0.0");
  EXPECT_TRUE(atlas && atlas->manifest == "Characters/Atlas/1.0.0/catalog.json");
  EXPECT_FALSE(GeneratedProjects::FindCatalog("atlas").has_value()); // distingue mayúsculas, como las escenas
  EXPECT_FALSE(GeneratedProjects::FindCatalog("IslaDemo").has_value());
  EXPECT_TRUE(GeneratedProjects::CatalogReferences().size() == 2);
  return TestSupport::Result();
}
