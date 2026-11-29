#include "Core/EngineConfig.h"

// Sustituye al registro que genera ae-project: una entrada fija muestra dónde y cuándo se añaden los proyectos.
namespace GeneratedProjects {
  void AppendMenuEntries(std::vector<GameEntry> &games) {
    games.push_back({"Generated", "Generated title", "Generated controls"});
  }
} // namespace GeneratedProjects
