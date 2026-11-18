#include "Editor/MonitorLayout.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <map>
#include <optional>
#include <system_error>
#include <utility>

namespace AeEditor {
  namespace {
    constexpr int MAIN_MARGIN = 40; // distancia al borde de la ventana principal de un panel que vuelve a ella
    constexpr int CASCADE_STEP = 32; // cada panel que vuelve baja un poco más, para que no se tapen del todo
    constexpr int CASCADE_COUNT = 8; // después del octavo, la escalera vuelve a empezar
    constexpr int TITLE_HEIGHT = 24; // franja superior por la que se agarra un panel para moverlo
    constexpr int MIN_VISIBLE_WIDTH = 48; // un panel se ve si de su franja superior queda al menos este ancho en un monitor
    constexpr int MIN_VISIBLE_HEIGHT = 12; // y al menos este alto
    constexpr int MAX_DOCK_DEPTH = 64; // más niveles de nodos es un texto dañado o con un ciclo

    // Una ventana de Dear ImGui en el texto: su cabecera y las líneas de los campos que se pueden reescribir.
    struct WindowEntry {
      std::string key; // la cabecera, «[Window][nombre]»
      std::size_t header = 0;
      std::optional<std::size_t> viewportPosLine;
      std::optional<std::size_t> viewportIdLine;
      std::optional<std::size_t> posLine;
      std::optional<std::size_t> sizeLine;
      int viewportX = 0;
      int viewportY = 0;
      int posX = 0;
      int posY = 0;
      int width = 0;
      int height = 0;
      bool isChild = false;
      std::uint32_t dockId = 0;
    };

    // Un nodo de acoplamiento de la sección [Docking][Data].
    struct NodeEntry {
      std::string key; // «DockNode 0x0000000A»
      std::size_t line = 0;
      std::uint32_t id = 0;
      std::uint32_t parent = 0;
      bool dockSpace = false;
      bool hasPos = false;
      int x = 0;
      int y = 0;
      int width = 0;
      int height = 0;
    };

    // Un panel en su propia ventana del sistema: una ventana suelta o un grupo flotante con las ventanas acopladas en él.
    struct FloatingPanel {
      std::string key;
      ScreenRect rect;
      std::optional<std::size_t> window; // la ventana suelta
      std::optional<std::size_t> node; // el nodo raíz del grupo
      std::vector<std::size_t> members; // las ventanas del grupo
    };

    bool StartsWith(std::string_view text, std::string_view prefix) { return text.substr(0, prefix.size()) == prefix; }

    bool ParseInt(std::string_view text, int &value) {
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
      return error == std::errc() && end == text.data() + text.size();
    }

    // «x,y» después del prefijo, como lo escribe Dear ImGui.
    bool ParsePair(std::string_view text, std::string_view prefix, int &a, int &b) {
      if (!StartsWith(text, prefix)) {
        return false;
      }
      text.remove_prefix(prefix.size());
      const std::size_t comma = text.find(',');
      return comma != std::string_view::npos && ParseInt(text.substr(0, comma), a) && ParseInt(text.substr(comma + 1), b);
    }

    // «0x0000000A» después del prefijo; lo que siga a una coma (el orden de la pestaña) no cuenta.
    bool ParseHex(std::string_view text, std::string_view prefix, std::uint32_t &value) {
      if (!StartsWith(text, prefix)) {
        return false;
      }
      text.remove_prefix(prefix.size());
      text = text.substr(0, text.find(','));
      const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, 16);
      return error == std::errc() && end == text.data() + text.size() && !text.empty();
    }

    std::string Hex(std::uint32_t value) {
      constexpr const char *DIGITS = "0123456789ABCDEF";
      std::string text = "0x00000000";
      for (int digit = 9; digit >= 2; --digit, value >>= 4) {
        text[static_cast<std::size_t>(digit)] = DIGITS[value & 0xF];
      }
      return text;
    }

    std::string Pair(std::string_view field, int a, int b) { return std::string(field) + std::to_string(a) + "," + std::to_string(b); }

    long long Overlap(const ScreenRect &a, const ScreenRect &b) {
      const long long width = static_cast<long long>(std::min(a.x + a.width, b.x + b.width)) - std::max(a.x, b.x);
      const long long height = static_cast<long long>(std::min(a.y + a.height, b.y + b.height)) - std::max(a.y, b.y);
      return width > 0 && height > 0 ? width * height : 0;
    }

