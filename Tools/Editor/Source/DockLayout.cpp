#include "Editor/DockLayout.h"

#include <imgui_internal.h>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace AeEditor::DockLayout {
  namespace {
    // Proporciones por defecto sobre lo que deja cada corte.
    constexpr float BOTTOM_RATIO = 0.28f;
    constexpr float LEFT_RATIO = 0.20f;
    constexpr float RIGHT_RATIO = 0.26f;
    constexpr float MIN_BOX_ROWS = 18.f; // alto mínimo apilado, en filas de control
    constexpr float MAX_TAB_LETTERS = 20.f; // largo máximo de pestaña lateral en alturas de letra
    constexpr float UNDOCK_LETTERS = 1.5f; // distancia para soltar el panel, en alturas de letra

    // Bordes del área de acoplamiento que toca un recuadro.
    constexpr int EDGE_LEFT = 1;
    constexpr int EDGE_RIGHT = 2;

    bool Uses(std::span<const Assignment> assignments, DockSlot slot) {
      return std::ranges::any_of(assignments, [slot](const Assignment &assignment) { return assignment.slot == slot; });
    }

    bool OpenIn(std::span<const Assignment> assignments, DockSlot slot) {
      return std::ranges::any_of(assignments, [slot](const Assignment &assignment) { return assignment.slot == slot && assignment.open; });
    }

    // Nodo visible si es central, tiene paneles o hijos visibles.
    bool Shown(const ImGuiDockNode *node) {
      if (node == nullptr) {
        return false;
      }
      if (node->IsLeafNode()) {
        return node->IsCentralNode() || node->Windows.Size > 0;
      }
      return Shown(node->ChildNodes[0]) || Shown(node->ChildNodes[1]);
    }

    const ImGuiDockNode &Root(const ImGuiDockNode &node) {
      const ImGuiDockNode *root = &node;
      while (root->ParentNode != nullptr) {
        root = root->ParentNode;
      }
      return *root;
    }

    // Borde único que toca el recuadro, o 0.
    int SideOf(const ImGuiDockNode &node) {
      if (!node.IsLeafNode() || node.IsCentralNode() || node.Windows.Size == 0) {
        return 0;
      }
      int edges = EDGE_LEFT | EDGE_RIGHT;
      const ImGuiDockNode *child = &node;
      for (const ImGuiDockNode *parent = node.ParentNode; parent != nullptr; child = parent, parent = parent->ParentNode) {
        if (parent->SplitAxis == ImGuiAxis_X && Shown(parent->ChildNodes[0]) && Shown(parent->ChildNodes[1])) {
          edges &= child == parent->ChildNodes[0] ? EDGE_LEFT : EDGE_RIGHT;
        }
      }
      return child->IsDockSpace() && (edges == EDGE_LEFT || edges == EDGE_RIGHT) ? edges : 0;
    }

    // Lado de la tira con las pestañas de un recuadro.
    int StripSideOf(const ImGuiDockNode &node) { return node.IsNoTabBar() ? SideOf(node) : 0; }

    template <typename Visit> void ForEachLeaf(ImGuiDockNode *node, const Visit &visit) {
      if (node == nullptr) {
        return;
      }
      if (node->IsLeafNode()) {
        visit(*node);
        return;
      }
      ForEachLeaf(node->ChildNodes[0], visit);
      ForEachLeaf(node->ChildNodes[1], visit);
    }

    ImGuiWindow *WindowWithTab(const ImGuiDockNode &node, ImGuiID tab) {
      for (ImGuiWindow *window : node.Windows) {
        if (window->TabId == tab) {
          return window;
        }
      }
      return nullptr;
    }

    // Pone la ventana primera, la que se ve sin barra.
    void Front(ImGuiDockNode &node, ImGuiWindow *window) {
      ImGuiWindow **found = std::find(node.Windows.begin(), node.Windows.end(), window);
      if (found == node.Windows.end()) {
        return;
      }
      std::rotate(node.Windows.begin(), found, found + 1);
      node.SelectedTabId = window->TabId;
      node.VisibleWindow = window; // los paneles de después ya lo ven delante
    }

    // Prepara los lados sin barra antes del DockSpace.
    int PrepareSides(ImGuiID dockspace) {
      int sides = 0;
      ForEachLeaf(ImGui::DockBuilderGetNode(dockspace), [&sides](ImGuiDockNode &node) {
        const int side = SideOf(node);
        if (side == 0) {
          node.SetLocalFlags(node.LocalFlags & ~ImGuiDockNodeFlags_NoTabBar);
          return;
        }
        // Al acoplar se respeta lo elegido en la barra temporal.
        if (node.TabBar != nullptr) {
          const ImGuiID chosen = node.TabBar->NextSelectedTabId != 0 ? node.TabBar->NextSelectedTabId : node.TabBar->SelectedTabId;
          if (ImGuiWindow *window = WindowWithTab(node, chosen)) {
            Front(node, window);
          }
        }
        // El panel con foco del recuadro queda a la vista.
        const ImGuiWindow *focused = ImGui::GetCurrentContext()->NavWindow;
        if (focused != nullptr && focused->RootWindow != nullptr && focused->RootWindow->DockNode == &node) {
          Front(node, focused->RootWindow);
        }
        node.SetLocalFlags(node.LocalFlags | ImGuiDockNodeFlags_NoTabBar);
        sides |= side;
      });
      return sides;
    }

    // Pestaña de la tira con su panel y sitio.
    struct SideTab {
      ImGuiWindow *window = nullptr;
      ImRect rect; // la pestaña entera, a lo largo de la tira
      ImRect close; // su X al final, vacía si no se cierra
      float text = 0.f; // largo del nombre escrito entero
    };

    // Pestañas laterales en orden de dibujo, encogiendo las largas.
    std::vector<SideTab> LayoutTabs(const ImGuiDockNode &node, int side) {
      const ImGuiStyle &style = ImGui::GetStyle();
      ImFont *font = ImGui::GetDefaultFont();
      const float letter = font->FontSize, width = SideTabsWidth(), spacing = style.ItemInnerSpacing.x;
      const ImGuiDockNode &root = Root(node);
      const float left = side == EDGE_LEFT ? root.Pos.x - width : root.Pos.x + root.Size.x;
      std::vector<SideTab> tabs;
      for (ImGuiWindow *window : node.Windows) {
        SideTab tab;
        tab.window = window;
        tabs.push_back(tab);
      }
      std::ranges::stable_sort(tabs, {}, [](const SideTab &tab) { return tab.window->BeginOrderWithinContext; });
      std::vector<ImGuiShrinkWidthItem> lengths;
      float total = 0.f;
      for (std::size_t index = 0; index < tabs.size(); ++index) {
        const ImGuiWindow &window = *tabs[index].window;
        tabs[index].text = ImCeil(font->CalcTextSizeA(letter, FLT_MAX, 0.f, window.Name, ImGui::FindRenderedTextEnd(window.Name)).x);
        const float end = window.HasCloseButton ? style.ItemInnerSpacing.x + letter : 1.f; // sitio de la X, o un píxel sin ella
        const float length = ImCeil(ImMin(tabs[index].text + style.FramePadding.x * 2.f + end, letter * MAX_TAB_LETTERS));
        lengths.push_back({static_cast<int>(index), length, length});
        total += length;
      }
      const float room = ImFloor(node.Size.y - spacing * static_cast<float>(tabs.empty() ? 0 : tabs.size() - 1));
      if (!lengths.empty() && total > room) {
        ImGui::ShrinkWidths(lengths.data(), static_cast<int>(lengths.size()), total - room); // ordena por largo, Index dice de quién es
      }
      std::vector<float> along(tabs.size());
      for (const ImGuiShrinkWidthItem &length : lengths) {
        along[static_cast<std::size_t>(length.Index)] = length.Width;
      }
      float top = node.Pos.y;
      for (std::size_t index = 0; index < tabs.size(); ++index) {
        SideTab &tab = tabs[index];
        tab.rect = ImRect(left, top, left + width, top + along[index]);
        top += along[index] + spacing;
        if (tab.window->HasCloseButton) {
          // La X va al final del nombre en cada lado.
          const float y = side == EDGE_LEFT ? ImMin(tab.rect.Min.y + style.FramePadding.x, tab.rect.Max.y - letter) : ImMax(tab.rect.Min.y, tab.rect.Max.y - style.FramePadding.x - letter);
          const float x = side == EDGE_LEFT ? tab.rect.Min.x + style.FramePadding.y : tab.rect.Max.x - style.FramePadding.y - letter;
          tab.close = ImRect(x, y, x + letter, y + letter);
        }
      }
      return tabs;
    }

    // Escribe un nombre girado un cuarto de vuelta.
    void RotatedText(ImDrawList &list, ImVec2 start, int side, float length, ImU32 color, const char *begin, const char *end) {
      if (length <= 0.f) {
        return;
      }
      ImFont *font = ImGui::GetDefaultFont();
      const ImVec2 origin(ImCeil(list.GetClipRectMin().x), ImCeil(list.GetClipRectMin().y)); // en píxeles enteros para seguir nítido
      const ImVec4 fine(origin.x, origin.y, origin.x + length, list.GetClipRectMax().y);
      const int first = list.VtxBuffer.Size;
      list.AddText(font, font->FontSize, origin, color, begin, end, 0.f, &fine);
      for (int index = first; index < list.VtxBuffer.Size; ++index) {
        ImVec2 &point = list.VtxBuffer[index].pos;
        const float forward = point.x - origin.x, down = point.y - origin.y;
        point = side == EDGE_LEFT ? ImVec2(start.x + down, start.y - forward) : ImVec2(start.x - down, start.y + forward);
      }
    }

    // Dibuja las pestañas de la tira y atiende el ratón.
    void DrawTabs(ImGuiDockNode &node, int side) {
      ImGuiContext &g = *ImGui::GetCurrentContext();
      ImDrawList &list = *ImGui::GetWindowDrawList();
      const ImGuiStyle &style = g.Style;
      const float letter = ImGui::GetDefaultFont()->FontSize, width = SideTabsWidth();
      const bool focused = node.IsFocused;
      // La tira toma el color de su barra de título.
      const ImGuiDockNode &root = Root(node);
      const float left = side == EDGE_LEFT ? root.Pos.x - width : root.Pos.x + root.Size.x;
      list.AddRectFilled(ImVec2(left, node.Pos.y), ImVec2(left + width, node.Pos.y + node.Size.y), ImGui::GetColorU32(focused ? ImGuiCol_TitleBgActive : ImGuiCol_TitleBg));
      if (style.TabBarBorderSize > 0.f) {
        const float x = side == EDGE_LEFT ? left + width - style.TabBarBorderSize : left;
        list.AddRectFilled(ImVec2(x, node.Pos.y), ImVec2(x + style.TabBarBorderSize, node.Pos.y + node.Size.y), ImGui::GetColorU32(focused ? ImGuiCol_TabSelected : ImGuiCol_TabDimmedSelected));
      }
      for (const SideTab &tab : LayoutTabs(node, side)) {
        ImGuiWindow *window = tab.window;
        const ImGuiID id = ImGui::GetIDWithSeed("#AeSideTab", nullptr, window->ID);
        const ImGuiID closeId = window->HasCloseButton ? ImGui::GetIDWithSeed("#AeSideClose", nullptr, window->ID) : 0;
        if (!ImGui::ItemAdd(tab.rect, id, nullptr, ImGuiItemFlags_NoNav)) {
          continue;
        }
        bool hovered = false, held = false;
        const bool pressed = ImGui::ButtonBehavior(tab.rect, id, &hovered, &held, ImGuiButtonFlags_PressedOnClick | ImGuiButtonFlags_AllowOverlap);
        // La pestaña agarrada pasa al panel para no soltarse.
        if (held && g.ActiveId == id && g.ActiveIdIsJustActivated) {
          g.ActiveIdWindow = window;
        }
        if (pressed) {
          Front(node, window);
          ImGui::FocusWindow(window);
        }
        // Alejar la pestaña pulsada suelta el panel, como en ImGui.
        if (held && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && (window->Flags & ImGuiWindowFlags_NoMove) == 0 && (node.MergedFlags & ImGuiDockNodeFlags_NoUndocking) == 0) {
          const ImVec2 mouse = g.IO.MousePos;
          const float away = ImMax(ImMax(tab.rect.Min.x - mouse.x, mouse.x - tab.rect.Max.x), ImMax(tab.rect.Min.y - mouse.y, mouse.y - tab.rect.Max.y));
          if (away >= letter * UNDOCK_LETTERS) {
            ImGui::DockContextQueueUndockWindow(&g, window);
            g.MovingWindow = window;
            ImGui::SetActiveID(window->MoveId, window);
            g.ActiveIdClickOffset = ImVec2(ImTrunc(letter * 2.f), ImTrunc(width * 0.5f)); // ratón sobre la barra, al inicio del nombre
            g.ActiveIdNoClearOnFocusLoss = true;
            ImGui::SetActiveIdUsingAllKeyboardKeys();
          }
        }
        const bool selected = node.VisibleWindow == window;
        // Pestaña como las de ImGui, redondeada por fuera.
        const ImVec2 min(side == EDGE_LEFT ? tab.rect.Min.x + 1.f : tab.rect.Min.x + style.TabBarBorderSize, tab.rect.Min.y);
        const ImVec2 max(side == EDGE_LEFT ? tab.rect.Max.x - style.TabBarBorderSize : tab.rect.Max.x - 1.f, tab.rect.Max.y);
        const ImGuiCol fill = (held || hovered) ? ImGuiCol_TabHovered : selected ? (focused ? ImGuiCol_TabSelected : ImGuiCol_TabDimmedSelected) : (focused ? ImGuiCol_Tab : ImGuiCol_TabDimmed);
        const float rounding = ImMax(0.f, ImMin(style.TabRounding, (max.y - min.y) * 0.5f - 1.f));
        list.AddRectFilled(min, max, ImGui::GetColorU32(fill), rounding, side == EDGE_LEFT ? ImDrawFlags_RoundCornersLeft : ImDrawFlags_RoundCornersRight);
        if (selected && style.TabBarOverlineSize > 0.f) {
          const float x = side == EDGE_LEFT ? min.x : max.x - style.TabBarOverlineSize; // raya de la elegida en el borde de fuera
          list.AddRectFilled(ImVec2(x, min.y + rounding), ImVec2(x + style.TabBarOverlineSize, max.y - rounding), ImGui::GetColorU32(focused ? ImGuiCol_TabSelectedOverline : ImGuiCol_TabDimmedSelectedOverline));
        }
        // X visible en la elegida o con ratón, central cierra.
        const bool interacting = g.HoveredId == id || g.ActiveId == id || (closeId != 0 && (g.HoveredId == closeId || g.ActiveId == closeId));
        const bool closeShown = closeId != 0 && (selected || interacting);
        bool close = false;
        if (closeShown) {
          const ImGuiLastItemData item = g.LastItemData;
          close = ImGui::CloseButton(closeId, tab.close.Min);
          g.LastItemData = item;
          close = close || (interacting && ImGui::IsMouseClicked(ImGuiMouseButton_Middle));
        }
        // Nombre girado y recortado, entero al pasar el ratón.
        const char *nameEnd = ImGui::FindRenderedTextEnd(window->Name);
        const float room = tab.rect.GetHeight() - style.FramePadding.x * 2.f;
        const ImVec2 start = side == EDGE_LEFT ? ImVec2(tab.rect.Min.x + style.FramePadding.y, tab.rect.Max.y - style.FramePadding.x) : ImVec2(tab.rect.Max.x - style.FramePadding.y, tab.rect.Min.y + style.FramePadding.x);
        RotatedText(list, start, side, ImMin(tab.text, room - (closeShown ? letter : 0.f)), ImGui::GetColorU32(ImGuiCol_Text), window->Name, nameEnd);
        if (tab.text > room && g.HoveredId == id && !held) {
          ImGui::SetItemTooltip("%.*s", static_cast<int>(nameEnd - window->Name), window->Name);
        }
        // La X cierra el panel en este mismo frame.
        if (close) {
          node.WantCloseTabId = window->TabId;
        }
      }
    }

    // Columna lateral partida en recuadros con sus paneles.
    struct Column {
      std::vector<ImGuiID> boxes; // de arriba abajo, uno si no se parte
      std::size_t open = 0; // paneles de la columna abiertos al construir
      std::size_t placed = 0; // abiertos que ya tienen recuadro

      // Reparte los abiertos de arriba abajo, cerrados en el primero.
      ImGuiID Next(bool isOpen) {
        if (!isOpen || boxes.size() == 1) {
          return boxes.front();
        }
        const std::size_t box = placed * boxes.size() / open;
        ++placed;
        return boxes[box];
      }
    };

    // Recuadro por panel abierto si cabe, o la columna entera.
    Column StackColumn(ImGuiID column, std::span<const Assignment> assignments, DockSlot slot) {
      Column result;
      result.open = static_cast<std::size_t>(std::ranges::count_if(assignments, [slot](const Assignment &assignment) { return assignment.slot == slot && assignment.open; }));
      const ImGuiDockNode *node = column != 0 ? ImGui::DockBuilderGetNode(column) : nullptr;
      const float minimum = StackedMinHeight();
      const std::size_t fit = node != nullptr && minimum > 0.f ? static_cast<std::size_t>(std::max(0.f, node->Size.y / minimum)) : 1;
      ImGuiID rest = column;
      // Cada corte deja arriba 1/n de lo que queda.
      for (std::size_t count = std::max<std::size_t>(1, std::min(result.open, fit)); count > 1; --count) {
        ImGuiID below = 0;
        result.boxes.push_back(ImGui::DockBuilderSplitNode(rest, ImGuiDir_Up, 1.f / static_cast<float>(count), nullptr, &below));
        rest = below;
      }
      result.boxes.push_back(rest);
      return result;
    }

    // Rectángulo de la pestaña, false si no hay barra.
    bool TabRect(const ImGuiWindow &window, ImRect &rect) {
      if (window.DockNode == nullptr || window.DockNode->TabBar == nullptr) {
        return false;
      }
      rect = window.DC.DockTabItemRect;
      if (rect.GetWidth() > 0.f) {
        return true;
      }
      // Sin dibujo previo, se calcula por su sitio en la barra.
      ImGuiTabBar *bar = window.DockNode->TabBar;
      const ImGuiTabItem *tab = ImGui::TabBarFindTabByID(bar, window.TabId);
      if (tab == nullptr) {
        return false;
      }
      rect = ImRect(bar->BarRect.Min.x + tab->Offset, bar->BarRect.Min.y, bar->BarRect.Min.x + tab->Offset + tab->Width, bar->BarRect.Max.y);
      return true;
    }
  } // namespace

  bool Exists(ImGuiID dockspace) { return ImGui::DockBuilderGetNode(dockspace) != nullptr; }

  float StackedMinHeight() { return ImGui::GetFrameHeight() * MIN_BOX_ROWS; }

  float SideTabsWidth() { return ImGui::GetDefaultFont()->FontSize + ImGui::GetStyle().FramePadding.y * 2.f; }

  void BuildDefault(ImGuiID dockspace, ImVec2 size, std::span<const Assignment> assignments) {
    ImGui::DockBuilderRemoveNode(dockspace); // suelta todos los paneles y borra los cortes anteriores
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    // Proporciones sobre lo que dejan las tiras laterales.
    const float strips = SideTabsWidth() * static_cast<float>((OpenIn(assignments, DockSlot::Left) ? 1 : 0) + (OpenIn(assignments, DockSlot::Right) ? 1 : 0));
    ImGui::DockBuilderSetNodeSize(dockspace, ImVec2(std::max(1.f, size.x - strips), size.y));

    // Cada corte deja el resto en center, el nodo central.
    ImGuiID center = dockspace;
    ImGuiID bottom = 0, left = 0, right = 0;
    if (Uses(assignments, DockSlot::Bottom)) {
      bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, BOTTOM_RATIO, nullptr, &center);
    }
    if (Uses(assignments, DockSlot::Left)) {
      left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, LEFT_RATIO, nullptr, &center);
    }
    if (Uses(assignments, DockSlot::Right)) {
      right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, RIGHT_RATIO, nullptr, &center);
    }
    // Un recuadro por panel abierto en los lados, si cabe.
    Column leftColumn = StackColumn(left, assignments, DockSlot::Left);
    Column rightColumn = StackColumn(right, assignments, DockSlot::Right);

    for (const Assignment &assignment : assignments) {
      ImGuiID node = 0; // 0 suelta el panel flotante
      switch (assignment.slot) {
      case DockSlot::Center:
        node = center;
        break;
      case DockSlot::Left:
        node = leftColumn.Next(assignment.open);
        break;
      case DockSlot::Right:
        node = rightColumn.Next(assignment.open);
        break;
      case DockSlot::Bottom:
        node = bottom;
        break;
      case DockSlot::Floating:
        break;
      }
      ImGui::DockBuilderDockWindow(assignment.window, node);
    }
    ImGui::DockBuilderFinish(dockspace);
  }

  void DrawDockSpace(ImGuiID dockspace) {
    // Deja sitio a las tiras laterales a todo el alto.
    const int sides = PrepareSides(dockspace);
    const float width = SideTabsWidth();
    const float left = (sides & EDGE_LEFT) != 0 ? width : 0.f, right = (sides & EDGE_RIGHT) != 0 ? width : 0.f;
    const ImVec2 start = ImGui::GetCursorScreenPos(), room = ImGui::GetContentRegionAvail();
    ImGui::SetCursorScreenPos(ImVec2(start.x + left, start.y));
    ImGui::DockSpace(dockspace, ImVec2(std::max(4.f, room.x - left - right), std::max(4.f, room.y)), ImGuiDockNodeFlags_None);
    ImGuiDockNode *root = ImGui::DockBuilderGetNode(dockspace);
    if (root == nullptr || sides == 0) {
      return;
    }
    // Junto a recuadros centrales, la tira queda vacía y apagada.
    ImDrawList &list = *ImGui::GetWindowDrawList();
    const ImU32 background = ImGui::GetColorU32(ImGuiCol_TitleBg);
    if (left > 0.f) {
      list.AddRectFilled(ImVec2(root->Pos.x - left, root->Pos.y), ImVec2(root->Pos.x, root->Pos.y + root->Size.y), background);
    }
    if (right > 0.f) {
      list.AddRectFilled(ImVec2(root->Pos.x + root->Size.x, root->Pos.y), ImVec2(root->Pos.x + root->Size.x + right, root->Pos.y + root->Size.y), background);
    }
    ImGui::PushFont(ImGui::GetDefaultFont()); // fuente de las pestañas, mide su X
    ForEachLeaf(root, [sides](ImGuiDockNode &node) {
      const int side = StripSideOf(node);
      if (side != 0 && (sides & side) != 0) {
        DrawTabs(node, side);
      }
    });
    ImGui::PopFont();
  }

  Placement Describe(const char *name) {
    Placement placement;
    const ImGuiWindow *window = ImGui::FindWindowByName(name);
    if (window == nullptr) {
      return placement;
    }
    placement.known = true;
    placement.shown = ImGui::GetFrameCount() - window->LastFrameActive <= 1; // vale tanto dentro de un frame como entre dos
    placement.min = window->Pos;
    placement.max = ImVec2(window->Pos.x + window->Size.x, window->Pos.y + window->Size.y);
    placement.inMainViewport = window->Viewport == nullptr || window->Viewport == ImGui::GetMainViewport();
    placement.viewport = window->Viewport != nullptr ? window->Viewport->ID : 0;

    ImRect handle = window->TitleBarRect();
    if (window->DockIsActive && window->DockNode != nullptr) {
      placement.docked = true;
      placement.node = window->DockNode->ID;
      placement.tabs = window->DockNode->Windows.Size;
      placement.tabSelected = window->DockTabIsVisible;
      placement.inDockSpace = ImGui::DockNodeGetRootNode(window->DockNode)->IsDockSpace();
      placement.min = window->DockNode->Pos;
      placement.max = ImVec2(window->DockNode->Pos.x + window->DockNode->Size.x, window->DockNode->Pos.y + window->DockNode->Size.y);
      // Asa en la pestaña de la tira o de la barra.
      if (const int side = StripSideOf(*window->DockNode); side != 0) {
        for (const SideTab &tab : LayoutTabs(*window->DockNode, side)) {
          if (tab.window == window) {
            handle = tab.rect;
            placement.sideTab = true;
            placement.closeMin = tab.close.Min;
            placement.closeMax = tab.close.Max;
          }
        }
      } else {
        TabRect(*window, handle);
      }
    }
    placement.handleMin = handle.Min;
    placement.handleMax = handle.Max;
    return placement;
  }

  Central DescribeCentral(ImGuiID dockspace) {
    Central central;
    const ImGuiDockNode *node = ImGui::DockBuilderGetCentralNode(dockspace);
    if (node == nullptr) {
      return central;
    }
    central.exists = true;
    central.empty = node->Windows.Size == 0 && node->ChildNodes[0] == nullptr;
    central.min = node->Pos;
    central.max = ImVec2(node->Pos.x + node->Size.x, node->Pos.y + node->Size.y);
    return central;
  }

  bool Dragging() { return ImGui::GetCurrentContext() != nullptr && ImGui::GetCurrentContext()->MovingWindow != nullptr; }

  void DrawCentralHint(ImGuiID dockspace, const char *text) {
    const ImGuiDockNode *node = ImGui::DockBuilderGetCentralNode(dockspace);
    if (node == nullptr || node->HostWindow == nullptr || node->Windows.Size > 0 || node->ChildNodes[0] != nullptr) {
      return;
    }
    const ImVec2 size = ImGui::CalcTextSize(text);
    if (node->Size.x < size.x * 1.5f || node->Size.y < size.y * 3.f) {
      return; // sin sitio, mejor nada que texto cortado
    }
    const ImVec2 position(ImTrunc(node->Pos.x + (node->Size.x - size.x) * 0.5f), ImTrunc(node->Pos.y + (node->Size.y - size.y) * 0.5f));
    node->HostWindow->DrawList->AddText(position, ImGui::GetColorU32(ImGuiCol_TextDisabled), text);
  }

  void SelectTab(const char *window) {
    ImGuiWindow *found = ImGui::FindWindowByName(window);
    if (found == nullptr || found->DockNode == nullptr) {
      return;
    }
    // Sin barra, pasa a ser la primera y se ve ya.
    if (found->DockNode->IsNoTabBar()) {
      Front(*found->DockNode, found);
    }
    // Elige la pestaña ahora y en la próxima actualización.
    found->DockNode->SelectedTabId = found->TabId;
    if (found->DockNode->TabBar != nullptr) {
      found->DockNode->TabBar->NextSelectedTabId = found->TabId;
    }
    // El foco pasa al panel para que ImGui lo mantenga.
    const ImGuiWindow *focused = ImGui::GetCurrentContext()->NavWindow;
    if (focused != nullptr && focused->RootWindow != found && focused->RootWindow != nullptr && focused->RootWindow->DockNode == found->DockNode) {
      ImGui::FocusWindow(found);
    }
  }

  bool TabSelected(const char *window) {
    const ImGuiWindow *found = ImGui::FindWindowByName(window);
    return found != nullptr && (found->DockNode == nullptr || found->DockNode->Windows.Size < 2 || found->DockNode->SelectedTabId == found->TabId);
  }
} // namespace AeEditor::DockLayout
