#pragma once

#include "Managers/GuiManager.h"

#include <optional>

enum class OverlaySelection {
  Resume,
  Restart,
  Menu,
  Quit
};

class Overlay {
private:
  std::optional<OverlaySelection> selection_;
  tgui::Group::Ptr group_; // toda la interfaz: el fondo oscurecido la cubre entera
  tgui::Group::Ptr content_; // la tarjeta, su título y sus botones: del tamaño de diseño, en el centro de la interfaz

public:
  Overlay(GuiManager &gui);

  std::optional<OverlaySelection> FetchSelection();

  void SetVisible(bool visible);
  bool IsVisible() const;

private:
  void InitBackground();
  void InitButtons();
};
