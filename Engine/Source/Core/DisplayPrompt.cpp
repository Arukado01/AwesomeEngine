#include "Core/DisplayPrompt.h"

#include "Core/EngineConfig.h"

#include <cmath>
#include <string>
#include <utility>

DisplayPrompt::DisplayPrompt(GuiManager &gui) {
  group_ = tgui::Group::create();
  group_->setVisible(false);

  auto background = tgui::Panel::create();
  background->getRenderer()->setBackgroundColor({0, 0, 0, 200});
  background->getRenderer()->setRoundedBorderRadius(0); // sin las esquinas redondeadas del tema: oscurece la interfaz entera, de borde a borde
  background->getRenderer()->setBorders(0); // ni el borde gris de un píxel que el tema da a todo widget (Borders y BorderColor globales)

  // Misma tarjeta que el menú de pausa: fondo azul muy oscuro con borde lavanda.
  auto card = tgui::Panel::create();
  card->getRenderer()->setBackgroundColor({18, 23, 37, 235});
  card->getRenderer()->setBorderColor({150, 150, 225});
  card->getRenderer()->setBorders(2);
  card->setSize("60%", "40%");
  card->setPosition("20%", "30%");

  auto title = tgui::Label::create("PANTALLA");
  title->setTextSize(34);
  title->getRenderer()->setTextColor({235, 240, 250});
  title->setHorizontalAlignment(tgui::HorizontalAlignment::Center);
  title->setPosition("20%", "33%");
  title->setSize("60%", "8%");

  countdown_ = tgui::Label::create();
  countdown_->setTextSize(22);
  countdown_->getRenderer()->setTextColor({235, 240, 250});
  countdown_->setHorizontalAlignment(tgui::HorizontalAlignment::Center);
  countdown_->setPosition("20%", "43%");
  countdown_->setSize("60%", "6%");

  auto hint = tgui::Label::create("Enter: mantener   Esc: revertir");
  hint->setTextSize(18);
  hint->getRenderer()->setTextColor({150, 150, 225});
  hint->setHorizontalAlignment(tgui::HorizontalAlignment::Center);
  hint->setPosition("20%", "50%");
  hint->setSize("60%", "6%");

  group_->add(background);
  // Los porcentajes de la tarjeta son del diseño: si la escena extiende la interfaz, queda en su centro, con su tamaño (R67).
  content_ = AddCenteredGroup(group_, sf::Vector2f(gConfig.windowSize));
  content_->add(card);
  content_->add(title);
  content_->add(countdown_);
  content_->add(hint);

  // Un botón por opción, con el estilo de los botones de la pausa.
  const std::pair<const char *, DisplayPromptChoice> options[] = {{"Mantener", DisplayPromptChoice::Keep},
                                                                  {"Revertir", DisplayPromptChoice::Revert}};
  int column = 0;
  for (const auto &[text, choice] : options) {
    auto button = tgui::Button::create(text);
    button->setTextSize(26);
    auto renderer = button->getRenderer();
    renderer->setBackgroundColor({28, 34, 66});
    renderer->setBackgroundColorHover({40, 48, 90});
    renderer->setBorderColor({150, 150, 225, 90});
    renderer->setBorders(1);
    renderer->setTextColor({235, 240, 250});
    renderer->setTextColorHover(tgui::Color::Cyan);
    button->setPosition(tgui::Layout(std::to_string(24 + column++ * 28) + "%"), "58%");
    button->setSize("24%", "9%");
    button->onPress([this, choice] { choice_ = choice; }); // cada botón guarda su propia opción
    content_->add(button);
  }

  gui.Add(group_);
}

std::optional<DisplayPromptChoice> DisplayPrompt::FetchChoice() { return std::exchange(choice_, std::nullopt); }

void DisplayPrompt::SetVisible(bool visible) {
  group_->setVisible(visible);
  if (!visible) {
    choice_.reset(); // un clic tardío no debe aplicarse a la siguiente confirmación
    shownSeconds_ = -1;
  }
}

bool DisplayPrompt::IsVisible() const { return group_->isVisible(); }

void DisplayPrompt::SetRemaining(float seconds) {
  const int whole = static_cast<int>(std::ceil(std::max(seconds, 0.f)));
  if (whole != shownSeconds_) {
    shownSeconds_ = whole;
    countdown_->setText("Se revierte en " + std::to_string(whole) + " s");
  }
}
