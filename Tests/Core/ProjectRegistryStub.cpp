#include "Core/EngineConfig.h"

// Registro falso con una entrada fija.
namespace GeneratedProjects {
  void AppendMenuEntries(std::vector<GameEntry> &games) {
    games.push_back({"Generated", "Generated title", "Generated controls"});
  }
} // namespace GeneratedProjects
