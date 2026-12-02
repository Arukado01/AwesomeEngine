#include "Editor/Panels/BuildPanel.h"

#include "Editor/BuildRunner.h"
#include "Editor/EditorApp.h"
#include "Editor/Strings.h"
#include "Editor/UiProbe.h"
#include "Editor/Widgets.h"
#include "ProjectGenerator/Text.h"

#include <cstdarg>
#include <cstdio>
#include <string>

namespace AeEditor {
  namespace {
    std::string Printf(const char *format, ...) {
      char buffer[1024];
      va_list arguments;
      va_start(arguments, format);
      std::vsnprintf(buffer, sizeof(buffer), format, arguments);
      va_end(arguments);
      return buffer;
    }

    const char *ActionText(BuildAction action) {
      switch (action) {
      case BuildAction::Configure:
        return Strings::BUILD_ACTION_CONFIGURE;
      case BuildAction::Build:
        return Strings::BUILD_ACTION_BUILD;
      case BuildAction::Test:
        return Strings::BUILD_ACTION_TEST;
      case BuildAction::Editor:
        return Strings::BUILD_ACTION_EDITOR;
      case BuildAction::Play:
        break;
      }
      return Strings::BUILD_PLAY_SEPARATE;
    }
  } // namespace

  // La causa con lo que falta o la carpeta ocupada; también la usa la ventana del gestor (4C.7).
  std::string BuildRefusalText(const BuildRunner &runner) {
    switch (runner.Refusal()) {
    case BuildRefusal::None:
      return {};
    case BuildRefusal::Busy:
      return Strings::BUILD_BUSY;
    case BuildRefusal::Locked:
      return Printf(Strings::BUILD_LOCKED, runner.Detail().c_str());
    case BuildRefusal::MissingTools:
      return Printf(Strings::BUILD_MISSING_TOOLS, runner.Detail().c_str());
    case BuildRefusal::NothingToPlay:
      return Printf(Strings::BUILD_NOTHING_TO_PLAY, runner.Detail().c_str());
    case BuildRefusal::CannotStart:
      return Strings::BUILD_CANNOT_START;
    }
    return {};
  }

  const PanelInfo &BuildPanel::Info() const {
    static const PanelInfo info{"build", Strings::PANEL_BUILD, DockSlot::Bottom, GAME_WORKSPACES, ImVec2(320.f, 160.f), true};
    return info;
  }

