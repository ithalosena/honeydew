/*
    Copyright 2016-2026 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#ifndef SWITCH_PORTRAIT_H
#define SWITCH_PORTRAIT_H

#include <stdlib.h>

#include <map>
#include <string>

// Portrait mode (720x1280): the two DS screens keep the same rectangles in the menus and in the game.
namespace Portrait
{

constexpr int Width = 720, Height = 1280;
// The same margin on the four sides, and between the screens the gap of the DS hinge (about 90 DS pixels), so that
// pictures that go on from one screen into the other line up as on the console
constexpr int Margin = 32;
constexpr int ScreenW = Width - 2 * Margin;      // 656
constexpr int ScreenH = ScreenW * 3 / 4;         // 492
constexpr int TopY = Margin;                     // 32
constexpr int Gap = Height - 2 * Margin - 2 * ScreenH;   // 232 = 90.5 DS pixels
constexpr int MidY = TopY + ScreenH;             // 524: the band between the screens (tabs, notes and hints of the menus)
constexpr int BottomY = MidY + Gap;              // 756
constexpr int TitleY = MidY + 38, TabY = MidY + 32, NoteY = MidY + 98;
constexpr int Border = 4;                        // around each screen
constexpr int Rows = 7, RowH = ScreenH / Rows;   // lists in the bottom screen: 7 rows of 70

// orientation of the interface and of the game (ui.txt menurot=): 1 = 90 degrees (default: left side of the console
// at the bottom), 3 = 270 degrees, 0 = normal (landscape)
inline int Orientation(const std::map<std::string, std::string>& ui)
{
    auto it = ui.find("menurot");
    if (it == ui.end()) return 1;
    int r = atoi(it->second.c_str());
    return r == 1 || r == 3 ? r : 0;
}

}

#endif
