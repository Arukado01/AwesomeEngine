#include "Editor/DockLayout.h"

#include <imgui_internal.h>

#include <algorithm>

namespace AeEditor::DockLayout {
  namespace {
    // Proporciones por defecto sobre lo que deja cada corte.
    constexpr float BOTTOM_RATIO = 0.28f;
    constexpr float LEFT_RATIO = 0.20f;
    constexpr float RIGHT_RATIO = 0.26f;

    bool Uses(std::span<const Assignment> assignments, DockSlot slot) {
      return std::ranges::any_of(assignments, [slot](const Assignment &assignment) { return assignment.slot == slot; });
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

  void BuildDefault(ImGuiID dockspace, ImVec2 size, std::span<const Assignment> assignments) {
    ImGui::DockBuilderRemoveNode(dockspace); // suelta todos los paneles y borra los cortes anteriores
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, size);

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

    for (const Assignment &assignment : assignments) {
      ImGuiID node = 0; // 0 suelta el panel flotante
      switch (assignment.slot) {
      case DockSlot::Center:
        node = center;
        break;
      case DockSlot::Left:
        node = left;
        break;
      case DockSlot::Right:
        node = right;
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
      TabRect(*window, handle);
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