  void BuildPanel::Draw(PanelContext &context) {
    if (!app_.View().IsOpen()) {
      Widgets::Hint(Strings::ROOT_NONE);
      return;
    }
    BuildRunner &runner = app_.Build();
    const std::string configuration = app_.BuildConfiguration();
    ImGui::BeginDisabled(runner.Busy());
    if (ImGui::Button(Strings::BUILD_CONFIGURE)) {
      (void)app_.StartBuild(BuildAction::Configure, configuration);
    }
    context.probe.MarkLastItem("build.configure");
    ImGui::SameLine();
    if (ImGui::Button(Strings::BUILD_COMPILE)) {
      (void)app_.StartBuild(BuildAction::Build, configuration);
    }
    context.probe.MarkLastItem("build.build");
    ImGui::SameLine();
    if (ImGui::Button(Strings::BUILD_TEST)) {
      (void)app_.StartBuild(BuildAction::Test, configuration);
    }
    context.probe.MarkLastItem("build.test");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.f * context.scale);
    int selected = configuration == "Release" ? 1 : 0;
    if (ImGui::Combo("##configuration", &selected, "Debug\0Release\0")) {
      app_.SetBuildConfiguration(selected == 0 ? "Debug" : "Release"); // también para el menú y el gestor
    }
    context.probe.MarkLastItem("build.configuration");
    ImGui::EndDisabled();
    ImGui::SameLine();
    // Cancelar sigue activo durante la compilación: termina el árbol de procesos entero.
    ImGui::BeginDisabled(!runner.Busy());
    if (ImGui::Button(Strings::BUILD_CANCEL)) {
      runner.Cancel();
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("build.cancel");
    ImGui::SameLine();
    ImGui::BeginDisabled(!runner.CanPlay());
    if (ImGui::Button(Strings::BUILD_PLAY_SEPARATE)) {
      (void)app_.StartBuild(BuildAction::Play, configuration);
    }
    ImGui::EndDisabled();
    context.probe.MarkLastItem("build.play");
    if (runner.GameRunning()) {
      ImGui::SameLine();
      if (ImGui::Button(Strings::BUILD_STOP_GAME)) {
        runner.StopGame();
      }
      context.probe.MarkLastItem("build.stop_game");
    }

    // Estado: lo que falta en PATH, por qué no empezó, en curso con su avance, o cómo terminó.
    if (!app_.MissingToolsAtStart().empty()) {
      std::string tools;
      for (const std::string &tool : app_.MissingToolsAtStart()) {
        tools += (tools.empty() ? "" : ", ") + tool;
      }
      Widgets::Warning(Printf(Strings::BUILD_MISSING_TOOLS, tools.c_str()));
    }
    if (runner.Refusal() != BuildRefusal::None) {
      Widgets::Error(BuildRefusalText(runner));
    }
    context.probe.MarkLastItem("build.status");
    switch (runner.State()) {
    case BuildState::Idle:
      Widgets::Hint(Strings::BUILD_IDLE);
      break;
    case BuildState::Running:
      ImGui::TextUnformatted(Printf(Strings::BUILD_RUNNING, ActionText(runner.Action())).c_str());
      if (const auto &progress = runner.Progress(); progress && progress->second > 0) {
        ImGui::SameLine();
        ImGui::ProgressBar(static_cast<float>(progress->first) / static_cast<float>(progress->second), ImVec2(200.f * context.scale, 0.f),
                           (std::to_string(progress->first) + " / " + std::to_string(progress->second)).c_str());
      }
      break;
    case BuildState::Succeeded:
      Widgets::Hint(Printf(Strings::BUILD_SUCCEEDED, ActionText(runner.Action())));
      break;
    case BuildState::Failed:
      Widgets::Error(Printf(Strings::BUILD_FAILED, ActionText(runner.Action()), runner.ExitCode()));
      break;
    case BuildState::Cancelled:
      Widgets::Warning(Printf(Strings::BUILD_CANCELLED, ActionText(runner.Action())));
      break;
    }
    if (runner.GameRunning()) {
      Widgets::Hint(Strings::BUILD_GAME_RUNNING);
    }

    // Errores y avisos: un clic abre el archivo en su línea, en el editor de código configurado.
    const std::vector<BuildDiagnostic> &diagnostics = runner.Diagnostics();
    if (!diagnostics.empty()) {
      ImGui::SeparatorText(Printf(Strings::BUILD_DIAGNOSTICS, static_cast<int>(diagnostics.size())).c_str());
      for (std::size_t index = 0; index < diagnostics.size() && index < 50; ++index) {
        const BuildDiagnostic &diagnostic = diagnostics[index];
        std::string message = diagnostic.message;
        for (std::size_t at = message.find("##"); at != std::string::npos; at = message.find("##", at + 2)) {
          message.insert(at + 1, " "); // «##» cortaría la etiqueta: para Dear ImGui es el separador del identificador
        }
        const std::string label = AeProject::Text::PathToUtf8(diagnostic.file.filename()) + ":" + std::to_string(diagnostic.line) + "  " + message +
                                  "##diagnostic" + std::to_string(index);
        ImGui::PushStyleColor(ImGuiCol_Text, diagnostic.error ? ImVec4(1.f, 0.45f, 0.4f, 1.f) : ImVec4(1.f, 0.8f, 0.35f, 1.f));
        if (ImGui::Selectable(label.c_str())) {
          (void)app_.OpenInCodeEditor(diagnostic.file, diagnostic.line);
        }
        ImGui::PopStyleColor();
        context.probe.MarkLastItem("build.diagnostic." + std::to_string(index));
      }
    }

    // La salida, tal cual llega; con líneas nuevas baja sola al final, salvo si se subió a leer algo anterior.
    ImGui::SeparatorText(Strings::BUILD_OUTPUT);
    ImGui::BeginChild("##output", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    const std::vector<std::string> &output = runner.Output();
    // Una barra horizontal nueva cambia el final sin que nadie suba: solo cuenta que la posición baje lejos del final.
    const float scroll = ImGui::GetScrollY();
    if (output.size() < shownLines_ || scroll >= ImGui::GetScrollMaxY() - 1.f) {
      follow_ = true; // otra orden empieza de cero, o se volvió al final
    } else if (scroll < lastScroll_ - 0.5f) {
      follow_ = false;
    }
    lastScroll_ = scroll;
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(output.size()));
    while (clipper.Step()) {
      for (int line = clipper.DisplayStart; line < clipper.DisplayEnd; ++line) {
        ImGui::TextUnformatted(output[static_cast<std::size_t>(line)].c_str());
      }
    }
    if (output.size() != shownLines_ && follow_) {
      ImGui::SetScrollHereY(1.f);
    }
    shownLines_ = output.size();
    ImGui::EndChild();
    context.probe.MarkLastItem("build.output");
  }
} // namespace AeEditor
