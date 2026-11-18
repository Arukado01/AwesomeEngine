// Paneles fuera de la ventana principal y sus monitores (ED-13, 4E.4), sin ventana: los monitores se describen a mano.
#include "Editor/MonitorLayout.h"
#include "TestSupport.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
  using AeEditor::AnchorPanels;
  using AeEditor::MonitorArea;
  using AeEditor::PanelAnchor;
  using AeEditor::PanelPlacement;
  using AeEditor::PlacePanels;
  using AeEditor::ScreenRect;

  constexpr const char *CONSOLE = "[Window][###console]";
  constexpr const char *GROUP = "DockNode 0x0000000A";

  // Lo que escribiría Dear ImGui: paneles acoplados en la principal, y la Consola suelta y un grupo de dos en el segundo monitor.
  // El Catálogo flota dentro de la principal, sin ventana propia.
  const std::string SETTINGS = "[Window][###explorer]\n"
                               "Pos=0,50\n"
                               "Size=285,423\n"
                               "Collapsed=0\n"
                               "DockId=0x00000003,0\n"
                               "\n"
                               "[Window][###console]\n"
                               "ViewportPos=4000,200\n"
                               "ViewportId=0x7C2B1D0E\n"
                               "Size=600,300\n"
                               "Collapsed=0\n"
                               "\n"
                               "[Window][###details]\n"
                               "ViewportPos=4100,700\n"
                               "ViewportId=0x5E3A2B1C\n"
                               "Pos=0,20\n"
                               "Size=400,380\n"
                               "Collapsed=0\n"
                               "DockId=0x0000000B,0\n"
                               "\n"
                               "[Window][###content]\n"
                               "ViewportPos=4100,700\n"
                               "ViewportId=0x5E3A2B1C\n"
                               "Pos=400,20\n"
                               "Size=400,380\n"
                               "Collapsed=0\n"
                               "DockId=0x0000000C,0\n"
                               "\n"
                               "[Window][###catalog]\n"
                               "Pos=100,100\n"
                               "Size=300,200\n"
                               "Collapsed=0\n"
                               "\n"
                               "[Docking][Data]\n"
                               "DockSpace       ID=0xB9AC0DFB Window=0x9185693A Pos=400,287 Size=1280,648 Split=Y\n"
                               "  DockNode      ID=0x00000003 Parent=0xB9AC0DFB SizeRef=285,465 Selected=0x24538D63\n"
                               "  DockNode      ID=0x00000005 Parent=0xB9AC0DFB SizeRef=993,465 CentralNode=1\n"
                               "DockNode        ID=0x0000000A Pos=4100,700 Size=800,400 Split=X\n"
                               "  DockNode      ID=0x0000000B Parent=0x0000000A SizeRef=400,400 Selected=0x80667CCA\n"
                               "  DockNode      ID=0x0000000C Parent=0x0000000A SizeRef=400,400 Selected=0xEB1491F9\n"
                               "\n";

  const std::vector<MonitorArea> TWO = {{"\\\\.\\DISPLAY1", {0, 0, 3440, 1400}}, {"\\\\.\\DISPLAY2", {3440, 0, 1920, 1040}}};
  const std::vector<MonitorArea> ONE = {{"\\\\.\\DISPLAY1", {0, 0, 3440, 1400}}};
  const ScreenRect MAIN{200, 150, 1600, 900};

  // Las líneas de una sección, hasta la línea en blanco.
  std::vector<std::string> Section(std::string_view text, std::string_view header) {
    std::vector<std::string> lines;
    const std::size_t start = text.find(std::string(header) + "\n");
    if (start == std::string_view::npos) {
      return lines;
    }
    for (std::size_t at = start + header.size() + 1; at < text.size();) {
      const std::size_t end = std::min(text.find('\n', at), text.size());
      if (end == at) {
        break;
      }
      lines.emplace_back(text.substr(at, end - at));
      at = end + 1;
    }
    return lines;
  }

  // El valor «x,y» de un campo dentro de unas líneas o de una línea de nodo.
  std::optional<std::pair<int, int>> Field(std::string_view text, std::string_view field) {
    const std::size_t at = text.find(field);
    if (at == std::string_view::npos || (at > 0 && text[at - 1] != ' ' && text[at - 1] != '\n')) {
      return std::nullopt;
    }
    std::string_view rest = text.substr(at + field.size());
    rest = rest.substr(0, rest.find_first_of(" \n"));
    const std::size_t comma = rest.find(',');
    int a = 0, b = 0;
    if (comma == std::string_view::npos || std::from_chars(rest.data(), rest.data() + comma, a).ec != std::errc() ||
        std::from_chars(rest.data() + comma + 1, rest.data() + rest.size(), b).ec != std::errc()) {
      return std::nullopt;
    }
    return std::pair{a, b};
  }

  std::optional<std::pair<int, int>> WindowField(std::string_view text, std::string_view header, std::string_view field) {
    for (const std::string &line : Section(text, header)) {
      if (line.starts_with(field)) {
        return Field(line, field);
      }
    }
    return std::nullopt;
  }

  bool HasLine(std::string_view text, std::string_view header, std::string_view prefix) {
    const std::vector<std::string> lines = Section(text, header);
    return std::ranges::any_of(lines, [prefix](const std::string &line) { return line.starts_with(prefix); });
  }

  std::string NodeLine(std::string_view text, std::string_view id) {
    const std::size_t at = text.find(id);
    if (at == std::string_view::npos) {
      return {};
    }
    const std::size_t start = text.rfind('\n', at) + 1;
    return std::string(text.substr(start, text.find('\n', at) - start));
  }

  bool Contains(const std::vector<std::string> &list, std::string_view item) { return std::ranges::find(list, item) != list.end(); }
} // namespace