    // El monitor con más superficie del panel, como lo elige Dear ImGui; ninguno si no toca a ninguno.
    const MonitorArea *MonitorOf(const ScreenRect &rect, std::span<const MonitorArea> monitors) {
      const ScreenRect probe{rect.x, rect.y, std::max(rect.width, 1), std::max(rect.height, 1)};
      const MonitorArea *best = nullptr;
      long long bestArea = 0;
      for (const MonitorArea &monitor : monitors) {
        if (const long long area = Overlap(probe, monitor.work); area > bestArea) {
          best = &monitor;
          bestArea = area;
        }
      }
      return best;
    }

    // Se puede agarrar: una parte suficiente de su franja superior cae en el área de trabajo de algún monitor.
    bool Reachable(const ScreenRect &rect, std::span<const MonitorArea> monitors) {
      const ScreenRect strip{rect.x, rect.y, std::max(rect.width, 1), std::clamp(rect.height, 1, TITLE_HEIGHT)};
      for (const MonitorArea &monitor : monitors) {
        const int width = std::min(strip.x + strip.width, monitor.work.x + monitor.work.width) - std::max(strip.x, monitor.work.x);
        const int height = std::min(strip.y + strip.height, monitor.work.y + monitor.work.height) - std::max(strip.y, monitor.work.y);
        if (width >= std::min(MIN_VISIBLE_WIDTH, strip.width) && height >= std::min(MIN_VISIBLE_HEIGHT, strip.height)) {
          return true;
        }
      }
      return false;
    }

    // El texto de ajustes por líneas, con lo que se va a reescribir; Join lo devuelve con los mismos saltos de línea.
    class SettingsText {
    private:
      std::vector<std::string> lines_;
      std::vector<bool> removed_;
      std::map<std::size_t, std::vector<std::string>> inserted_; // líneas nuevas detrás de una cabecera
      std::string newline_ = "\n";
      bool finalNewline_ = false;

      void ReadWindowField(WindowEntry &window, std::size_t index) {
        const std::string_view line = lines_[index];
        std::uint32_t hex = 0;
        if (ParsePair(line, "ViewportPos=", window.viewportX, window.viewportY)) {
          window.viewportPosLine = index;
        } else if (ParseHex(line, "ViewportId=0x", hex)) {
          window.viewportIdLine = index;
        } else if (ParsePair(line, "Pos=", window.posX, window.posY)) {
          window.posLine = index;
        } else if (ParsePair(line, "Size=", window.width, window.height)) {
          window.sizeLine = index;
        } else if (ParseHex(line, "DockId=0x", hex)) {
          window.dockId = hex;
        } else if (line == "IsChild=1") {
          window.isChild = true;
        }
      }

      void ReadNode(std::size_t index) {
        std::string_view line = lines_[index];
        line.remove_prefix(std::min(line.find_first_not_of(" \t"), line.size()));
        NodeEntry node;
        node.dockSpace = StartsWith(line, "DockSpace");
        if (!node.dockSpace && !StartsWith(line, "DockNode")) {
          return;
        }
        node.line = index;
        // Los campos van separados por espacios; Dear ImGui alinea con varios.
        for (std::size_t start = line.find(' '); start != std::string_view::npos;) {
          start = line.find_first_not_of(' ', start);
          if (start == std::string_view::npos) {
            break;
          }
          const std::size_t end = line.find(' ', start);
          const std::string_view field = line.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
          int a = 0, b = 0;
          if (ParsePair(field, "Pos=", a, b)) {
            node.x = a;
            node.y = b;
            node.hasPos = true;
          } else if (ParsePair(field, "Size=", a, b)) {
            node.width = a;
            node.height = b;
          } else if (!ParseHex(field, "ID=0x", node.id)) {
            ParseHex(field, "Parent=0x", node.parent); // el resto (SizeRef, Split, Selected...) no cuenta aquí
          }
          start = end;
        }
        if (node.id != 0) {
          node.key = "DockNode " + Hex(node.id);
          nodes.push_back(std::move(node));
        }
      }

      // Cambia el valor de un campo de una línea de nodo («Pos=», «Size=»), sin tocar la alineación del resto.
      void ReplaceNodeField(std::size_t index, std::string_view field, int a, int b) {
        std::string &line = lines_[index];
        const std::string token = " " + std::string(field);
        const std::size_t start = line.find(token);
        if (start == std::string::npos) {
          return;
        }
        const std::size_t end = line.find(' ', start + 1);
        line.replace(start + 1, (end == std::string::npos ? line.size() : end) - start - 1, Pair(field, a, b));
      }

      void SetOrInsert(const std::optional<std::size_t> &line, std::size_t header, const std::string &text) {
        if (line) {
          lines_[*line] = text;
        } else {
          inserted_[header].push_back(text);
        }
      }

    public:
      std::vector<WindowEntry> windows;
      std::vector<NodeEntry> nodes;

