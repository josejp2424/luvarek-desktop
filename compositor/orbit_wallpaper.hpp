// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <vector>
struct OrbitWallpaperImage { int width=0,height=0; std::vector<unsigned char> rgba; };
// Returns true only when the configured image changes (or force is set, e.g. after the
// GL renderer was recreated); an empty image requests X11 fallback.
bool readOrbitWallpaper(OrbitWallpaperImage& image,bool force=false);
