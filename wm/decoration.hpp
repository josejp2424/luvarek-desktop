// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "engine.hpp"
namespace luvarek
{
struct DecorationTheme;
// The built-in (vector) title bar.
std::vector<uint32_t> renderDecoration(const Engine::Decoration &);
// 0.1.4-44: the title bar of a decoration theme (decorations.hpp); the built-in one when
// theme is null. Both return opaque RGB888 pixels, row-major, for the X11 upload.
std::vector<uint32_t> renderDecoration(const Engine::Decoration &, const DecorationTheme *theme);
// The decoration geometry of a theme (button slot, margin, order) applied to d.
void applyDecorationGeometry(Engine::Decoration &d, const DecorationTheme *theme);
} // namespace luvarek