      explicit SettingsText(std::string_view text) {
        newline_ = text.find("\r\n") != std::string_view::npos ? "\r\n" : "\n";
        finalNewline_ = !text.empty() && text.back() == '\n';
        for (std::size_t start = 0; start < text.size();) {
          std::size_t end = text.find('\n', start);
          if (end == std::string_view::npos) {
            end = text.size();
          }
          std::string_view line = text.substr(start, end - start);
          if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
          }
          lines_.emplace_back(line);
          start = end + 1;
        }
        removed_.assign(lines_.size(), false);
        enum class Section { Other, Window, Docking } section = Section::Other;
        for (std::size_t index = 0; index < lines_.size(); ++index) {
          const std::string_view line = lines_[index];
          if (line.size() >= 2 && line.front() == '[' && line.back() == ']') {
            // «[Tipo][Nombre]»: el tipo acaba en el primer «]»; el nombre puede llevar corchetes, como acepta Dear ImGui.
            const std::size_t typeEnd = line.find(']');
            const std::string_view type = line.substr(1, typeEnd - 1);
            section = type == "Window" ? Section::Window : type == "Docking" ? Section::Docking : Section::Other;
            if (section == Section::Window) {
              windows.push_back({});
              windows.back().key = std::string(line);
              windows.back().header = index;
            }
            continue;
          }
          if (section == Section::Window) {
            ReadWindowField(windows.back(), index);
          } else if (section == Section::Docking) {
            ReadNode(index);
          }
        }
      }

      // Los paneles que viven en su propia ventana del sistema, en el orden del texto: grupos flotantes y ventanas sueltas.
      std::vector<FloatingPanel> Floating() const {
        std::map<std::uint32_t, std::size_t> byId;
        for (std::size_t index = 0; index < nodes.size(); ++index) {
          byId[nodes[index].id] = index;
        }
        const auto rootOf = [&](std::uint32_t id) -> std::optional<std::size_t> {
          for (int depth = 0; depth < MAX_DOCK_DEPTH; ++depth) {
            const auto found = byId.find(id);
            if (found == byId.end()) {
              return std::nullopt;
            }
            if (nodes[found->second].parent == 0) {
              return found->second;
            }
            id = nodes[found->second].parent;
          }
          return std::nullopt;
        };
        std::map<std::size_t, std::vector<std::size_t>> groups;
        for (std::size_t index = 0; index < windows.size(); ++index) {
          const WindowEntry &window = windows[index];
          if (window.isChild || window.dockId == 0) {
            continue;
          }
          if (const std::optional<std::size_t> root = rootOf(window.dockId); root && !nodes[*root].dockSpace) {
            groups[*root].push_back(index);
          }
        }
        std::vector<FloatingPanel> panels;
        for (const auto &[root, members] : groups) {
          const NodeEntry &node = nodes[root];
          // Un grupo dentro de la ventana principal no tiene ventana propia: sus paneles no guardan la posición de una.
          const bool ownWindow = std::ranges::any_of(members, [this](std::size_t index) { return windows[index].viewportPosLine.has_value(); });
          if (ownWindow && node.hasPos) {
            panels.push_back({node.key, {node.x, node.y, node.width, node.height}, std::nullopt, root, members});
          }
        }
        for (std::size_t index = 0; index < windows.size(); ++index) {
          const WindowEntry &window = windows[index];
          if (!window.isChild && window.dockId == 0 && window.viewportPosLine && window.viewportIdLine) {
            const ScreenRect rect{window.viewportX + window.posX, window.viewportY + window.posY, window.width, window.height};
            panels.push_back({window.key, rect, index, std::nullopt, {}});
          }
        }
        return panels;
      }

      // El panel sigue en su ventana del sistema, con la esquina en (x, y).
      void Move(const FloatingPanel &panel, int x, int y) {
        if (panel.window) {
          const WindowEntry &window = windows[*panel.window];
          lines_[*window.viewportPosLine] = Pair("ViewportPos=", x - window.posX, y - window.posY);
          return;
        }
        ReplaceNodeField(nodes[*panel.node].line, "Pos=", x, y);
        for (const std::size_t member : panel.members) {
          if (const WindowEntry &window = windows[member]; window.viewportPosLine) {
            lines_[*window.viewportPosLine] = Pair("ViewportPos=", x, y); // la ventana que aloja el grupo empieza en su esquina
          }
        }
      }

