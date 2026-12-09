#include "Managers/GuiManager.h"

#include "Utils/InputBindings.h"

GuiManager::GuiManager(sf::RenderWindow &window, bool attachWindow)
    : window_(window) {
  if (attachWindow) {
    gui_.setWindow(window); // lo mismo que construir la GUI con la ventana: así lo hace el juego independiente
  } else {
    gui_.setTarget(static_cast<sf::RenderTarget &>(window)); // sin asociarla, TGUI no cambia el cursor del anfitrión
  }
  tgui::Theme::setDefault("Content/Themes/Dark.txt");

  gui_.setTabKeyUsageEnabled(true);
  gui_.setFont("Content/Fonts/Relidux.otf");
}

void GuiManager::ProcessEvent(const sf::Event &event) {
  event.visit([this](const auto &type) {
    this->HandleEvent(type);
    this->gui_.handleEvent(type);
  });
}

void GuiManager::Render() { gui_.draw(); }

// TGUI vuelve a leer el tamaño de su destino al cambiarlo; la vista guardada se invalida para que el siguiente frame la aplique.
void GuiManager::SetTarget(sf::RenderTarget &target) {
  gui_.setTarget(target);
  viewport_ = {{-1.f, -1.f}, {-1.f, -1.f}};
  world_ = {{-1.f, -1.f}, {-1.f, -1.f}};
}

void GuiManager::SetEventOrigin(sf::Vector2i origin) { eventOrigin_ = origin; }

void GuiManager::Add(const tgui::Widget::Ptr &widget) { gui_.add(widget); }

void GuiManager::Remove(const tgui::Widget::Ptr &widget) {
  gui_.remove(widget);
}

/* La GUI comparte la geometría de la escena: dibuja y recibe el ratón dentro
   del área de contenido, con las coordenadas de diseño (0,0,windowSize). Así
   los widgets guardan sus proporciones sin importar el tamaño de la ventana. */
void GuiManager::UpdateView(const sf::View &view) {
  const sf::FloatRect viewport = view.getViewport();
  const sf::FloatRect world(view.getCenter() - view.getSize() / 2.f,
                            view.getSize());

  if (viewport == viewport_ && world == world_) {
    return; // Sin cambios: evita recalcular el layout cada frame
  }
  viewport_ = viewport;
  world_ = world;

  gui_.setRelativeViewport({viewport.position.x, viewport.position.y,
                            viewport.size.x, viewport.size.y}); // Región del área de contenido en la ventana
  gui_.setAbsoluteView({world.position.x, world.position.y,
                        world.size.x, world.size.y}); // Coordenadas de diseño dentro de esa región
}

// La posición sigue al tamaño del padre: si la interfaz cambia de tamaño, el grupo vuelve al centro sin rehacer nada.
tgui::Group::Ptr AddCenteredGroup(const tgui::Group::Ptr &parent, sf::Vector2f size) {
  auto group = tgui::Group::create({size.x, size.y});
  group->setPosition({(tgui::bindWidth(parent) - size.x) / 2.f, (tgui::bindHeight(parent) - size.y) / 2.f});
  parent->add(group);
  return group;
}

// El clic sintético del mando usa la posición real del ratón, trasladada como los eventos del ratón que recibe TGUI.
void GuiManager::HandleEvent(const sf::Event::JoystickButtonPressed &joystick) {
  if (Input::HardwareToLogical(joystick.button, joystick.joystickId) ==
      GamepadButton::South) {
    gui_.handleEvent(
        sf::Event::MouseButtonPressed{{}, sf::Mouse::getPosition(window_) - eventOrigin_});
  }
}

void GuiManager::HandleEvent(
    const sf::Event::JoystickButtonReleased &joystick) {
  if (Input::HardwareToLogical(joystick.button, joystick.joystickId) ==
      GamepadButton::South) {
    gui_.handleEvent(
        sf::Event::MouseButtonReleased{{}, sf::Mouse::getPosition(window_) - eventOrigin_});
  }
}
