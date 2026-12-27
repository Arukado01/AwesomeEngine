// Copyright (c) 2026 Carlos Cortina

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
#include "Managers/RenderManager3D.h"
#include "Managers/ResourceManager.h"
#include "Managers/SaveManager.h"
#include "Managers/SceneManager.h"
#include "Managers/ScreenshotManager.h"
#include "Managers/TimeManager.h"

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
  RenderManager3D renderer3D;

  EngineContext(sf::RenderWindow &window)
      : screenshot(window), cursor(window), gui(window) {}
};
