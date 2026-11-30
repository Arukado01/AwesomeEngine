#pragma once

#include <imgui.h>

#include <string>

// Controles pequeños que Dear ImGui no trae de serie y que usan varios paneles.
namespace AeEditor::Widgets {
  // Campo de texto sobre un std::string, que crece con lo escrito. Devuelve true cuando cambia.
  bool InputString(const char *label, std::string &value, ImGuiInputTextFlags flags = 0, const char *hint = nullptr);
  // Lo mismo en varias líneas; size a cero usa el ancho disponible y cuatro líneas.
  bool InputStringMultiline(const char *label, std::string &value, ImVec2 size = ImVec2(0.f, 0.f), ImGuiInputTextFlags flags = 0);
  // Texto con el color de un aviso o de un error, que se corta al ancho disponible.
  void Warning(const std::string &text);
  void Error(const std::string &text);
  void Hint(const std::string &text); // gris, para explicar un campo
} // namespace AeEditor::Widgets
