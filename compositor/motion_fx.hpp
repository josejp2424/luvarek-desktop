// SPDX-License-Identifier: GPL-3.0-or-later
// Original Luvarek motion parameters. Geometry is evaluated in our GLSL vertex shader.
#pragma once
#include <algorithm>
#include <string_view>
namespace luvarek_motion {
enum class Style { fade=0, zoom=1, slide=2, fold=3, magic=4 };
inline constexpr bool valid(std::string_view s){return s=="fade"||s=="zoom"||s=="slide"||s=="fold"||s=="magic";}
inline constexpr Style style(std::string_view s){return s=="zoom"?Style::zoom:s=="slide"?Style::slide:s=="fold"?Style::fold:s=="magic"?Style::magic:Style::fade;}
struct Pose { Style style=Style::fade; float amount=0; bool active() const {return style!=Style::fade&&amount>0.001f;} };
inline Pose pose(Style style,double visible){return {style,float(1.-std::clamp(visible,0.,1.))};}
}
