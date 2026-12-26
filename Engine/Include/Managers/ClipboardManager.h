// Copyright (c) 2026 Carlos Cortina

#pragma once

#include <SFML/System/String.hpp>

class ClipboardManager {
public:
  void SetString(const sf::String &text);
  sf::String GetString() const;
};
