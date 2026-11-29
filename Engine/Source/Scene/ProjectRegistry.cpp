#include "Scene/ProjectRegistry.h"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace GeneratedProjects {
  void AddScene(SceneFactory::Scenes &scenes, std::string_view name, std::unique_ptr<Scene> scene) {
    // ae-project ya rechaza nombres repetidos; esto protege de un registro editado a mano.
    if (!scenes.emplace(std::string(name), std::move(scene)).second) {
      throw std::logic_error("Duplicate scene name '" + std::string(name) + "' in the generated project registry");
    }
  }

  std::optional<CatalogReference> FindCatalog(std::string_view projectId) {
    const auto references = CatalogReferences();
    const auto found = std::ranges::find(references, projectId, &CatalogReference::projectId);
    if (found == references.end()) {
      return std::nullopt;
    }
    return *found;
  }
} // namespace GeneratedProjects
