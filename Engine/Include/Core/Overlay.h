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
  tgui::Group::Ptr group_; // toda la interfaz, con el fondo oscurecido
  tgui::Group::Ptr content_; // la tarjeta, centrada en la interfaz

public:
  Overlay(GuiManager &gui);

  std::optional<OverlaySelection> FetchSelection();

  void SetVisible(bool visible);
  bool IsVisible() const;

private:
  void InitBackground();
  void InitButtons();
};
