#include "Editor/Strings.h"
#include "TestSupport.h"

#include <imgui.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace {
  // Descodifica UTF-8 ya validado por el compilador; devuelve false si el texto está cortado o mal formado.
  bool CodePoints(std::string_view text, std::vector<unsigned> &out) {
    for (std::size_t i = 0; i < text.size();) {
      const auto lead = static_cast<unsigned char>(text[i]);
      const std::size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 0;
      if (length == 0 || i + length > text.size()) {
        return false;
      }
      unsigned code = length == 1 ? lead : lead & (0xFFu >> (length + 1));
      for (std::size_t k = 1; k < length; ++k) {
        const auto next = static_cast<unsigned char>(text[i + k]);
        if ((next & 0xC0) != 0x80) {
          return false;
        }
        code = (code << 6) | (next & 0x3Fu);
      }
      out.push_back(code);
      i += length;
    }
    return true;
  }

  // Cuenta los caracteres del texto que la fuente no tiene y los nombra en la salida.
  int Missing(ImFont *font, const char *fontName, std::string_view text) {
    std::vector<unsigned> codes;
    if (!CodePoints(text, codes)) {
      std::fprintf(stderr, "texto UTF-8 mal formado: %.*s\n", static_cast<int>(text.size()), text.data());
      return 1;
    }
    int missing = 0;
    for (const unsigned code : codes) {
      if (code > 0xFF) {
        std::fprintf(stderr, "U+%04X fuera de Latin-1 en: %.*s\n", code, static_cast<int>(text.size()), text.data());
        ++missing; // regla de Strings.h: las fuentes del editor solo cargan Latin-1
      } else if (font->FindGlyphNoFallback(static_cast<ImWchar>(code)) == nullptr) {
        std::fprintf(stderr, "%s no tiene U+%04X, usado en: %.*s\n", fontName, code, static_cast<int>(text.size()), text.data());
        ++missing;
      }
    }
    return missing;
  }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // Las dos fuentes del editor (R26) se cargan como lo hace EditorApp y cubren todos los textos de su interfaz.
  {
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    const ImWchar *ranges = io.Fonts->GetGlyphRangesDefault();
    ImFont *title = io.Fonts->AddFontFromFileTTF(AE_TEST_TITLE_FONT_PATH, 16.f, nullptr, ranges);
    ImFont *content = io.Fonts->AddFontFromFileTTF(AE_TEST_CONTENT_FONT_PATH, 16.f, nullptr, ranges);
    EXPECT_TRUE(title != nullptr && content != nullptr);
    EXPECT_TRUE(io.Fonts->Build()); // el atlas se construye en memoria: no hace falta ventana ni OpenGL

    if (title != nullptr && content != nullptr) {
      // Lo que distingue al español: vocales con tilde, eñe, diéresis, signos de apertura y el punto medio de los títulos.
      const std::string_view spanish = "áéíóúüñÁÉÍÓÚÜÑ¿¡·";
      EXPECT_TRUE(Missing(title, "Relidux", spanish) == 0);
      EXPECT_TRUE(Missing(content, "Roboto Medium", spanish) == 0);

      int strings = 0;
      for (const char *text : AeEditor::Strings::ALL) {
        ++strings;
        EXPECT_TRUE(Missing(title, "Relidux", text) == 0);
        EXPECT_TRUE(Missing(content, "Roboto Medium", text) == 0);
      }
      EXPECT_TRUE(strings > 50); // la tabla de textos llegó entera a la prueba
    }
    ImGui::DestroyContext();
  }

  return TestSupport::Result();
}
