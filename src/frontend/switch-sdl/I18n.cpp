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

#include <dirent.h>
#include <string.h>

#include <algorithm>
#include <map>

#include <jansson.h>
#include <switch.h>

#include "I18n.h"

namespace I18n
{

typedef std::map<std::string, std::string> Table;

static const char* const Dir = "romfs:/lang";
static Table Chosen, English, Unknown;
static std::string CurrentCode = "en";

static void ReplaceAll(std::string& s, const std::string& from, const std::string& to)
{
    for (size_t p = s.find(from); p != std::string::npos; p = s.find(from, p + to.size()))
        s.replace(p, from.size(), to);
}

// {A}, {ZL}... in the files become the button icons of the system font
static std::string Icons(std::string s)
{
    static const char* const icons[][2] = {
        {"{A}", ""}, {"{B}", ""}, {"{X}", ""}, {"{Y}", ""}, {"{L}", ""}, {"{R}", ""},
        {"{ZL}", ""}, {"{ZR}", ""}, {"{PLUS}", ""}, {"{MINUS}", ""}, {"{DPAD}", ""},
        {"{UP}", ""}, {"{DPAD_LR}", ""}, {"{LSTICK}", ""}, {"{RSTICK}", ""},
    };
    if (s.find('{') != std::string::npos)
        for (auto& i : icons) ReplaceAll(s, i[0], i[1]);
    return s;
}

static bool Load(const std::string& code, Table& t)
{
    t.clear();
    json_error_t error;
    json_t* root = json_load_file((std::string(Dir) + "/" + code + ".json").c_str(), 0, &error);
    if (!root) return false;
    const char* key;
    json_t* value;
    json_object_foreach(root, key, value)
        if (json_is_string(value)) t[key] = Icons(json_string_value(value));
    json_decref(root);
    return true;
}

const std::vector<Language>& Languages()
{
    static std::vector<Language> list;
    static bool done = false;
    if (done) return list;
    done = true;
    if (DIR* d = opendir(Dir))
    {
        while (dirent* e = readdir(d))
        {
            std::string n = e->d_name;
            if (n.size() <= 5 || n.compare(n.size() - 5, 5, ".json") != 0) continue;
            Language l;
            l.Code = n.substr(0, n.size() - 5);
            Table t;
            if (!Load(l.Code, t)) continue;   // broken file: not offered
            l.Name = t.count("language.name") ? t["language.name"] : l.Code;
            list.push_back(l);
        }
        closedir(d);
    }
    std::sort(list.begin(), list.end(), [](const Language& a, const Language& b) { return a.Code < b.Code; });
    return list;
}

static bool Has(const std::string& code)
{
    for (const Language& l : Languages()) if (l.Code == code) return true;
    return false;
}

// the file for the language of the console: same code, else same language ("pt" -> pt-BR), else English
static std::string SystemLanguage()
{
    char code[9] = {};
    if (R_SUCCEEDED(setInitialize()))
    {
        u64 value = 0;
        if (R_SUCCEEDED(setGetSystemLanguage(&value))) memcpy(code, &value, 8);
        setExit();
    }
    std::string s = code;
    if (Has(s)) return s;
    if (s.size() >= 2)
        for (const Language& l : Languages())
            if (l.Code.compare(0, 2, s, 0, 2) == 0) return l.Code;
    return "en";
}

void Select(const std::string& choice)
{
    CurrentCode = Has(choice) ? choice : SystemLanguage();
    Load(CurrentCode, Chosen);
}

void Init(const std::string& choice)
{
    Load("en", English);
    Select(choice);
}

const std::string& Current() { return CurrentCode; }

const std::string& T(const std::string& key)
{
    auto it = Chosen.find(key);
    if (it != Chosen.end()) return it->second;
    it = English.find(key);
    if (it != English.end()) return it->second;
    return Unknown.emplace(key, key).first->second;
}

std::string Tf(const std::string& key, std::initializer_list<std::string> args)
{
    std::string s = T(key);
    int i = 0;
    for (const std::string& a : args) ReplaceAll(s, "{" + std::to_string(i++) + "}", a);
    return s;
}

}