      // El panel deja su ventana del sistema y pasa a la principal: sin viewport propio, en (x, y) y con ese tamaño.
      void Return(const FloatingPanel &panel, int x, int y, int width, int height, const ScreenRect &main) {
        const auto forgetViewport = [this](const WindowEntry &window) {
          if (window.viewportPosLine) {
            removed_[*window.viewportPosLine] = true;
          }
          if (window.viewportIdLine) {
            removed_[*window.viewportIdLine] = true;
          }
        };
        if (panel.window) {
          const WindowEntry &window = windows[*panel.window];
          forgetViewport(window);
          // Sin viewport propio, Dear ImGui lee Pos respecto a la esquina de la ventana principal.
          SetOrInsert(window.posLine, window.header, Pair("Pos=", x - main.x, y - main.y));
          SetOrInsert(window.sizeLine, window.header, Pair("Size=", width, height));
          return;
        }
        ReplaceNodeField(nodes[*panel.node].line, "Pos=", x, y);
        ReplaceNodeField(nodes[*panel.node].line, "Size=", width, height);
        for (const std::size_t member : panel.members) {
          forgetViewport(windows[member]);
        }
      }

      std::string Join() const {
        std::string text;
        bool first = true;
        for (std::size_t index = 0; index < lines_.size(); ++index) {
          if (!removed_[index]) {
            text += (first ? "" : newline_) + lines_[index];
            first = false;
          }
          if (const auto extra = inserted_.find(index); extra != inserted_.end()) {
            for (const std::string &line : extra->second) {
              text += (first ? "" : newline_) + line;
              first = false;
            }
          }
        }
        if (finalNewline_) {
          text += newline_;
        }
        return text;
      }
    };
  } // namespace

  std::vector<PanelAnchor> AnchorPanels(std::string_view imgui, std::span<const MonitorArea> monitors) {
    std::vector<PanelAnchor> anchors;
    const SettingsText settings(imgui);
    for (const FloatingPanel &panel : settings.Floating()) {
      if (const MonitorArea *monitor = MonitorOf(panel.rect, monitors)) {
        anchors.push_back({panel.key, monitor->id, panel.rect.x - monitor->work.x, panel.rect.y - monitor->work.y});
      }
    }
    return anchors;
  }

  PanelPlacement PlacePanels(std::string_view imgui, std::span<const PanelAnchor> anchors, std::span<const MonitorArea> monitors,
                             const ScreenRect &main) {
    PanelPlacement result;
    SettingsText settings(imgui);
    const std::vector<FloatingPanel> panels = settings.Floating();
    // Sin el rectángulo de la principal (minimizada), los paneles perdidos van al monitor principal, cada uno en su ventana.
    const bool intoMain = !main.Empty();
    const ScreenRect home = intoMain || monitors.empty() ? main : monitors.front().work;
    int returned = 0;
    for (const FloatingPanel &panel : panels) {
      const auto anchor = std::ranges::find(anchors, panel.key, &PanelAnchor::panel);
      const auto monitor = anchor == anchors.end() ? monitors.end() : std::ranges::find(monitors, anchor->monitor, &MonitorArea::id);
      if (monitor != monitors.end()) {
        // Su monitor sigue: el mismo punto de su área de trabajo, aunque el monitor esté en otro sitio.
        // Solo se acerca si su franja superior quedaría fuera: un panel que el usuario dejó medio fuera del borde se respeta.
        const ScreenRect &work = monitor->work;
        const int grab = std::min(MIN_VISIBLE_WIDTH, std::max(panel.rect.width, 1));
        const int x = std::clamp(work.x + anchor->x, work.x - std::max(panel.rect.width - grab, 0), work.x + std::max(work.width - grab, 0));
        const int y = std::clamp(work.y + anchor->y, work.y, work.y + std::max(work.height - TITLE_HEIGHT, 0));
        if (x != panel.rect.x || y != panel.rect.y) {
          settings.Move(panel, x, y);
          result.moved.push_back(panel.key);
        }
        continue;
      }
      if (Reachable(panel.rect, monitors) || home.Empty()) {
        continue; // se puede agarrar donde está, o no hay adónde llevarlo
      }
      const int width = std::min(panel.rect.width > 0 ? panel.rect.width : home.width, std::max(1, home.width - 2 * MAIN_MARGIN));
      const int height = std::min(panel.rect.height > 0 ? panel.rect.height : home.height, std::max(1, home.height - 2 * MAIN_MARGIN));
      const int offset = MAIN_MARGIN + CASCADE_STEP * (returned % CASCADE_COUNT);
      const int x = std::min(home.x + offset, home.x + std::max(0, home.width - width));
      const int y = std::min(home.y + offset, home.y + std::max(0, home.height - height));
      if (intoMain) {
        settings.Return(panel, x, y, width, height, home);
      } else {
        settings.Move(panel, x, y);
      }
      result.returned.push_back(panel.key);
      ++returned;
    }
    result.imgui = result.moved.empty() && result.returned.empty() ? std::string(imgui) : settings.Join();
    return result;
  }
} // namespace AeEditor
