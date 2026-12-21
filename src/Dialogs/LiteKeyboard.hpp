// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "TextEntry.hpp"

/**
 * Let the pilot type a text on the on-screen keyboard of the XCSoar
 * Lite pages: rounded keys, the text in a large field, one "OK"
 * button.  Devices without a touch screen, and pilots who chose
 * another text input style, get TextEntryDialog() instead.
 *
 * @param text the initial text, and the result
 * @param size the size of the @p text buffer, including the null
 * terminator
 * @param caption the label of the text field
 * @param ac greys out the keys of characters that cannot follow
 * the text typed so far, e.g. while searching a waypoint name
 * @return true if the pilot confirmed the text
 */
bool
LiteTextEntry(char *text, size_t size, const char *caption,
              AllowedCharacters ac=AllowedCharacters()) noexcept;

template<size_t N>
static inline bool
LiteTextEntry(BasicStringBuffer<char, N> &text, const char *caption,
              AllowedCharacters ac=AllowedCharacters()) noexcept
{
  return LiteTextEntry(text.data(), text.capacity(), caption,
                       std::move(ac));
}
