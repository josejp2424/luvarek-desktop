// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QColor>
#include <QPalette>
#include <QSettings>
#include <array>
#include <cstddef>
namespace luvarek {
// Empty/invalid values mean automatic. Keep old appearance for existing installations.
inline constexpr std::array<const char*,8> widgetColorKeys = {
 "TextColor", "ClockColor", "DateColor", "WeatherColor", "CpuColor", "RamColor", "BackgroundColor", "DividerColor"};
struct WidgetColors {
 std::array<QColor,8> custom{};
 static WidgetColors read(const QSettings& s) {
  WidgetColors c; for(std::size_t i=0;i<c.custom.size();++i) c.custom[i]=QColor(s.value(QStringLiteral("Widgets/")+QLatin1String(widgetColorKeys[i])).toString()); return c;
 }
 void save(QSettings& s) const {
  for(std::size_t i=0;i<custom.size();++i){const auto k=QStringLiteral("Widgets/")+QLatin1String(widgetColorKeys[i]);if(custom[i].isValid())s.setValue(k,custom[i].name());else s.remove(k);}
 }
 QColor color(std::size_t i,const QPalette& p,bool transparent) const {
  if(custom[i].isValid())return custom[i];
  const QColor fg=custom[0].isValid()?custom[0]:(transparent?QColor("#eef3f9"):p.color(QPalette::WindowText));
  if(i==4||i==5)return transparent?QColor("#a1c124"):p.color(QPalette::Highlight);
  if(i==6)return p.color(QPalette::Window);
  if(i==7)return QColor(fg.red(),fg.green(),fg.blue(),90);
  return fg;
 }
};
}