int main() {
  if (std::getenv("AE_TEST_FORCE_FAIL")) {
    EXPECT_TRUE(false);
  }

  // 1. Al guardar se anota el monitor de la Consola suelta y del grupo, no de los paneles de la principal.
  const std::vector<PanelAnchor> anchors = AnchorPanels(SETTINGS, TWO);
  EXPECT_TRUE(anchors.size() == 2);
  EXPECT_TRUE(std::ranges::count(anchors, PanelAnchor{CONSOLE, "\\\\.\\DISPLAY2", 560, 200}) == 1);
  EXPECT_TRUE(std::ranges::count(anchors, PanelAnchor{GROUP, "\\\\.\\DISPLAY2", 660, 700}) == 1);
  EXPECT_TRUE(AnchorPanels(SETTINGS, {}).empty()); // sin monitores no se sabe dónde estaba
  EXPECT_TRUE(AnchorPanels("[Window][###explorer]\nPos=0,50\nSize=285,423\n\n", TWO).empty());

  // 2. Con los mismos monitores no cambia nada: el texto vuelve tal cual.
  {
    const PanelPlacement same = PlacePanels(SETTINGS, anchors, TWO, MAIN);
    EXPECT_TRUE(same.imgui == SETTINGS && same.moved.empty() && same.returned.empty());
  }

  // 3. El segundo monitor pasó a la izquierda del principal: los paneles lo siguen, al mismo punto de su área de trabajo.
  {
    const std::vector<MonitorArea> left = {{"\\\\.\\DISPLAY1", {0, 0, 3440, 1400}}, {"\\\\.\\DISPLAY2", {-1920, 0, 1920, 1040}}};
    const PanelPlacement moved = PlacePanels(SETTINGS, anchors, left, MAIN);
    EXPECT_TRUE(moved.moved.size() == 2 && Contains(moved.moved, CONSOLE) && Contains(moved.moved, GROUP) && moved.returned.empty());
    EXPECT_TRUE(WindowField(moved.imgui, CONSOLE, "ViewportPos=") == std::pair(-1360, 200));
    EXPECT_TRUE(Field(NodeLine(moved.imgui, "ID=0x0000000A"), "Pos=") == std::pair(-1260, 700));
    EXPECT_TRUE(Field(NodeLine(moved.imgui, "ID=0x0000000A"), "Size=") == std::pair(800, 400));
    // Las ventanas del grupo apuntan a la nueva esquina; su posición dentro del grupo no cambia.
    EXPECT_TRUE(WindowField(moved.imgui, "[Window][###details]", "ViewportPos=") == std::pair(-1260, 700));
    EXPECT_TRUE(WindowField(moved.imgui, "[Window][###content]", "Pos=") == std::pair(400, 20));
    // Lo demás no se toca: la principal, su área de acoplamiento y el Catálogo.
    EXPECT_TRUE(NodeLine(moved.imgui, "ID=0xB9AC0DFB") == NodeLine(SETTINGS, "ID=0xB9AC0DFB"));
    EXPECT_TRUE(Section(moved.imgui, "[Window][###catalog]") == Section(SETTINGS, "[Window][###catalog]"));
    EXPECT_TRUE(Section(moved.imgui, "[Window][###explorer]") == Section(SETTINGS, "[Window][###explorer]"));
  }

  // 4. El segundo monitor es más bajo: el grupo sube lo justo para que su franja superior se pueda agarrar.
  {
    const std::vector<MonitorArea> small = {{"\\\\.\\DISPLAY1", {0, 0, 3440, 1400}}, {"\\\\.\\DISPLAY2", {3440, 0, 1280, 600}}};
    const PanelPlacement fitted = PlacePanels(SETTINGS, anchors, small, MAIN);
    EXPECT_TRUE(fitted.moved.size() == 1 && fitted.moved[0] == GROUP); // la Consola se sigue agarrando donde estaba
    EXPECT_TRUE(Field(NodeLine(fitted.imgui, "ID=0x0000000A"), "Pos=") == std::pair(4100, 576));
    // Más estrecho: el grupo entra hasta que de él se vea al menos una franja de 48 píxeles.
    const std::vector<MonitorArea> narrow = {{"\\\\.\\DISPLAY1", {0, 0, 3440, 1400}}, {"\\\\.\\DISPLAY2", {3440, 0, 600, 1040}}};
    const PanelPlacement inside = PlacePanels(SETTINGS, anchors, narrow, MAIN);
    EXPECT_TRUE(Field(NodeLine(inside.imgui, "ID=0x0000000A"), "Pos=") == std::pair(3992, 700));
    EXPECT_TRUE(WindowField(inside.imgui, CONSOLE, "ViewportPos=") == std::pair(3992, 200));
  }

  // 5. Sin el segundo monitor: los dos pasan a la ventana principal, uno algo más abajo que el otro, sin ventana propia.
  {
    const PanelPlacement back = PlacePanels(SETTINGS, anchors, ONE, MAIN);
    EXPECT_TRUE(back.returned.size() == 2 && back.moved.empty());
    EXPECT_TRUE(back.returned[0] == GROUP && back.returned[1] == CONSOLE); // en el orden del texto: primero los grupos
    EXPECT_TRUE(Field(NodeLine(back.imgui, "ID=0x0000000A"), "Pos=") == std::pair(240, 190));
    EXPECT_TRUE(Field(NodeLine(back.imgui, "ID=0x0000000A"), "Size=") == std::pair(800, 400));
    EXPECT_FALSE(HasLine(back.imgui, "[Window][###details]", "ViewportPos=") || HasLine(back.imgui, "[Window][###details]", "ViewportId="));
    EXPECT_FALSE(HasLine(back.imgui, "[Window][###content]", "ViewportPos=") || HasLine(back.imgui, "[Window][###content]", "ViewportId="));
    // La Consola, sin viewport propio: Dear ImGui lee su Pos respecto a la esquina de la principal.
    EXPECT_FALSE(HasLine(back.imgui, CONSOLE, "ViewportPos=") || HasLine(back.imgui, CONSOLE, "ViewportId="));
    EXPECT_TRUE(WindowField(back.imgui, CONSOLE, "Pos=") == std::pair(72, 72));
    EXPECT_TRUE(WindowField(back.imgui, CONSOLE, "Size=") == std::pair(600, 300));
    EXPECT_TRUE(Section(back.imgui, "[Window][###catalog]") == Section(SETTINGS, "[Window][###catalog]"));
    // Vuelta a guardar con un monitor: ya no queda nada fuera de la principal.
    EXPECT_TRUE(AnchorPanels(back.imgui, ONE).empty());
  }

  // 6. Una principal pequeña: el panel que vuelve encoge para caber dentro.
  {
    const PanelPlacement tight = PlacePanels(SETTINGS, anchors, ONE, ScreenRect{0, 0, 500, 300});
    EXPECT_TRUE(WindowField(tight.imgui, CONSOLE, "Size=") == std::pair(420, 220));
    const std::optional<std::pair<int, int>> pos = WindowField(tight.imgui, CONSOLE, "Pos=");
    EXPECT_TRUE(pos && pos->first >= 0 && pos->first + 420 <= 500 && pos->second >= 0 && pos->second + 220 <= 300);
    EXPECT_TRUE(Field(NodeLine(tight.imgui, "ID=0x0000000A"), "Size=") == std::pair(420, 220));
  }

  // 7. Distribuciones de antes de 4E.4 (sin monitores anotados): solo se mueve lo que quedó fuera de todo monitor.
  {
    const PanelPlacement old = PlacePanels(SETTINGS, {}, ONE, MAIN);
    EXPECT_TRUE(old.returned.size() == 2);
    const PanelPlacement visible = PlacePanels(SETTINGS, {}, TWO, MAIN);
    EXPECT_TRUE(visible.imgui == SETTINGS && visible.returned.empty() && visible.moved.empty());
  }

  // 8. Anotado en un monitor que ya no está, pero se ve en otro (el sistema renombró las salidas): se queda donde está.
  {
    const std::vector<PanelAnchor> renamed = {{CONSOLE, "\\\\.\\DISPLAY7", 560, 200}, {GROUP, "\\\\.\\DISPLAY7", 660, 700}};
    const PanelPlacement kept = PlacePanels(SETTINGS, renamed, TWO, MAIN);
    EXPECT_TRUE(kept.imgui == SETTINGS && kept.returned.empty());
  }

  // 9. Con la principal minimizada (sin rectángulo), el perdido va al monitor principal y conserva su ventana propia.
  {
    const PanelPlacement minimized = PlacePanels(SETTINGS, anchors, ONE, ScreenRect{});
    EXPECT_TRUE(minimized.returned.size() == 2);
    EXPECT_TRUE(HasLine(minimized.imgui, CONSOLE, "ViewportId=0x7C2B1D0E"));
    const std::optional<std::pair<int, int>> corner = WindowField(minimized.imgui, CONSOLE, "ViewportPos=");
    EXPECT_TRUE(corner && corner->first >= 0 && corner->first + 600 <= 3440 && corner->second >= 0 && corner->second + 300 <= 1400);
  }

  // 10. El texto se respeta: saltos CRLF, nombres con corchetes, líneas desconocidas y nodos con un ciclo.
  {
    std::string crlf;
    for (const char c : SETTINGS) {
      crlf += c == '\n' ? std::string("\r\n") : std::string(1, c);
    }
    const PanelPlacement windows = PlacePanels(crlf, anchors, ONE, MAIN);
    EXPECT_TRUE(windows.returned.size() == 2 && windows.imgui.find("\r\n") != std::string::npos);
    EXPECT_TRUE(windows.imgui.find('\n') == windows.imgui.find("\r\n") + 1); // ningún salto suelto
    const std::string odd = "[Window][Panel [2]###odd]\nViewportPos=9000,9000\nViewportId=0x00000042\nSize=200,100\nCollapsed=0\nRaro=1\n\n"
                            "[Window][###cycle]\nViewportPos=9000,9000\nViewportId=0x00000043\nCollapsed=0\nDockId=0x00000001,0\n\n"
                            "[Docking][Data]\nDockNode ID=0x00000001 Parent=0x00000002\nDockNode ID=0x00000002 Parent=0x00000001\n\n";
    const PanelPlacement strange = PlacePanels(odd, {}, ONE, MAIN);
    EXPECT_TRUE(strange.returned.size() == 1 && strange.returned[0] == "[Window][Panel [2]###odd]");
    EXPECT_TRUE(strange.imgui.find("Raro=1\n") != std::string::npos);
    EXPECT_TRUE(PlacePanels("", {}, ONE, MAIN).imgui.empty());
  }

  return TestSupport::Result();
}
