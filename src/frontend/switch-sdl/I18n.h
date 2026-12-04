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

#ifndef SWITCH_I18N_H
#define SWITCH_I18N_H

#include <initializer_list>
#include <string>
#include <vector>

// Texts of the interface, one JSON file per language in romfs/lang/ (see LANGUAGES.md).
// A key missing in the chosen language is taken from English; missing there too, the key itself is returned.
namespace I18n
{

struct Language
{
    std::string Code;   // file name without ".json": "pt-BR", "en", "fr"
    std::string Name;   // key "language.name" of the file
};

// choice: a language code, "auto" or "" (the language of the console). Needs romfsInit().
void Init(const std::string& choice);
void Select(const std::string& choice);
const std::vector<Language>& Languages();
const std::string& Current();   // code of the language in use

// the text of a key. The reference is valid until the next Select()
const std::string& T(const std::string& key);
// same, with {0}, {1}... replaced by the arguments
std::string Tf(const std::string& key, std::initializer_list<std::string> args);

}

#endif
