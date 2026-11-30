#pragma once

#include <imgui.h>

#include <string>

// Controles pequeños que Dear ImGui no trae.
namespace AeEditor::Widgets {
  // Campo de texto sobre un string, true al cambiar.
  bool InputString(const char *label, std::string &value, ImGuiInputTextFlags flags = 0, const char *hint = nullptr);
  // Lo mismo en varias líneas, size cero usa cuatro.
  bool InputStringMultiline(const char *label, std::string &value, ImVec2 size = ImVec2(0.f, 0.f), ImGuiInputTextFlags flags = 0);
  // Texto de aviso o error ajustado al ancho.
  void Warning(const std::string &text);
  void Error(const std::string &text);
  void Hint(const std::string &text); // gris, para explicar un campo
} // namespace AeEditor::Widgets
