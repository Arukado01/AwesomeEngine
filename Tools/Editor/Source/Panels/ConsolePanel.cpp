#include "Editor/Panels/ConsolePanel.h"

#include "Editor/Strings.h"
#include "Editor/UiProbe.h"

#include <misc/cpp/imgui_stdlib.h>

#include <array>
#include <cstdio>
#include <vector>

namespace AeEditor {
  namespace {
    // Opciones del desplegable de nivel, de más a menos mensajes.
    constexpr std::array<LogLevel, 4> LEVELS = {LogLevel::Debug, LogLevel::Info, LogLevel::Warning, LogLevel::Error};
    constexpr std::array<const char *, 4> LEVEL_NAMES = {Strings::CONSOLE_LEVEL_ALL, Strings::CONSOLE_LEVEL_INFO, Strings::CONSOLE_LEVEL_WARNING,
                                                         Strings::CONSOLE_LEVEL_ERROR};

    ImVec4 LevelColor(LogLevel level) {
      switch (level) {
      case LogLevel::Warning:
        return ImVec4(0.95f, 0.78f, 0.35f, 1.f);
      case LogLevel::Error:
        return ImVec4(0.96f, 0.45f, 0.42f, 1.f);
      case LogLevel::Debug:
        return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
      case LogLevel::Info:
        break;
      }
      return ImGui::GetStyleColorVec4(ImGuiCol_Text);
    }
  } // namespace

  ConsolePanel::ConsolePanel(ConsoleLog &log) : log_(log) {}

  const PanelInfo &ConsolePanel::Info() const {
    static const PanelInfo info{"console", Strings::PANEL_CONSOLE, DockSlot::Bottom, EVERY_WORKSPACE, ImVec2(320.f, 140.f)};
    return info;
  }

  void ConsolePanel::Draw(PanelContext &context) {
    ImGui::SetNextItemWidth(130.f * context.scale);
    if (ImGui::Combo("##level", &level_, LEVEL_NAMES.data(), static_cast<int>(LEVEL_NAMES.size()))) {
      filter_.minimum = LEVELS[static_cast<std::size_t>(level_)];
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(220.f * context.scale);
    ImGui::InputTextWithHint("##filter", Strings::CONSOLE_FILTER_HINT, &filter_.text);
    context.probe.MarkLastItem("console.filter");
    ImGui::SameLine();
    if (ImGui::Button(Strings::CONSOLE_CLEAR)) {
      log_.Clear();
    }
    context.probe.MarkLastItem("console.clear");
    ImGui::SameLine();
    const bool copy = ImGui::Button(Strings::CONSOLE_COPY);
    ImGui::SameLine();
    ImGui::Checkbox(Strings::CONSOLE_FOLLOW, &follow_);

    const std::vector<LogEntry> entries = log_.Filtered(filter_);
    ImGui::SameLine();
    ImGui::TextDisabled(Strings::CONSOLE_COUNT, static_cast<int>(entries.size()), static_cast<int>(log_.Size()));
    if (copy) {
      std::string text;
      for (const LogEntry &entry : entries) {
        text += FormatLine(entry) + "\n";
      }
      ImGui::SetClipboardText(text.c_str());
    }

    ImGui::Separator();
    if (ImGui::BeginChild("##lines", ImVec2(0.f, 0.f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar)) {
      // Solo se dibujan las líneas a la vista: la consola guarda miles.
      ImGuiListClipper clipper;
      clipper.Begin(static_cast<int>(entries.size()));
      while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
          const LogEntry &entry = entries[static_cast<std::size_t>(row)];
          ImGui::PushStyleColor(ImGuiCol_Text, LevelColor(entry.level));
          ImGui::TextUnformatted(FormatLine(entry).c_str());
          ImGui::PopStyleColor();
        }
      }
      const std::uint64_t last = log_.LastSequence();
      if (follow_ && last != seen_) {
        ImGui::SetScrollHereY(1.f); // llegó un mensaje: la lista baja hasta él
      }
      seen_ = last;
    }
    ImGui::EndChild();
  }
} // namespace AeEditor
