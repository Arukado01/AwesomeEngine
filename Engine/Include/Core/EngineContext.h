#pragma once

#include <SFML/Graphics/RenderWindow.hpp>

#include "Managers/AudioManager.h"
#include "Managers/ClipboardManager.h"
#include "Managers/CollisionManager.h"
#include "Managers/AnimationManager.h"
#include "Managers/CursorManager.h"
#include "Managers/GuiManager.h"
#include "Managers/InputManager.h"
#include "Managers/ParticleManager.h"
#include "Managers/RandomManager.h"
#include "Managers/RenderManager.h"
#include "Managers/ResourceManager.h"
#include "Managers/SaveManager.h"
#include "Managers/SceneManager.h"
#include "Managers/ScreenshotManager.h"
#include "Managers/TimeManager.h"
#include "Managers/WindowManager.h"

struct EngineContext {
  RandomManager random;
  TimeManager time;
  SaveManager save;
  ClipboardManager clipboard;
  ResourceManager resources;
  AudioManager audio;
  InputManager input;
  AnimationManager animations;
  CollisionManager collisions;
  ParticleManager particles;
  RenderManager renderer;
  ScreenshotManager screenshot;
  CursorManager cursor;
  GuiManager gui;
  SceneManager scenes;
  WindowManager window;

  // ownsWindow en false: la ventana es de un anfitrión y la GUI del juego no se asocia a ella.
  explicit EngineContext(sf::RenderWindow &window, bool ownsWindow = true)
      : screenshot(window), cursor(window, resources, renderer), gui(window, ownsWindow) {}
};
