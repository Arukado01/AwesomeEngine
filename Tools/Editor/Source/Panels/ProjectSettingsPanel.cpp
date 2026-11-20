#include "Editor/Panels/ProjectSettingsPanel.h"

#include "Core/EngineConfig.h"
#include "Editor/EditorApp.h"
#include "Editor/Storage.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace AeEditor {
  namespace {
    constexpr ImGuiInputTextFlags NUMBER_FLAGS = ImGuiInputTextFlags_AutoSelectAll; // un clic selecciona el número: lo escrito lo sustituye

    std::string Printf(const char *format, const std::string &value) {
      const int size = std::snprintf(nullptr, 0, format, value.c_str());
      std::string text(static_cast<std::size_t>(std::max(size, 0)), '\0');
      if (size > 0) {
        std::snprintf(text.data(), text.size() + 1, format, value.c_str());
      }
      return text;
    }
  } // namespace

  const PanelInfo &ProjectSettingsPanel::Info() const {
    // Se abre desde Proyecto → Ajustes del proyecto, en cualquier espacio de trabajo, y solo con una raíz abierta.
    static const PanelInfo info{PROJECT_SETTINGS_PANEL, Strings::PROJECT_SETTINGS, DockSlot::Right, NO_WORKSPACE, ImVec2(340.f, 260.f), true};
    return info;
  }

  void ProjectSettingsPanel::Reload() {
    (void)draft_.Load(root_); // si falla, el panel dice por qué con draft_.Problem()
    changedOutside_ = false;
    message_.clear();
  }

  void ProjectSettingsPanel::Draw(PanelContext &context) {
    ProjectView &view = app_.View();
    if (!view.IsOpen()) {
      Widgets::Hint(Strings::ROOT_NONE);
      return;
    }
    if (root_ != view.Root()) {
      root_ = view.Root();
      revision_ = view.Revision();
      Reload();
    } else if (revision_ != view.Revision()) {
      // La vista vio cambiar algún archivo de la raíz: si fue este y no hay nada sin guardar, se vuelve a leer.
      revision_ = view.Revision();
      const Storage::ReadResult current = Storage::Read(draft_.File());
      if (current.status != Storage::ReadStatus::Ok || current.bytes != draft_.Bytes()) {
        if (draft_.Dirty()) {
          changedOutside_ = true;
        } else {
          Reload();
        }
      }
    }

    ImGui::TextDisabled("%s", CONFIG_FILE);
    if (!draft_.Loaded()) {
      Widgets::Error(Printf(Strings::SETTINGS_CANNOT_READ, draft_.Problem()));
      context.probe.MarkLastItem("settings.problem");
      if (ImGui::Button(Strings::SETTINGS_OPEN_FILE)) {
        (void)app_.OpenInCodeEditor(draft_.File());
      }
      ImGui::SameLine();
      if (ImGui::Button(Strings::SETTINGS_RELOAD)) {
        Reload();
      }
      return;
    }

    // Cada campo con el valor que usaría el motor si en el archivo falta o no vale: el de su constructor.
    static const EngineConfig defaults = EngineConfig::Parse("{}");
    const float column = ImGui::GetFontSize() * 13.f;
    const auto label = [column](const char *text) {
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(text);
      ImGui::SameLine(column);
      ImGui::SetNextItemWidth(-1.f);
    };

    std::string title = draft_.Text("windowTitle", defaults.windowTitle);
    label(Strings::SETTINGS_WINDOW_TITLE);
    if (Widgets::InputString("##windowTitle", title)) {
      draft_.SetText("windowTitle", title);
    }
    context.probe.MarkLastItem("settings.windowTitle");

    const std::vector<double> size = draft_.Numbers("windowSize", {defaults.windowSize.x, defaults.windowSize.y});
    int sizeValues[2] = {static_cast<int>(size[0]), static_cast<int>(size[1])};
    label(Strings::SETTINGS_WINDOW_SIZE);
    if (ImGui::InputInt2("##windowSize", sizeValues, NUMBER_FLAGS)) {
      draft_.SetNumbers("windowSize", {static_cast<double>(sizeValues[0]), static_cast<double>(sizeValues[1])});
    }
    context.probe.MarkLastItem("settings.windowSize");

    int limit = static_cast<int>(draft_.Number("frameRateLimit", defaults.frameRateLimit));
    label(Strings::SETTINGS_FRAME_LIMIT);
    if (ImGui::InputInt("##frameRateLimit", &limit, 0, 0, NUMBER_FLAGS)) {
      draft_.SetNumber("frameRateLimit", limit);
    }
    context.probe.MarkLastItem("settings.frameRateLimit");

    bool quiet = draft_.Flag("disableSfmlLogs", defaults.disableSfmlLogs);
    label(Strings::SETTINGS_SFML_LOGS);
    if (ImGui::Checkbox("##disableSfmlLogs", &quiet)) {
      draft_.SetFlag("disableSfmlLogs", quiet);
    }
    context.probe.MarkLastItem("settings.disableSfmlLogs");

    // Los números se escriben tal cual, sin límites en el control: un valor fuera de rango se ve abajo con su causa.
    const auto number = [&](const char *key, const char *text, double fallback) {
      double value = draft_.Number(key, fallback);
      label(text);
      if (ImGui::InputDouble((std::string("##") + key).c_str(), &value, 0.0, 0.0, "%g", NUMBER_FLAGS)) {
        draft_.SetNumber(key, value);
      }
      context.probe.MarkLastItem(std::string("settings.") + key);
    };
    number("maximumDeltaTime", Strings::SETTINGS_MAX_DELTA, defaults.maximumDeltaTime.asSeconds());
    number("globalVolume", Strings::SETTINGS_VOLUME, defaults.globalVolume);

    const sf::Color background = defaults.backgroundColor;
    const std::vector<double> color = draft_.Numbers("backgroundColor", {static_cast<double>(background.r), static_cast<double>(background.g),
                                                                          static_cast<double>(background.b)});
    float rgb[3] = {static_cast<float>(color[0] / 255.0), static_cast<float>(color[1] / 255.0), static_cast<float>(color[2] / 255.0)};
    label(Strings::SETTINGS_BACKGROUND);
    if (ImGui::ColorEdit3("##backgroundColor", rgb, ImGuiColorEditFlags_Uint8 | ImGuiColorEditFlags_DisplayRGB)) {
      draft_.SetNumbers("backgroundColor", {std::round(rgb[0] * 255.0), std::round(rgb[1] * 255.0), std::round(rgb[2] * 255.0)});
    }
    context.probe.MarkLastItem("settings.backgroundColor");

    number("cursorSize", Strings::SETTINGS_CURSOR_SIZE, defaults.cursorSize);
    number("cursorSpeed", Strings::SETTINGS_CURSOR_SPEED, defaults.cursorSpeed);
    number("joystickDeadzone", Strings::SETTINGS_DEADZONE, defaults.joystickDeadzone);

    // Los diagnósticos del motor sobre el borrador, con archivo, campo y causa. Los nuevos impiden guardar.
    const std::vector<std::string> fresh = draft_.NewIssues();
    if (!draft_.Issues().empty()) {
      ImGui::SeparatorText(Strings::SETTINGS_ISSUES);
      for (const std::string &issue : draft_.Issues()) {
        (std::ranges::find(fresh, issue) != fresh.end() ? Widgets::Error : Widgets::Warning)(issue);
        context.probe.MarkLastItem("settings.issue." + issue);
      }
    }

    ImGui::Separator();
    ImGui::BeginDisabled(!draft_.Dirty() || !fresh.empty());
    if (ImGui::Button(Strings::SETTINGS_SAVE)) {
      std::string error;
      switch (draft_.Save(error)) {
      case ConfigSave::Saved:
        message_ = Strings::SETTINGS_SAVED;
        messageIsError_ = false;
        view.RequestRefresh(); // el Explorador y la vista ven el archivo nuevo en el siguiente frame
        break;
      case ConfigSave::ChangedOutside:
        changedOutside_ = true;
        message_.clear();
        break;
      case ConfigSave::Failed:
        message_ = error;
        messageIsError_ = true;
        break;
      case ConfigSave::Invalid:
      case ConfigSave::Unchanged:
        break;
      }
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("settings.save");
    ImGui::SameLine();
    if (ImGui::Button(Strings::SETTINGS_RELOAD)) {
      Reload();
    }
    context.probe.MarkLastItem("settings.reload");
    ImGui::SameLine();
    if (ImGui::Button(Strings::SETTINGS_OPEN_FILE)) {
      (void)app_.OpenInCodeEditor(draft_.File());
    }
    if (!fresh.empty()) {
      Widgets::Hint(Strings::SETTINGS_FIX_TO_SAVE);
    }
    if (changedOutside_) {
      Widgets::Warning(Strings::SETTINGS_CHANGED_OUTSIDE);
      context.probe.MarkLastItem("settings.changed_outside");
    }
    if (!message_.empty()) {
      (messageIsError_ ? Widgets::Error : Widgets::Hint)(message_);
      context.probe.MarkLastItem(messageIsError_ ? "settings.failed" : "settings.saved");
    }
    Widgets::Hint(Strings::SETTINGS_HELP);

    // En el editor de una raíz, lo que leyó su motor al arrancar desde la copia de la carpeta de compilación.
    if (app_.HostsGame() && ImGui::CollapsingHeader(Strings::SETTINGS_RUNNING)) {
      if (gConfig.issues.empty()) {
        Widgets::Hint(Strings::SETTINGS_RUNNING_OK);
      }
      for (const std::string &issue : gConfig.issues) {
        Widgets::Warning(issue);
      }
    }
  }
} // namespace AeEditor
