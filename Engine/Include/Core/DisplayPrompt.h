#pragma once

#include "Managers/GuiManager.h"

#include <optional>

// Botón que pulsó el jugador en la confirmación de pantalla.
enum class DisplayPromptChoice {
  Keep, // se queda el modo nuevo
  Revert // vuelve el anterior
};

// Ventana que pregunta si se mantiene un cambio de pantalla, con cuenta atrás; mismo estilo que la pausa.
class DisplayPrompt {
private:
  std::optional<DisplayPromptChoice> choice_; // botón pulsado, pendiente de que el motor lo lea
  tgui::Group::Ptr group_; // fondo, tarjeta, textos y botones
  tgui::Label::Ptr countdown_; // texto con los segundos que faltan
  int shownSeconds_ = -1; // último número mostrado: el texto solo se reescribe al cambiar

public:
  explicit DisplayPrompt(GuiManager &gui);

  std::optional<DisplayPromptChoice> FetchChoice(); // devuelve el botón pulsado una sola vez
  void SetVisible(bool visible);
  bool IsVisible() const;
  void SetRemaining(float seconds); // actualiza la cuenta atrás
};
