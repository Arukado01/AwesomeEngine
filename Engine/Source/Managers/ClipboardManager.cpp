// Copyright (c) 2026 Carlos Cortina

#include "Managers/ClipboardManager.h"
#include <SFML/Window/Clipboard.hpp>

void ClipboardManager::SetString(const sf::String &text) {
  sf::Clipboard::setString(text);
}

sf::String ClipboardManager::GetString() const {
  return sf::Clipboard::getString();
}
