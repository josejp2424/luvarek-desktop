// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QStandardPaths>
#include <QRegularExpression>
namespace luvarek {
// External themes are data only, never executable plugins. User data takes precedence.
inline QMap<QString,QJsonObject> externalQtThemes(){
 QMap<QString,QJsonObject> out;
 const auto roots=QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
 const QRegularExpression identifier(QStringLiteral("^[a-z0-9][a-z0-9-]{0,63}$"));
 const QRegularExpression color(QStringLiteral("^#[0-9a-fA-F]{6}$"));
 for(const auto& root:roots){QDir dir(root+"/luvarek/themes/qt");
  for(const auto& file:dir.entryList({"*.json"},QDir::Files,QDir::Name)){
   QFile f(dir.filePath(file));if(!f.open(QIODevice::ReadOnly)||f.size()>65536)continue;
   const auto doc=QJsonDocument::fromJson(f.readAll());if(!doc.isObject())continue;
   const auto obj=doc.object();const auto id=obj.value("id").toString(),name=obj.value("name").toString();
   if(obj.value("format").toInt()!=1||!identifier.match(id).hasMatch()||name.trimmed().isEmpty())continue;
   const auto p=obj.value("palette").toObject();bool valid=true;
   for(const auto* key:{"Window","WindowText","Base","Text","Button","ButtonText","Highlight","HighlightedText"})if(!color.match(p.value(key).toString()).hasMatch()){valid=false;break;}
   const auto key=QStringLiteral("external:")+id;if(valid&&!out.contains(key))out.insert(key,obj);
  }
 }return out;
}
inline QJsonObject externalQtTheme(const QString& key){return key.startsWith("external:")?externalQtThemes().value(key):QJsonObject{};}
}
