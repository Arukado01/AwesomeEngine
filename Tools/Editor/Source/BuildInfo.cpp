#include "Editor/BuildInfo.h"

#include <SFML/Config.hpp>
#include <TGUI/Config.hpp>
#include <imgui.h>
#include <magic_enum/magic_enum.hpp>
#include <nlohmann/json.hpp>
#include <spdlog/version.h>

#include <format>

// Los pone el CMake del editor solo en esta unidad: cambiar de commit no recompila nada más.
#ifndef AE_ENGINE_COMMIT
#define AE_ENGINE_COMMIT "unknown"
#endif
#ifndef AE_BUILD_CONFIGURATION
#define AE_BUILD_CONFIGURATION ""
#endif

namespace AeEditor::BuildInfo {
  const char *EngineCommit() { return AE_ENGINE_COMMIT; }

  const char *Configuration() { return AE_BUILD_CONFIGURATION; }

  std::vector<std::string> Libraries() {
    return {
        std::format("SFML {}.{}.{}", SFML_VERSION_MAJOR, SFML_VERSION_MINOR, SFML_VERSION_PATCH),
        std::format("TGUI {}.{}.{}", TGUI_VERSION_MAJOR, TGUI_VERSION_MINOR, TGUI_VERSION_PATCH),
        std::format("Dear ImGui {} (docking) + ImGui-SFML", IMGUI_VERSION),
        std::format("nlohmann/json {}.{}.{}", NLOHMANN_JSON_VERSION_MAJOR, NLOHMANN_JSON_VERSION_MINOR, NLOHMANN_JSON_VERSION_PATCH),
        std::format("spdlog {}.{}.{}", SPDLOG_VER_MAJOR, SPDLOG_VER_MINOR, SPDLOG_VER_PATCH),
        std::format("magic_enum {}.{}.{}", MAGIC_ENUM_VERSION_MAJOR, MAGIC_ENUM_VERSION_MINOR, MAGIC_ENUM_VERSION_PATCH),
    };
  }
} // namespace AeEditor::BuildInfo
