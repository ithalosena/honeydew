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

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <dirent.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

#include <switch.h>

#include "Controls.h"
#include "I18n.h"
#include "Layout.h"
#include "Portrait.h"
#include "RomInfo.h"
#include "Ui.h"
#include "UiHome.h"
#include "BuildStamp.h"

using namespace Ui;
using I18n::T;
using I18n::Tf;

KeyValues ReadKeyValues(const std::string& path)
{
    KeyValues kv;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return kv;
    char line[1024];
    while (fgets(line, sizeof(line), f))
    {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        size_t eq = s.find('=');
        if (eq != std::string::npos) kv[s.substr(0, eq)] = s.substr(eq + 1);
    }
    fclose(f);
    return kv;
}

bool WriteKeyValues(const std::string& path, const KeyValues& kv)
{
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    for (auto& p : kv) fprintf(f, "%s=%s\n", p.first.c_str(), p.second.c_str());
    return fclose(f) == 0;
}

static std::string LowerCase(std::string s)
{
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

static std::string StripExt(const std::string& name)
{
    size_t dot = name.find_last_of('.');
    return dot == std::string::npos ? name : name.substr(0, dot);
}

static std::string BaseName(const std::string& path)
{
    size_t sl = path.find_last_of('/');
    return sl == std::string::npos ? path : path.substr(sl + 1);
}

static bool IsFile(const std::string& path)
{
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// ---- settings: the same rows for the general settings (ui.txt) and the settings of one game (<rom>.ui) ----
struct Choice { const char* Value; const char* Label; };
struct SettingDef { const char* Key; const char* Label; std::vector<Choice> Choices; const char* Default; };

static const SettingDef* FindDef(const char* key);

static const std::vector<SettingDef>& Defs()
{
    static const std::vector<SettingDef> defs = {
        // labels are translation keys (a label without a translation, like "8", is shown as is)
        {"layout", "setting.layout", {{"0", "layout.vertical"}, {"1", "layout.horizontal"}, {"2", "layout.hybrid"}}, "0"},
        {"sizing", "setting.sizing", {{"0", "sizing.even"}, {"1", "sizing.top"}, {"2", "sizing.bottom"}, {"3", "sizing.toponly"}, {"4", "sizing.bottomonly"}}, "0"},
        {"swap", "setting.swap", {{"0", "no"}, {"1", "yes"}}, "0"},
        {"rotation", "setting.rotation", {{"0", "rotation.normal"}, {"1", "rotation.book90"}, {"3", "rotation.book270"}}, "0"},
        {"intscale", "setting.intscale", {{"0", "scale.fit"}, {"1", "scale.integer"}}, "0"},
        {"gap", "setting.gap", {{"0", "0"}, {"8", "8"}, {"16", "16"}, {"32", "32"}, {"64", "64"}}, "0"},
        {"autotop", "setting.autotop", {{"1", "yes"}, {"0", "no"}}, "1"},
        {"gpu", "setting.gpu", {{"1", "gpu.gles"}, {"0", "gpu.software"}}, "1"},
        {"gpuscale", "setting.gpuscale", {{"1", "1x"}, {"2", "2x"}, {"3", "3x"}}, "2"},
        {"threaded", "setting.threaded", {{"1", "yes"}, {"0", "no"}}, "1"},
        {"cpu", "setting.cpu", {{"0", "cpu.auto"}, {"1020", "1020 MHz"}, {"1224", "1224 MHz"}, {"1581", "1581 MHz"}, {"1785", "1785 MHz"}}, "0"},
        {"filter", "setting.filter", {{"0", "filter.sharp"}, {"1", "filter.smooth"}}, "0"},
        {"showfps", "setting.showfps", {{"0", "no"}, {"1", "yes"}}, "0"},
        {"layoutkeys", "setting.layoutkeys", {{"1", "on"}, {"0", "off"}}, "1"},
    };
    return defs;
}

static const SettingDef* FindDef(const char* key)
{
    for (const SettingDef& d : Defs())
        if (!strcmp(d.Key, key)) return &d;
    return nullptr;
}

// value of a setting: kv, else the fallback (general settings), else the default
static std::string Value(const KeyValues& kv, const KeyValues* fallback, const SettingDef& d)
{
    auto it = kv.find(d.Key);
    if (it != kv.end()) return it->second;
    if (fallback && (it = fallback->find(d.Key)) != fallback->end()) return it->second;
    return d.Default;
}

static void AddSetting(std::vector<Item>& items, KeyValues& kv, const KeyValues* fallback, const char* key,
                       const std::function<void()>& changed, const char* label = nullptr)
{
    const SettingDef* d = FindDef(key);
    std::string v = Value(kv, fallback, *d);
    int idx = 0;
    for (size_t i = 0; i < d->Choices.size(); i++)
        if (v == d->Choices[i].Value) idx = (int)i;
    items.push_back({T(label ? label : d->Label), T(d->Choices[idx].Label), [&kv, d, idx, changed](int dir, bool) {
        int n = (int)d->Choices.size();
        kv[d->Key] = d->Choices[(idx + (dir < 0 ? n - 1 : 1)) % n].Value;
        changed();
    }});
}

static std::vector<Item> SettingItems(KeyValues& kv, const KeyValues* fallback, bool general, const std::function<void()>& changed, bool portrait)
{
    std::vector<Item> items;
    auto header = [&](const char* t) { Item it; it.Label = T(t); it.Header = true; items.push_back(it); };
    header("header.screens");
    AddSetting(items, kv, fallback, "layout", changed);
    bool hybrid = Value(kv, fallback, *FindDef("layout")) == "2";
    if (portrait)
    {
        // fixed positions: only the order of the screens can be chosen
        items.pop_back();
        AddSetting(items, kv, fallback, "swap", changed);
    }
    else if (hybrid)
    {
        // hybrid: "swap" chooses the big screen
        const SettingDef* d = FindDef("swap");
        bool bottom = Value(kv, fallback, *d) == "1";
        items.push_back({T("bigscreen"), T(bottom ? "screen.bottom" : "screen.top"), [&kv, bottom, changed](int, bool) { kv["swap"] = bottom ? "0" : "1"; changed(); }});
    }
    else
    {
        AddSetting(items, kv, fallback, "sizing", changed);
        AddSetting(items, kv, fallback, "swap", changed);
    }
    if (!portrait)
    {
        AddSetting(items, kv, fallback, "rotation", changed);
        AddSetting(items, kv, fallback, "intscale", changed);
        AddSetting(items, kv, fallback, "gap", changed);
        AddSetting(items, kv, fallback, "autotop", changed);
    }
    header("header.rendering");
    AddSetting(items, kv, fallback, "gpu", changed);
    AddSetting(items, kv, fallback, "gpuscale", changed);
    AddSetting(items, kv, fallback, "threaded", changed);
    header("header.cpu");
    AddSetting(items, kv, fallback, "cpu", changed);
    if (general)
    {
        header("header.display");
        AddSetting(items, kv, fallback, "filter", changed);
        AddSetting(items, kv, fallback, "showfps", changed);
        if (!portrait) AddSetting(items, kv, fallback, "layoutkeys", changed);
    }
    return items;
}

// ---- game lists ----
struct Entry
{
    std::string Path, Name;
    std::string Title, Subtitle, Code;   // from the library cache (before the ROM is read)
    bool Favorite = false;
    bool Dir = false, Up = false;
    bool Loaded = false;
    bool HasGameSettings = false;
    std::shared_ptr<RomInfo> Info;
};

// language of the titles read from the ROM banners
static int BannerLanguage() { return atoi(T("rom.bannerLanguage").c_str()); }

static void LoadInfo(Entry& e, const std::string& configDir)
{
    if (e.Loaded || e.Dir) return;
    e.Loaded = true;
    e.Info = std::make_shared<RomInfo>();
    ReadRomInfo(e.Path, *e.Info, BannerLanguage());
    e.HasGameSettings = IsFile(configDir + "/" + StripExt(BaseName(e.Path)) + ".ui");
}

static std::vector<Entry> ListDir(const std::string& dir)
{
    std::vector<Entry> dirs, files;
    auto join = [&](const std::string& n) { return dir.back() == '/' ? dir + n : dir + "/" + n; };
    if (DIR* d = opendir(dir.c_str()))
    {
        while (dirent* e = readdir(d))
        {
            std::string n = e->d_name;
            if (n.empty() || n[0] == '.') continue;
            struct stat st;
            bool isDir = e->d_type == DT_DIR || (e->d_type == DT_UNKNOWN && stat(join(n).c_str(), &st) == 0 && S_ISDIR(st.st_mode));
            Entry en;
            en.Path = join(n);
            en.Name = n;
            en.Dir = isDir;
            if (isDir) dirs.push_back(en);
            else
            {
                std::string l = LowerCase(n);
                if (l.size() > 4 && (l.compare(l.size() - 4, 4, ".nds") == 0 || l.compare(l.size() - 4, 4, ".srl") == 0 || l.compare(l.size() - 4, 4, ".dsi") == 0))
                    files.push_back(en);
            }
        }
        closedir(d);
    }
    auto byName = [](const Entry& a, const Entry& b) { return LowerCase(a.Name) < LowerCase(b.Name); };
    std::sort(dirs.begin(), dirs.end(), byName);
    std::sort(files.begin(), files.end(), byName);
    std::vector<Entry> out;
    if (dir.size() > 6)
    {
        Entry up;
        up.Name = T("list.parent");
        up.Dir = up.Up = true;
        size_t sl = dir.find_last_of('/');
        up.Path = sl <= 5 ? "sdmc:/" : dir.substr(0, sl);
        out.push_back(up);
    }
    out.insert(out.end(), dirs.begin(), dirs.end());
    out.insert(out.end(), files.begin(), files.end());
    return out;
}

static const int ListX = 30, ListY = 104, ListW = 760, RowH = 90, Rows = 6;

static void DrawFolderIcon(Gfx* g, int x, int y, bool up)
{
    Fill(g, x + 4, y + 10, 26, 10, 0, 160, 190);
    Fill(g, x + 4, y + 16, 56, 38, 0, 200, 235);
    if (up)
    {
        // arrow up: head made of bars getting wider, then the shaft
        for (int i = 0; i < 8; i++)
            Fill(g, x + 31 - i * 2, y + 22 + i * 2, 2 + i * 4, 2, 35, 38, 44);
        Fill(g, x + 29, y + 38, 6, 12, 35, 38, 44);
    }
}

static void DrawGameList(Gfx* g, std::vector<Entry>& list, ListState& st, const std::string& configDir)
{
    int n = (int)list.size();
    st.Sel = std::clamp(st.Sel, 0, std::max(n - 1, 0));
    if (st.Sel < st.Top) st.Top = st.Sel;
    if (st.Sel >= st.Top + Rows) st.Top = st.Sel - Rows + 1;
    st.Top = std::clamp(st.Top, 0, std::max(n - Rows, 0));
    for (int i = 0; i < Rows && st.Top + i < n; i++)
    {
        Entry& e = list[st.Top + i];
        int y = ListY + i * RowH;
        bool sel = st.Top + i == st.Sel;
        if (sel)
        {
            Fill(g, ListX, y + 2, ListW, RowH - 4, 50, 56, 66);
            Fill(g, ListX, y + 2, ListW, 3, 0, 200, 235);
            Fill(g, ListX, y + RowH - 5, ListW, 3, 0, 200, 235);
            Fill(g, ListX, y + 2, 3, RowH - 4, 0, 200, 235);
            Fill(g, ListX + ListW - 3, y + 2, 3, RowH - 4, 0, 200, 235);
        }
        else
            Fill(g, ListX + 16, y + RowH - 1, ListW - 32, 1, 60, 65, 74);
        if (e.Dir)
        {
            DrawFolderIcon(g, ListX + 16, y + 13, e.Up);
            DrawText(g, e.Name, ListX + 100, y + (RowH - 36) / 2, Text, Normal, ListW - 120);
            continue;
        }
        LoadInfo(e, configDir);
        if (e.Info->HasIcon) DrawIcon(g, e.Path, e.Info->Icon, ListX + 16, y + 13, 64);
        else Fill(g, ListX + 16, y + 13, 64, 64, 60, 65, 74);
        DrawText(g, e.Info->Title, ListX + 100, y + 12, Text, Normal, ListW - 120);
        DrawText(g, e.Info->Subtitle.empty() ? e.Name : e.Info->Subtitle, ListX + 100, y + 50, TextDim, Small, ListW - 120);
    }
    if (n > Rows)
    {
        int h = Rows * RowH;
        Fill(g, ListX + ListW + 8, ListY, 4, h, 60, 65, 74);
        Fill(g, ListX + ListW + 8, ListY + h * st.Top / n, 4, std::max(h * Rows / n, 20), 150, 158, 170);
    }
}

// details of the selected game, on the right
static void DrawDetails(Gfx* g, Entry* e, const std::string& configDir)
{
    const int x = 830, w = 400;
    Fill(g, x - 20, ListY, 1, Rows * RowH, 60, 65, 74);
    if (!e) return;
    if (e->Dir)
    {
        DrawFolderIcon(g, x + 120, ListY + 40, e->Up);
        DrawWrapped(g, e->Up ? T("details.parent") : e->Name, x, ListY + 130, w, Text, Normal, 3);
        return;
    }
    LoadInfo(*e, configDir);
    const RomInfo& r = *e->Info;
    if (r.HasIcon) DrawIcon(g, e->Path, r.Icon, x + 104, ListY + 10, 192);
    else Fill(g, x + 104, ListY + 10, 192, 192, 60, 65, 74);
    int y = ListY + 222;
    y += DrawWrapped(g, r.Title, x, y, w, Text, Big, 2);
    if (!r.Subtitle.empty()) y += DrawWrapped(g, r.Subtitle, x, y + 4, w, TextDim, Small, 2) + 4;
    y += 10;
    DrawText(g, r.FileName, x, y, TextDim, Small, w);
    y += 32;
    std::string s = r.GameCode.empty() ? "" : Tf("details.code", {r.GameCode}) + "   ";
    s += T(e->HasGameSettings ? "details.ownsettings" : (BuiltinSoftware(r.GameCode) ? "details.softdefault" : "details.general"));
    DrawText(g, s, x, y, e->HasGameSettings ? AccentText : TextDim, Small, w);
}

// ---- pages made of one list (profiles, settings of a game): in portrait the list is in the bottom screen and the
// selected row is shown in full in the top screen
struct ListArea { int X, Y, W, Rows, RowH; };
static ListArea PageArea(Gfx* g)
{
    if (g->Rot) return {Portrait::Margin, Portrait::BottomY, Portrait::ScreenW, Portrait::Rows, Portrait::RowH};
    return {ListX, ListY, 1200, 9, 58};
}

static void DrawSelected(Gfx* g, const std::vector<Item>& items, const ListState& st)
{
    if (items.empty()) return;
    const Item& it = items[std::clamp(st.Sel, 0, (int)items.size() - 1)];
    const int cx = Portrait::Width / 2, w = Portrait::ScreenW - 64;
    int y = Portrait::TopY + 150;
    y += DrawWrapped(g, it.Label, cx, y, w, Text, Big, 4, 1) + 24;
    DrawWrapped(g, it.Value, cx, y, w, AccentText, Normal, 4, 1);
}

static void DrawNote(Gfx* g, const std::string& text, SDL_Color c, int landscapeWidth)
{
    if (g->Rot) DrawWrapped(g, text, Portrait::Width / 2, Portrait::NoteY, Portrait::ScreenW, c, Small, 2, 1);
    else DrawText(g, text, 60, 666, c, Small, landscapeWidth);
}

static void DrawPage(Gfx* g, const std::string& title, const std::vector<std::string>& hints, const std::vector<Item>& items, ListState& st)
{
    DrawFrame(g, title, hints);
    const ListArea a = PageArea(g);
    DrawList(g, items, st, a.X, a.Y, a.W, a.Rows, a.RowH);
    if (g->Rot) DrawSelected(g, items, st);
}

static void PageInput(Gfx* g, const std::vector<Item>& items, ListState& st, const Input& in)
{
    const ListArea a = PageArea(g);
    ListInput(items, st, in, a.X, a.Y, a.W, a.Rows, a.RowH);
}

// settings of one game: <rom>.ui, written with every value (like the in-game menu does)
// ---- control profiles: built-in ones, overridden or completed by configDir/controls/<id>.txt ----
static std::vector<ControlProfile> LoadProfiles(const std::string& configDir)
{
    std::vector<ControlProfile> profiles = BuiltinProfiles();
    std::string dir = configDir + "/controls";
    if (DIR* d = opendir(dir.c_str()))
    {
        std::vector<std::string> names;
        while (dirent* e = readdir(d))
        {
            std::string n = e->d_name;
            if (n.size() > 4 && n.compare(n.size() - 4, 4, ".txt") == 0) names.push_back(n);
        }
        closedir(d);
        std::sort(names.begin(), names.end());
        for (const std::string& n : names)
        {
            ControlProfile p;
            p.Id = n.substr(0, n.size() - 4);
            p.Name = p.Id;
            for (const ControlProfile& b : profiles) if (b.Id == p.Id) p = b;
            p.Read(ReadKeyValues(dir + "/" + n));
            bool replaced = false;
            for (ControlProfile& b : profiles) if (b.Id == p.Id) { b = p; replaced = true; }
            if (!replaced) profiles.push_back(p);
        }
    }
    return profiles;
}

static bool SaveProfile(const std::string& configDir, const ControlProfile& p)
{
    std::string dir = configDir + "/controls";
    mkdir(dir.c_str(), 0777);
    FILE* f = fopen((dir + "/" + p.Id + ".txt").c_str(), "w");
    if (!f) return false;
    std::string s = p.Write();
    fwrite(s.data(), 1, s.size(), f);
    return fclose(f) == 0;
}

// built-in profiles are named in the chosen language, the others keep their own name
static std::string ProfileLabel(const ControlProfile& p)
{
    return IsBuiltinProfile(p.Id) ? T("profile." + p.Id) : p.Name;
}

static std::string SwitchButtonLabel(int b)
{
    std::string icon = SwButtonName(b);
    if (icon.empty()) return T("control.none");
    return b == SwLStick || b == SwRStick ? Tf("control.click", {icon}) : icon;
}

static std::string ProfileName(const std::vector<ControlProfile>& profiles, const std::string& id)
{
    for (const ControlProfile& p : profiles) if (p.Id == id) return ProfileLabel(p);
    return T("profile.standard");
}

// editing one profile: each DS button (A then press the Switch button, or left/right), sticks, sensitivity
static void ProfileEditor(Gfx* g, const std::string& configDir, ControlProfile& p, bool& deleted)
{
    ListState st;
    std::string note;
    int capture = -1;   // DS key waiting for a Switch button
    bool done = false;
    while (!done && appletMainLoop())
    {
        auto save = [&]() { note = T(SaveProfile(configDir, p) ? "profile.saved" : "profile.writefail"); };
        std::vector<Item> items;
        auto header = [&](const char* t) { Item it; it.Label = T(t); it.Header = true; items.push_back(it); };
        header("header.dsbuttons");
        static const int order[DsKeyCount] = {DsA, DsB, DsX, DsY, DsL, DsR, DsStart, DsSelect, DsUp, DsDown, DsLeft, DsRight};
        for (int k : order)
            items.push_back({"DS " + T(DsKeyName(k)), capture == k ? T("profile.press") : SwitchButtonLabel(p.Button[k]), [&, k](int dir, bool act) {
                if (act) { capture = k; return; }
                p.Button[k] = (p.Button[k] + 1 + (dir < 0 ? SwButtonCount : 2)) % (SwButtonCount + 1) - 1;   // -1 (none) .. 15
                save();
            }});
        header("header.sticks");
        items.push_back({T("profile.leftstick"), T(p.LeftStickDpad ? "profile.dpad" : "stick.none"), [&](int, bool) { p.LeftStickDpad = !p.LeftStickDpad; save(); }});
        items.push_back({T("profile.rightstick"), T(RightStickName(p.RightStick)), [&](int dir, bool) { p.RightStick = (p.RightStick + (dir < 0 ? RightModeCount - 1 : 1)) % RightModeCount; save(); }});
        items.push_back({T("profile.speed"), std::to_string(p.Sensitivity), [&](int dir, bool) { p.Sensitivity = dir ? std::clamp(p.Sensitivity + dir, 1, 10) : p.Sensitivity % 10 + 1; save(); }});
        items.push_back({T("profile.inverty"), T(p.InvertY ? "yes" : "no"), [&](int, bool) { p.InvertY = !p.InvertY; save(); }});
        if (IsBuiltinProfile(p.Id))
            items.push_back({T("profile.restore"), "", [&](int, bool act) {
                if (!act) return;
                remove((configDir + "/controls/" + p.Id + ".txt").c_str());
                for (const ControlProfile& b : BuiltinProfiles()) if (b.Id == p.Id) p = b;
                note = T("profile.restored");
            }});
        else
            items.push_back({T("profile.delete"), "", [&](int, bool act) {
                if (!act) return;
                remove((configDir + "/controls/" + p.Id + ".txt").c_str());
                deleted = true;
                done = true;
            }});
        items.push_back({T("back"), "", [&](int, bool act) { if (act) done = true; }});

        DrawPage(g, Tf("profile.title", {ProfileLabel(p)}), capture >= 0 ? std::vector<std::string>{Tf("profile.capturehint", {T(DsKeyName(capture))})}
                                                      : std::vector<std::string>{T("profile.hint.choose"), T("hint.lrchange"), T("hint.back")}, items, st);
        DrawNote(g, note.empty() ? T("profile.footer") : note, note.empty() ? TextDim : AccentText, 560);
        GfxPresent(g);
        Trim();
        Input in;
        if (!Poll(in, 100)) continue;
        if (capture >= 0)
        {
            // any Switch button (the left stick counts as the D-pad)
            if (in.Button >= 0 && in.Button < SwButtonCount)
            {
                p.Button[capture] = in.Button;
                capture = -1;
                save();
            }
            continue;
        }
        if (in.Button == BtnB) done = true;
        else PageInput(g, items, st, in);
    }
}

// list of the profiles: edit one, or create a new one (copy of the standard profile)
static void ProfilesPage(Gfx* g, const std::string& configDir)
{
    ListState st;
    bool done = false;
    while (!done && appletMainLoop())
    {
        std::vector<ControlProfile> profiles = LoadProfiles(configDir);
        std::vector<Item> items;
        for (ControlProfile& p : profiles)
            items.push_back({ProfileLabel(p), T(RightStickName(p.RightStick)), [&, id = p.Id](int, bool act) {
                if (!act) return;
                for (ControlProfile& q : profiles)
                    if (q.Id == id)
                    {
                        bool deleted = false;
                        ProfileEditor(g, configDir, q, deleted);
                    }
            }});
        items.push_back({T("profiles.new"), T("profiles.newvalue"), [&](int, bool act) {
            if (!act) return;
            int n = 1;
            for (;;)
            {
                bool used = false;
                for (const ControlProfile& p : profiles) if (p.Id == "custom" + std::to_string(n)) used = true;
                if (!used) break;
                n++;
            }
            ControlProfile p = BuiltinProfiles()[0];
            p.Id = "custom" + std::to_string(n);
            p.Name = Tf("profile.custom", {std::to_string(n)});
            SaveProfile(configDir, p);
            bool deleted = false;
            ProfileEditor(g, configDir, p, deleted);
        }});
        items.push_back({T("back"), "", [&](int, bool act) { if (act) done = true; }});
        DrawPage(g, T("profiles.title"), {T("hint.edit"), T("hint.back")}, items, st);
        DrawNote(g, T("profiles.footer"), TextDim, 700);
        GfxPresent(g);
        Trim();
        Input in;
        if (!Poll(in, 100)) continue;
        if (in.Button == BtnB) done = true;
        else PageInput(g, items, st, in);
    }
}

static void GameSettings(Gfx* g, Entry& e, const std::string& configDir, const KeyValues& general)
{
    LoadInfo(e, configDir);
    const std::string file = configDir + "/" + StripExt(BaseName(e.Path)) + ".ui";
    KeyValues kv = ReadKeyValues(file);
    KeyValues fallback = general;
    if (BuiltinSoftware(e.Info->GameCode)) fallback["gpu"] = "0";
    ListState st;
    std::string note;
    bool done = false;
    while (!done && appletMainLoop())
    {
        auto save = [&]() {
            // every setting of the game, its own value or the general one
            KeyValues out;
            for (const char* k : {"cpu", "threaded", "gpu", "gpuscale", "layout", "sizing", "swap", "rotation", "intscale", "gap", "autotop"})
                out[k] = Value(kv, &fallback, *FindDef(k));
            if (kv.count("controls")) out["controls"] = kv["controls"];
            kv = out;
            note = WriteKeyValues(file, out) ? "" : Tf("write.fail", {file});
            e.HasGameSettings = true;
        };
        std::vector<Item> items = SettingItems(kv, &fallback, false, save, g->Rot != 0);
        {
            // controls: automatic (built-in profile for known games, else the default one) or one profile
            std::vector<ControlProfile> profiles = LoadProfiles(configDir);
            Item h; h.Label = T("header.controls"); h.Header = true; items.push_back(h);
            std::string cur = kv.count("controls") ? kv["controls"] : "";
            std::string autoId = AutoProfileFor(e.Info->Title);
            std::string shown = cur.empty() ? Tf("gamesettings.auto", {ProfileName(profiles, autoId.empty() ? (general.count("controls") ? general.at("controls") : "standard") : autoId)}) : ProfileName(profiles, cur);
            items.push_back({T("gamesettings.profile"), shown, [&, profiles, cur](int dir, bool) {
                // cycle: automatic, then every profile
                int n = (int)profiles.size(), idx = -1;
                for (int i = 0; i < n; i++) if (profiles[i].Id == cur) idx = i;
                idx = ((idx + 1) + (dir < 0 ? n : 1)) % (n + 1) - 1;
                if (idx < 0) kv.erase("controls"); else kv["controls"] = profiles[idx].Id;
                save();
            }});
        }
        Item reset;
        reset.Label = T("gamesettings.reset");
        reset.Do = [&](int, bool act) {
            if (!act) return;
            remove(file.c_str());
            kv.clear();
            e.HasGameSettings = false;
            note = T("gamesettings.resetdone");
        };
        items.push_back(reset);

        DrawPage(g, Tf("gamesettings.title", {e.Info->Title}), {T("hint.change"), T("hint.back")}, items, st);
        if (!note.empty()) DrawNote(g, note, Warn, 700);
        else DrawNote(g, T(e.HasGameSettings ? "details.ownsettings" : "gamesettings.follows"), TextDim, 700);
        GfxPresent(g);
        Trim();
        Input in;
        if (!Poll(in, 100)) continue;
        if (in.Button == BtnB) done = true;
        else PageInput(g, items, st, in);
    }
}

static void DrawHelp(Gfx* g)
{
    static const char* const lines[] = {"help.buttons", "help.touch", "help.stylus", "help.menu", "help.state",
                                        "help.slot", "help.layout", "help.swap", "help.quit", "help.reset"};
    int y = ListY + 6;
    for (const char* l : lines)
    {
        DrawText(g, T(std::string(l) + ".keys"), 60, y, AccentText, Small, 480);
        DrawText(g, T(l), 560, y, Text, Small, 680);
        y += 50;
    }
    DrawWrapped(g, T("help.footer"), 60, y + 10, 1160, TextDim, Small);
}

bool WriteThumb(const std::string& path, const std::vector<unsigned char>& rgba, int w, int h)
{
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    uint16_t dims[2] = {(uint16_t)w, (uint16_t)h};
    bool ok = fwrite("MDTH", 1, 4, f) == 4 && fwrite(dims, 2, 2, f) == 2 && fwrite(rgba.data(), 1, rgba.size(), f) == rgba.size();
    return (fclose(f) == 0) && ok;
}

bool ReadThumb(const std::string& path, std::vector<uint32_t>& rgba, int& w, int& h)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char magic[4];
    uint16_t dims[2];
    bool ok = fread(magic, 1, 4, f) == 4 && !memcmp(magic, "MDTH", 4) && fread(dims, 2, 2, f) == 2 && dims[0] && dims[1] && dims[0] <= 512 && dims[1] <= 512;
    if (ok)
    {
        w = dims[0]; h = dims[1];
        rgba.resize((size_t)w * h);
        ok = fread(rgba.data(), 4, rgba.size(), f) == rgba.size();
    }
    fclose(f);
    return ok;
}

// ---- library: every game of the library folders (and their subfolders), titles cached in library.txt ----
static bool IsRomName(const std::string& n)
{
    std::string l = LowerCase(n);
    return l.size() > 4 && (l.compare(l.size() - 4, 4, ".nds") == 0 || l.compare(l.size() - 4, 4, ".srl") == 0 || l.compare(l.size() - 4, 4, ".dsi") == 0);
}

static void ScanDir(const std::string& dir, int depth, std::vector<std::string>& out)
{
    DIR* d = opendir(dir.c_str());
    if (!d) return;
    std::vector<std::string> subdirs;
    while (dirent* e = readdir(d))
    {
        std::string n = e->d_name;
        if (n.empty() || n[0] == '.') continue;
        std::string p = dir.back() == '/' ? dir + n : dir + "/" + n;
        struct stat st;
        bool isDir = e->d_type == DT_DIR || (e->d_type == DT_UNKNOWN && stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode));
        if (isDir) { if (depth > 0) subdirs.push_back(p); }
        else if (IsRomName(n)) out.push_back(p);
    }
    closedir(d);
    for (const std::string& s : subdirs) ScanDir(s, depth - 1, out);
}

static std::vector<std::string> SplitList(const std::string& s)
{
    std::vector<std::string> out;
    size_t p = 0;
    while (p < s.size())
    {
        size_t q = s.find('|', p);
        if (q == std::string::npos) q = s.size();
        if (q > p) out.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    return out;
}

static std::string JoinList(const std::vector<std::string>& v)
{
    std::string s;
    for (size_t i = 0; i < v.size(); i++) s += (i ? "|" : "") + v[i];
    return s;
}

struct LibCacheEntry { long long Size = 0, MTime = 0; std::string Code, Title, Subtitle; };

static std::map<std::string, LibCacheEntry> ReadLibCache(const std::string& file)
{
    std::map<std::string, LibCacheEntry> m;
    FILE* f = fopen(file.c_str(), "r");
    if (!f) return m;
    char line[2048];
    while (fgets(line, sizeof(line), f))
    {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        std::vector<std::string> col;
        size_t p = 0;
        for (;;)
        {
            size_t q = s.find('\t', p);
            col.push_back(s.substr(p, q == std::string::npos ? std::string::npos : q - p));
            if (q == std::string::npos) break;
            p = q + 1;
        }
        if (col.size() < 6) continue;
        LibCacheEntry e;
        e.Size = atoll(col[1].c_str()); e.MTime = atoll(col[2].c_str());
        e.Code = col[3]; e.Title = col[4]; e.Subtitle = col[5];
        m[col[0]] = e;
    }
    fclose(f);
    return m;
}

static std::string NoTabs(std::string s)
{
    for (auto& c : s) if (c == '\t' || c == '\n') c = ' ';
    return s;
}

// library entries, favourites first, then by title. Titles come from the cache when the file did not change.
static std::vector<Entry> BuildLibrary(const std::vector<std::string>& dirs, const std::string& configDir, const std::vector<std::string>& favs)
{
    const std::string cacheFile = configDir + "/library-" + std::to_string(BannerLanguage()) + ".txt";
    auto cache = ReadLibCache(cacheFile);
    std::vector<std::string> paths;
    for (const std::string& d : dirs) ScanDir(d, 4, paths);
    std::sort(paths.begin(), paths.end());
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
    std::vector<Entry> out;
    std::map<std::string, LibCacheEntry> newCache;
    for (const std::string& p : paths)
    {
        struct stat st;
        if (stat(p.c_str(), &st) != 0) continue;
        Entry e;
        e.Path = p;
        e.Name = BaseName(p);
        auto it = cache.find(p);
        LibCacheEntry ce;
        if (it != cache.end() && it->second.Size == (long long)st.st_size && it->second.MTime == (long long)st.st_mtime)
            ce = it->second;
        else
        {
            RomInfo r;
            ReadRomInfo(p, r, BannerLanguage());
            ce.Size = st.st_size; ce.MTime = st.st_mtime; ce.Code = r.GameCode; ce.Title = NoTabs(r.Title); ce.Subtitle = NoTabs(r.Subtitle);
        }
        newCache[p] = ce;
        e.Title = ce.Title; e.Subtitle = ce.Subtitle; e.Code = ce.Code;
        e.Favorite = std::find(favs.begin(), favs.end(), p) != favs.end();
        out.push_back(e);
    }
    if (FILE* f = fopen(cacheFile.c_str(), "w"))
    {
        for (auto& kv : newCache)
            fprintf(f, "%s\t%lld\t%lld\t%s\t%s\t%s\n", kv.first.c_str(), kv.second.Size, kv.second.MTime, kv.second.Code.c_str(), kv.second.Title.c_str(), kv.second.Subtitle.c_str());
        fclose(f);
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        if (a.Favorite != b.Favorite) return a.Favorite;
        return LowerCase(a.Title) < LowerCase(b.Title);
    });
    return out;
}

// ---- grid ----
static const int GridX = 58, GridY = 100, TileW = 220, TileH = 262, TileGap = 16, GridCols = 5, GridRows = 2;

static void DrawStar(Gfx* g, int x, int y)
{
    // small yellow diamond with a dark outline
    for (int i = 0; i < 9; i++)
    {
        int w = (i < 5 ? i : 8 - i) * 2 + 1;
        Fill(g, x + 8 - w / 2 - 1, y + i * 2 - 1, w + 2, 4, 30, 30, 30);
    }
    for (int i = 0; i < 9; i++)
    {
        int w = (i < 5 ? i : 8 - i) * 2 + 1;
        Fill(g, x + 8 - w / 2, y + i * 2, w, 2, 255, 205, 60);
    }
}

static void DrawGrid(Gfx* g, std::vector<Entry>& list, ListState& st, const std::string& configDir)
{
    int n = (int)list.size();
    st.Sel = std::clamp(st.Sel, 0, std::max(n - 1, 0));
    int selRow = st.Sel / GridCols;
    if (selRow < st.Top) st.Top = selRow;
    if (selRow >= st.Top + GridRows) st.Top = selRow - GridRows + 1;
    int rows = (n + GridCols - 1) / GridCols;
    st.Top = std::clamp(st.Top, 0, std::max(rows - GridRows, 0));
    for (int r = 0; r < GridRows; r++)
        for (int c = 0; c < GridCols; c++)
        {
            int i = (st.Top + r) * GridCols + c;
            if (i >= n) break;
            Entry& e = list[i];
            int x = GridX + c * (TileW + TileGap), y = GridY + r * (TileH + TileGap);
            bool sel = i == st.Sel;
            if (sel)
            {
                Fill(g, x - 4, y - 4, TileW + 8, TileH + 8, 0, 200, 235);
                Fill(g, x, y, TileW, TileH, 58, 64, 75);
            }
            else
                Fill(g, x, y, TileW, TileH, 46, 50, 58);
            LoadInfo(e, configDir);
            if (e.Info->HasIcon) DrawIcon(g, e.Path, e.Info->Icon, x + 46, y + 16, 128);
            else Fill(g, x + 46, y + 16, 128, 128, 60, 65, 74);
            DrawWrapped(g, e.Info->Title, x + 12, y + 156, TileW - 24, sel ? Text : TextDim, Small, 2);
            if (!e.Info->Subtitle.empty())
            {
                std::string pub = e.Info->Subtitle;
                size_t dash = pub.rfind(" - ");
                if (dash != std::string::npos) pub = pub.substr(dash + 3);
                DrawText(g, pub, x + 12, y + 226, TextDim, Small, TileW - 24);
            }
            if (e.Favorite) DrawStar(g, x + TileW - 30, y + 10);
        }
    if (rows > GridRows)
    {
        int h = GridRows * (TileH + TileGap) - TileGap;
        Fill(g, 1252, GridY, 4, h, 60, 65, 74);
        Fill(g, 1252, GridY + h * st.Top / rows, 4, std::max(h * GridRows / rows, 20), 150, 158, 170);
    }
}

// the banner of a game has one to three lines (RomInfo: the first is Title, the others are Subtitle joined by " - "):
// with three, the first two are the name and the last the publisher
static std::string FullName(const std::string& title, const std::string& subtitle)
{
    const size_t last = subtitle.rfind(" - ");
    if (last == std::string::npos) return title;
    std::string middle = subtitle.substr(0, last);
    for (size_t p = middle.find(" - "); p != std::string::npos; p = middle.find(" - ", p)) middle.replace(p, 3, " ");
    return title + " " + middle;
}

static std::string Publisher(const std::string& subtitle)
{
    const size_t last = subtitle.rfind(" - ");
    return last == std::string::npos ? subtitle : subtitle.substr(last + 3);
}

// ---- game page: continue, start without a state, states 1-4 (with their screenshot), settings, favourite ----
static std::string StateFile(const std::string& configDir, const std::string& rom, int slot)
{
    return configDir + "/" + StripExt(BaseName(rom)) + ".ss" + std::to_string(slot);
}

std::string FileDate(const std::string& path)
{
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return "";
    time_t t = st.st_mtime;
    struct tm* tm = localtime(&t);
    char buf[32];
    if (!tm) return "";
    strftime(buf, sizeof(buf), T("format.date").c_str(), tm);
    return buf;
}

// icon of a game (nearest neighbour: sharp pixels), a grey square if the ROM has none
static void DrawBigIcon(Gfx* g, Entry& e, int x, int y, int size)
{
    if (e.Info->HasIcon) DrawIcon(g, e.Path, e.Info->Icon, x, y, size);
    else Fill(g, x, y, size, size, 60, 65, 74);
}

// returns the state to load (-1 none, 0..4) or -3 to go back; favourite / recent changes are applied to the files
static int GamePage(Gfx* g, Entry& e, const std::string& configDir, const KeyValues& general, bool fromRecent,
                    std::vector<std::string>& favs, const std::string& homeFile, KeyValues& home, bool& changed)
{
    LoadInfo(e, configDir);
    ListState st;
    int result = -4;
    while (result == -4 && appletMainLoop())
    {
        struct Action { int Slot; };   // slot of the state shown on the right (-1: none)
        std::vector<Item> items;
        std::vector<int> itemSlot;
        auto add = [&](const std::string& label, const std::string& value, int slot, std::function<void(int, bool)> fn) {
            items.push_back({label, value, fn});
            itemSlot.push_back(slot);
        };
        bool hasAuto = IsFile(StateFile(configDir, e.Path, 0));
        // portrait: A already plays from the library, so "play" comes first and continuing is a choice made here
        if (g->Rot) add(T("game.play"), "", -1, [&](int, bool act) { if (act) result = -1; });
        if (hasAuto)
            add(T(g->Rot ? "game.continueauto" : "game.continue"), FileDate(StateFile(configDir, e.Path, 0)), 0, [&](int, bool act) { if (act) result = 0; });
        if (!g->Rot) add(T(hasAuto ? "game.restart" : "game.play"), "", -1, [&](int, bool act) { if (act) result = -1; });
        for (int s = 1; s <= 4; s++)
        {
            std::string f = StateFile(configDir, e.Path, s);
            if (IsFile(f)) add(Tf("state.load", {std::to_string(s)}), FileDate(f), s, [&, s](int, bool act) { if (act) result = s; });
        }
        add(T("game.settings"), T(e.HasGameSettings ? "game.settings.own" : "game.settings.general"), -1, [&](int, bool act) { if (act) GameSettings(g, e, configDir, general); });
        add(T("game.favorite"), T(e.Favorite ? "yes" : "no"), -1, [&](int, bool) {
            e.Favorite = !e.Favorite;
            favs.erase(std::remove(favs.begin(), favs.end(), e.Path), favs.end());
            if (e.Favorite) favs.push_back(e.Path);
            home["favorites"] = JoinList(favs);
            WriteKeyValues(homeFile, home);
            changed = true;
        });
        if (fromRecent)
            add(T("game.removerecent"), "", -1, [&](int, bool act) {
                if (!act) return;
                std::string rf = configDir + "/recent.txt";
                std::vector<std::string> paths = ReadRecent(rf);
                paths.erase(std::remove(paths.begin(), paths.end(), e.Path), paths.end());
                if (FILE* f = fopen(rf.c_str(), "w")) { for (auto& p : paths) fprintf(f, "%s\n", p.c_str()); fclose(f); }
                changed = true;
                result = -3;
            });
        add(T("back"), "", -1, [&](int, bool act) { if (act) result = -3; });

        if (g->Rot)
        {
            const std::vector<std::string> hints = {T("hint.ok"), T("hint.favorite"), T("hint.settings"), T("hint.back")};
            DrawFrame(g, FullName(e.Info->Title, e.Info->Subtitle), hints);
            DrawList(g, items, st, Portrait::Margin, Portrait::BottomY, Portrait::ScreenW, Portrait::Rows, Portrait::RowH);
            // top screen: the picture of the selected state, else the icon of the game
            const int slot = itemSlot[std::clamp(st.Sel, 0, (int)itemSlot.size() - 1)];
            const int cx = Portrait::Width / 2;
            std::vector<uint32_t> px;
            int tw = 0, th = 0;
            std::string thumb = slot >= 0 ? StateFile(configDir, e.Path, slot) + ".thumb" : "";
            if (slot >= 0 && ReadThumb(thumb, px, tw, th))
            {
                DrawImage(g, thumb + FileDate(thumb), px.data(), tw, th, cx - 128, Portrait::TopY + 30, 256, 384, true);
                DrawText(g, (slot ? Tf("state.name", {std::to_string(slot)}) : T("state.auto")) + "  " + FileDate(thumb), cx, Portrait::TopY + 440, TextDim, Small, Portrait::ScreenW - 32, 1);
            }
            else
            {
                DrawBigIcon(g, e, cx - 96, Portrait::TopY + 90, 192);
                DrawWrapped(g, slot >= 0 ? T("state.oldnoimage") : e.Info->FileName, cx, Portrait::TopY + 330, Portrait::ScreenW - 48, TextDim, Small, 3, 1);
            }
            GfxPresent(g);
            Trim();
            Input in;
            if (!Poll(in, 100)) continue;
            if (in.Button == BtnB) result = -3;
            else if (in.Button == BtnX) { for (size_t i = 0; i < items.size(); i++) if (items[i].Label == T("game.favorite")) items[i].Do(0, true); }
            else if (in.Button == BtnY) GameSettings(g, e, configDir, general);
            else ListInput(items, st, in, Portrait::Margin, Portrait::BottomY, Portrait::ScreenW, Portrait::Rows, Portrait::RowH);
            continue;
        }

        GfxClear(g);
        Fill(g, 0, 0, 1280, 720, 35, 38, 44);
        const RomInfo& r = *e.Info;
        if (r.HasIcon) DrawIcon(g, e.Path, r.Icon, 50, 40, 160);
        else Fill(g, 50, 40, 160, 160, 60, 65, 74);
        int ty = 46;
        ty += DrawWrapped(g, r.Title, 236, ty, 560, Text, Big, 2);
        if (!r.Subtitle.empty()) ty += DrawWrapped(g, r.Subtitle, 236, ty + 2, 560, TextDim, Small, 2);
        DrawText(g, r.FileName, 236, ty + 8, TextDim, Small, 560);
        if (e.Favorite) DrawStar(g, 186, 44);
        DrawList(g, items, st, 30, 226, 760, 7, 56);

        // right: screenshot of the selected state (or of the automatic state)
        int shown = itemSlot.empty() ? -1 : itemSlot[std::clamp(st.Sel, 0, (int)itemSlot.size() - 1)];
        if (shown < 0 && hasAuto) shown = 0;
        Fill(g, 818, 40, 1, 600, 60, 65, 74);
        std::vector<uint32_t> px;
        int tw = 0, th = 0;
        std::string thumb = shown >= 0 ? StateFile(configDir, e.Path, shown) + ".thumb" : "";
        if (shown >= 0 && ReadThumb(thumb, px, tw, th))
        {
            DrawImage(g, thumb + FileDate(thumb), px.data(), tw, th, 924, 50, 256, 384, true);
            DrawText(g, (shown ? Tf("state.name", {std::to_string(shown)}) : T("state.auto")) + "  " + FileDate(thumb), 1052, 446, TextDim, Small, 380, 1);
        }
        else
        {
            Fill(g, 924, 50, 256, 384, 46, 50, 58);
            DrawWrapped(g, T(shown >= 0 ? "state.oldnoimage" : "state.nothing"), 944, 220, 216, TextDim, Small, 3);
        }
        DrawHints(g, {T("hint.ok"), T("hint.favorite"), T("hint.settings"), T("hint.back")});
        GfxPresent(g);
        Trim();

        Input in;
        if (!Poll(in, 100)) continue;
        if (in.Button == BtnB) result = -3;
        else if (in.Button == BtnX) { for (size_t i = 0; i < items.size(); i++) if (items[i].Label == T("game.favorite")) items[i].Do(0, true); }
        else if (in.Button == BtnY) GameSettings(g, e, configDir, general);
        else ListInput(items, st, in, 30, 226, 760, 7, 56);
    }
    return result == -4 ? -3 : result;
}

// ---- first launch: nothing configured and no game found -> offer the folders of the card that hold games ----
// returns the folder chosen ("" = none); browse = the user wants to look for it in the file browser
static std::string Welcome(Gfx* g, bool& browse, bool hideFound)
{
    static const char* const known[] = {"sdmc:/roms/nds", "sdmc:/roms/ds", "sdmc:/roms/nintendo ds", "sdmc:/roms/nintendo_ds", "sdmc:/games/nds", "sdmc:/nds", "sdmc:/roms/NDS", "sdmc:/roms/DS"};
    std::vector<std::pair<std::string, int>> found;
    // FAT is case-insensitive: show the folder with the case it really has on the card
    auto realCase = [](const std::string& p) {
        size_t cut = p.rfind('/');
        std::string parent = p.substr(0, cut), name = LowerCase(p.substr(cut + 1));
        if (parent.back() == ':') parent += "/";
        if (DIR* d = opendir(parent.c_str()))
        {
            while (dirent* e = readdir(d))
                if (LowerCase(e->d_name) == name) { std::string r = parent.back() == '/' ? parent + e->d_name : parent + "/" + e->d_name; closedir(d); return r; }
            closedir(d);
        }
        return p;
    };
    auto add = [&](const std::string& p0) {
        std::string p = realCase(p0);
        for (auto& f : found) if (LowerCase(f.first) == LowerCase(p)) return;
        std::vector<std::string> roms;
        ScanDir(p, 2, roms);
        if (!roms.empty()) found.push_back({p, (int)roms.size()});
    };
    if (!hideFound)   // home.txt welcomefake=1: pretend no game is found (test of the empty card)
    {
        for (const char* k : known) add(k);
        if (found.empty()) add("sdmc:/roms");
    }
    std::string chosen;
    bool later = false;
    browse = false;
    ListState st;
    while (!chosen.size() && !browse && !later && appletMainLoop())
    {
        std::vector<Item> items;
        for (auto& f : found)
            items.push_back({f.first, Tf(f.second > 1 ? "count.games" : "count.game", {std::to_string(f.second)}), [&, p = f.first](int, bool act) { if (act) chosen = p; }});
        items.push_back({T("welcome.search"), "", [&](int, bool act) { if (act) browse = true; }});
        items.push_back({T("welcome.later"), "", [&](int, bool act) { if (act) later = true; }});
        DrawFrame(g, T("welcome.title"), {T("hint.choose"), T("hint.later")});
        // portrait: the explanation in the top screen, the folders in the bottom one
        const int tx = g->Rot ? Portrait::Margin + 20 : 60, tw = g->Rot ? Portrait::ScreenW - 40 : 1160;
        int y = g->Rot ? Portrait::TopY + 20 : 110;
        y += DrawWrapped(g, T("welcome.intro"), tx, y, tw, Text, Normal);
        y += 14;
        if (!found.empty()) y += DrawWrapped(g, T("welcome.found"), tx, y, tw, TextDim, Normal) + 10;
        else y += DrawWrapped(g, T("welcome.notfound"), tx, y, tw, TextDim, Normal) + 10;
        const ListArea a = g->Rot ? PageArea(g) : ListArea {60, y, 1160, std::min(6, (int)((640 - y) / 58)), 58};
        DrawList(g, items, st, a.X, a.Y, a.W, a.Rows, a.RowH);
        GfxPresent(g);
        Trim();
        Input in;
        if (!Poll(in, 100)) continue;
        if (in.Button == BtnB || in.Button == BtnPlus) later = true;
        else ListInput(items, st, in, a.X, a.Y, a.W, a.Rows, a.RowH);
    }
    return chosen;
}

// ---- portrait home screen: highlighted game in the top screen, list in the bottom screen ----
// a name too long for its row: waits 1 s, scrolls to its end, waits 1.5 s and starts again
static void DrawMarquee(Gfx* g, const std::string& key, const std::string& text, int x, int y, int width, bool& moving)
{
    const int over = TextWidth(text, Normal) - width;
    if (over <= 0) { DrawText(g, text, x, y, Text, Normal); return; }
    static std::string current;
    static Uint32 since = 0;
    if (current != key) { current = key; since = SDL_GetTicks(); }
    const int speed = 80;                                    // pixels per second
    const int travel = over * 1000 / speed;                  // ms
    const int t = (int)((SDL_GetTicks() - since) % (Uint32)(1000 + travel + 1500));
    const int offset = t < 1000 ? 0 : std::min((t - 1000) * speed / 1000, over);
    DrawScroll(g, text, x, y, Text, Normal, width, offset);
    moving = true;
}

static void DrawPortraitList(Gfx* g, std::vector<Entry>& list, ListState& st, const std::string& configDir, bool& moving)
{
    using namespace Portrait;
    int n = (int)list.size();
    st.Sel = std::clamp(st.Sel, 0, std::max(n - 1, 0));
    if (st.Sel < st.Top) st.Top = st.Sel;
    if (st.Sel >= st.Top + Portrait::Rows) st.Top = st.Sel - Portrait::Rows + 1;
    st.Top = std::clamp(st.Top, 0, std::max(n - Portrait::Rows, 0));
    for (int i = 0; i < Portrait::Rows && st.Top + i < n; i++)
    {
        Entry& e = list[st.Top + i];
        int y = BottomY + i * Portrait::RowH;
        if (st.Top + i == st.Sel)
        {
            Fill(g, Margin, y, ScreenW, Portrait::RowH, 0, 200, 235);
            Fill(g, Margin + 3, y + 3, ScreenW - 6, Portrait::RowH - 6, 50, 56, 66);
        }
        else
            Fill(g, Margin + 16, y + Portrait::RowH - 1, ScreenW - 32, 1, 60, 65, 74);
        const int ty = y + (Portrait::RowH - 36) / 2;
        if (e.Dir)
        {
            DrawFolderIcon(g, Margin + 10, y + 4, e.Up);
            DrawText(g, e.Name, Margin + 88, ty, Text, Normal, ScreenW - 108);
            continue;
        }
        LoadInfo(e, configDir);
        DrawBigIcon(g, e, Margin + 18, y + 12, 48);
        const std::string name = FullName(e.Info->Title, e.Info->Subtitle);
        if (st.Top + i == st.Sel) DrawMarquee(g, e.Path, name, Margin + 88, ty, ScreenW - 140, moving);
        else DrawText(g, name, Margin + 88, ty, Text, Normal, ScreenW - 140);
        if (e.Favorite) DrawStar(g, Margin + ScreenW - 38, y + 26);
    }
    if (n > Portrait::Rows)
    {
        Fill(g, Margin + ScreenW + 10, BottomY, 4, ScreenH, 60, 65, 74);
        Fill(g, Margin + ScreenW + 10, BottomY + ScreenH * st.Top / n, 4, std::max(ScreenH * Portrait::Rows / n, 20), 150, 158, 170);
    }
}

static void DrawHighlight(Gfx* g, Entry& e, const std::string& configDir, int y)
{
    LoadInfo(e, configDir);
    const int cx = Portrait::Width / 2, w = Portrait::ScreenW - 48;
    DrawBigIcon(g, e, cx - 96, y, 192);
    int ty = y + 214;
    ty += DrawWrapped(g, FullName(e.Info->Title, e.Info->Subtitle), cx, ty, w, Text, Big, 3, 1) + 8;
    DrawWrapped(g, Publisher(e.Info->Subtitle), cx, ty, w, TextDim, Small, 1, 1);
    if (e.Favorite) DrawStar(g, Portrait::Margin + Portrait::ScreenW - 40, Portrait::TopY + 18);
}

// the file browser's top screen: what is selected, the folder, and the button that adds it to the library
static const int PAddY = Portrait::TopY + 400, PAddH = 68;
static void DrawFilesTop(Gfx* g, Entry* sel, const std::string& dir, bool inLibrary, const std::string& configDir)
{
    const int cx = Portrait::Width / 2;
    if (sel && !sel->Dir)
    {
        LoadInfo(*sel, configDir);
        DrawBigIcon(g, *sel, cx - 96, Portrait::TopY + 30, 192);
        DrawWrapped(g, FullName(sel->Info->Title, sel->Info->Subtitle), cx, Portrait::TopY + 244, Portrait::ScreenW - 48, Text, Normal, 2, 1);
    }
    else
        DrawFolderIcon(g, cx - 32, Portrait::TopY + 130, sel && sel->Up);
    DrawText(g, dir, cx, Portrait::TopY + 354, TextDim, Small, Portrait::ScreenW - 32, 1);
    Fill(g, cx - 240, PAddY, 480, PAddH, inLibrary ? 45 : 0, inLibrary ? 52 : 120, inLibrary ? 60 : 150);
    DrawText(g, T(inLibrary ? "folder.added" : "folder.add"), cx, PAddY + 18, Text, Normal, 460, 1);
}

// help: half of the lines in each screen
static void DrawHelpPortrait(Gfx* g)
{
    // no "next layout": portrait has one arrangement
    static const char* const lines[][2] = {{"help.buttons", "help.buttons"}, {"help.touch", "help.touch"}, {"help.stylus", "help.stylus"},
                                           {"help.menu", "help.menu"}, {"help.state", "help.state"}, {"help.slot", "help.slot"},
                                           {"help.swap", "help.swap.portrait"}, {"help.quit", "help.quit"}, {"help.reset", "help.reset"}};
    for (int i = 0; i < 9; i++)
    {
        int y = (i < 5 ? Portrait::TopY : Portrait::BottomY) + 8 + (i % 5) * 96;
        DrawText(g, T(std::string(lines[i][0]) + ".keys"), Portrait::Margin + 16, y, AccentText, Small, Portrait::ScreenW - 32);
        DrawWrapped(g, T(lines[i][1]), Portrait::Margin + 16, y + 28, Portrait::ScreenW - 32, Text, Small, 2);
    }
}

HomeChoice RunHome(Gfx* g, const std::string& configDir, const std::string& startDir, const std::string& version)
{
    const std::string recentFile = configDir + "/recent.txt", homeFile = configDir + "/home.txt", uiFile = configDir + "/ui.txt";
    KeyValues home = ReadKeyValues(homeFile);
    I18n::Select(ReadKeyValues(uiFile)["lang"]);
    g->Rot = TouchRot = Portrait::Orientation(ReadKeyValues(uiFile));
    std::string dir = home.count("dir") && !home["dir"].empty() ? home["dir"] : startDir;
    struct stat st0;
    if (stat(dir.c_str(), &st0) != 0) dir = startDir;
    // library folders: home.txt dirs=a|b; at first, the games folder of config.txt / sdmc:/roms/nds (not the whole card)
    std::vector<std::string> libDirs = home.count("dirs") ? SplitList(home["dirs"]) : std::vector<std::string>();
    if (!home.count("dirs") && startDir != "sdmc:/") libDirs.push_back(startDir);
    std::vector<std::string> favs = SplitList(home["favorites"]);
    bool gridView = !home.count("view") || home["view"] != "list";
    auto saveHome = [&]() { home["dirs"] = JoinList(libDirs); home["favorites"] = JoinList(favs); home["view"] = gridView ? "grid" : "list"; WriteKeyValues(homeFile, home); };

    std::vector<Entry> recent, library, files = ListDir(dir);
    auto loadRecent = [&]() {
        recent.clear();
        for (const std::string& p : ReadRecent(recentFile))
            if (IsFile(p))
            {
                Entry e;
                e.Path = p;
                e.Name = BaseName(p);
                e.Favorite = std::find(favs.begin(), favs.end(), p) != favs.end();
                recent.push_back(e);
            }
    };
    auto loadLibrary = [&]() {
        // first scan of a big folder: say so (titles are read from every ROM once, then cached)
        GfxClear(g);
        Fill(g, 0, 0, g->W(), g->H(), 35, 38, 44);
        DrawText(g, T("library.reading"), g->W() / 2, g->H() / 2 - 20, TextDim, Normal, 0, 1);
        GfxPresent(g);
        library = BuildLibrary(libDirs, configDir, favs);
    };
    loadRecent();
    loadLibrary();
    bool startInFiles = false;
    if (!home.count("dirs") && (!home.count("welcomed") || home.count("welcomefake")) && library.empty() && libDirs.empty())
    {
        bool browse = false;
        std::string chosen = Welcome(g, browse, home.count("welcomefake") && home["welcomefake"] == "1");
        home["welcomed"] = "1";
        if (!chosen.empty()) { libDirs.push_back(chosen); loadLibrary(); }
        startInFiles = browse;
        saveHome();
        ForgetIcons();
    }
    enum { TabRecent, TabLibrary, TabFiles, TabSettings, TabHelp, TabCount };
    int tab = startInFiles ? TabFiles : recent.empty() ? TabLibrary : TabRecent;
    ListState recentSt, libSt, fileSt, settingsSt;
    // portrait: open on the library, with the last game played selected
    if (g->Rot && !startInFiles && !library.empty())
    {
        tab = TabLibrary;
        if (!recent.empty())
            for (int i = 0; i < (int)library.size(); i++) if (library[i].Path == recent[0].Path) libSt.Sel = i;
    }
    // light animations: the tab underline slides, the screen fades in when the home screen opens
    float ulX = -1, ulW = 0;
    const auto openedAt = std::chrono::steady_clock::now();
    // button of the file browser (Y without a controller): adds the folder shown to the library
    const int AddX = 830, AddY = 560, AddW = 400, AddH = 64;
    KeyValues general = ReadKeyValues(uiFile);
    std::string note;

    while (appletMainLoop())
    {
        g->Rot = TouchRot = Portrait::Orientation(general);
        const bool portrait = g->Rot != 0;
        const std::string tabs[TabCount] = {T("tab.recent"), T("tab.library"), T("tab.files"), T("tab.settings"), T("tab.help")};
        
        bool gameTab = tab == TabRecent || tab == TabLibrary || tab == TabFiles;
        std::vector<Entry>& list = tab == TabRecent ? recent : tab == TabLibrary ? library : files;
        ListState& st = tab == TabRecent ? recentSt : tab == TabLibrary ? libSt : fileSt;
        bool grid = !portrait && gridView && tab != TabFiles;
        Entry* sel = (gameTab && !list.empty()) ? &list[std::clamp(st.Sel, 0, (int)list.size() - 1)] : nullptr;

        std::vector<std::string> hints;
        if (gameTab && sel)
        {
            hints.push_back(T(sel->Dir ? "hint.open" : portrait ? "hint.play" : "hint.choose"));
            if (!sel->Dir && portrait) hints.push_back(T("hint.options"));
            if (!sel->Dir) hints.push_back(T("hint.favorite"));
        }
        if (tab == TabFiles) hints.push_back(T(portrait ? "hint.addfolder.minus" : "hint.addfolder"));
        if (tab == TabFiles && dir.size() > 6) hints.push_back(T("hint.parent"));
        if (tab == TabSettings) hints.push_back(T("hint.change"));
        hints.push_back(T("hint.tab"));
        hints.push_back(T("hint.quit"));

        GfxClear(g);
        int tabX[TabCount], tabW[TabCount], tabsWidth = 0;
        if (portrait)
        {
            DrawScreenFrames(g);
            DrawText(g, "build " BUILD_STAMP, Portrait::Margin, 2, TextDim, Small);   // which build is being tested
        }
        else
        {
            Fill(g, 0, 0, 1280, 720, 35, 38, 44);
            DrawText(g, "build " BUILD_STAMP, 44, 2, TextDim, Small);
            DrawText(g, "Honeydew", 44, 26, Text, Big);
            DrawText(g, version, 44 + TextWidth("Honeydew", Big) + 10, 40, TextDim, Small);
        }
        // tabs: right of the title; in portrait centred between the screens, closer together if they do not fit
        for (int i = 0; i < TabCount; i++) tabsWidth += TextWidth(tabs[i], Normal);
        const int pad = portrait ? std::clamp((Portrait::ScreenW - tabsWidth) / TabCount, 8, 36) : 30;
        int tx = portrait ? (Portrait::Width - tabsWidth - pad * TabCount) / 2 : 1250 - tabsWidth - pad * TabCount;
        for (int i = 0; i < TabCount; i++)
        {
            tabW[i] = TextWidth(tabs[i], Normal) + pad;
            tabX[i] = tx;
            tx += tabW[i];
        }
        const int tabY = portrait ? Portrait::TabY : 30, lineY = portrait ? Portrait::TabY + 44 : 76;
        bool animating = false;
        for (int i = 0; i < TabCount; i++)
        {
            DrawText(g, tabs[i], tabX[i] + pad / 2, tabY, i == tab ? AccentText : TextDim, Normal);
            if (i == tab)
            {
                float tx0 = (float)tabX[i] + pad / 4, tw0 = (float)tabW[i] - pad / 2;
                if (ulX < 0) { ulX = tx0; ulW = tw0; }
                ulX += (tx0 - ulX) * 0.35f; ulW += (tw0 - ulW) * 0.35f;
                if (std::fabs(tx0 - ulX) < 1 && std::fabs(tw0 - ulW) < 1) { ulX = tx0; ulW = tw0; }
                else animating = true;
                Fill(g, (int)ulX, lineY, (int)ulW, 4, 0, 200, 235);
            }
        }
        if (!portrait)
        {
            Fill(g, 30, 88, 1220, 1, 90, 96, 106);
            Fill(g, 30, 646, 1220, 1, 90, 96, 106);
        }

        std::vector<Item> settingItems;
        std::string footer;
        if (gameTab)
        {
            if (list.empty())
                DrawWrapped(g, T(tab == TabRecent ? "empty.recent" : tab == TabLibrary ? (libDirs.empty() ? "empty.nolibrary" : "empty.library") : "empty.folder"),
                            portrait ? Portrait::Margin + 24 : 80, portrait ? Portrait::BottomY + 24 : 140, portrait ? Portrait::ScreenW - 48 : 1100, TextDim, Normal);
            if (portrait)
            {
                DrawPortraitList(g, list, st, configDir, animating);
                if (tab == TabFiles) DrawFilesTop(g, sel, dir, std::find(libDirs.begin(), libDirs.end(), dir) != libDirs.end(), configDir);
                else if (sel) DrawHighlight(g, *sel, configDir, Portrait::TopY + 40);
            }
            else if (grid) DrawGrid(g, list, st, configDir);
            else
            {
                DrawGameList(g, list, st, configDir);
                DrawDetails(g, sel, configDir);
            }
            footer = tab == TabFiles ? dir : tab == TabLibrary ? Tf("footer.library", {std::to_string(library.size())}) : Tf("footer.recent", {std::to_string(recent.size())});
        }
        else if (tab == TabSettings)
        {
            auto save = [&]() { note = WriteKeyValues(uiFile, general) ? T("settings.saved") : Tf("write.fail", {uiFile}); };
            Item h; h.Label = T("header.general"); h.Header = true; settingItems.push_back(h);
            if (!portrait)   // portrait: list only (covers come later)
                settingItems.push_back({T("settings.view"), T(gridView ? "view.grid" : "view.list"), [&](int, bool) { gridView = !gridView; saveHome(); }});
            settingItems.push_back({T("settings.menurot"), g->Rot == 1 ? "90°" : g->Rot == 3 ? "270°" : T("rotation.normal"), [&, save](int, bool) {
                int next = g->Rot == 0 ? 1 : g->Rot == 1 ? 3 : 0;   // 0 -> 1 -> 3 -> 0
                general["menurot"] = std::to_string(next);
                save();
            }});
            {
                // language: automatic (the one of the console), then every file of romfs:/lang
                std::string cur = general.count("lang") ? general["lang"] : "auto";
                std::string shown;
                for (const I18n::Language& l : I18n::Languages()) if (l.Code == I18n::Current()) shown = l.Name;
                if (cur == "auto") shown = Tf("language.auto", {shown});
                settingItems.push_back({T("settings.language"), shown, [&, save, cur](int step, bool) {
                    std::vector<std::string> codes = {"auto"};
                    for (const I18n::Language& l : I18n::Languages()) codes.push_back(l.Code);
                    int n = (int)codes.size(), idx = 0;
                    for (int i = 0; i < n; i++) if (codes[i] == cur) idx = i;
                    general["lang"] = codes[(idx + (step < 0 ? n - 1 : 1)) % n];
                    I18n::Select(general["lang"]);
                    save();
                    // titles and folder names depend on the language
                    loadRecent();
                    loadLibrary();
                    files = ListDir(dir);
                }});
            }
            if (!libDirs.empty()) { h.Label = T("header.library"); settingItems.push_back(h); }
            for (size_t i = 0; i < libDirs.size(); i++)
                settingItems.push_back({libDirs[i], T("settings.remove"), [&, i](int, bool act) {
                    if (!act) return;
                    libDirs.erase(libDirs.begin() + i);
                    saveHome();
                    loadLibrary();
                    note = T("settings.removed");
                }});
            for (Item& it : SettingItems(general, nullptr, true, save, portrait)) settingItems.push_back(it);
            {
                Item ch; ch.Label = T("header.controls"); ch.Header = true; settingItems.push_back(ch);
                std::vector<ControlProfile> profiles = LoadProfiles(configDir);
                std::string cur = general.count("controls") ? general["controls"] : "standard";
                settingItems.push_back({T("settings.defaultprofile"), ProfileName(profiles, cur), [&, save, profiles, cur](int dir, bool) {
                    int n = (int)profiles.size(), idx = 0;
                    for (int i = 0; i < n; i++) if (profiles[i].Id == cur) idx = i;
                    general["controls"] = profiles[(idx + (dir < 0 ? n - 1 : 1)) % n].Id;
                    save();
                }});
                settingItems.push_back({T("settings.editprofiles"), "", [&](int, bool act) { if (act) ProfilesPage(g, configDir); }});
            }
            const ListArea a = PageArea(g);
            DrawList(g, settingItems, settingsSt, a.X, a.Y, a.W, a.Rows, a.RowH);
            if (portrait) DrawSelected(g, settingItems, settingsSt);
            footer = note.empty() ? T("settings.footer") : note;
        }
        else if (portrait)
            DrawHelpPortrait(g);
        else
            DrawHelp(g);
        if (!footer.empty())
        {
            const SDL_Color c = note.empty() || gameTab ? TextDim : AccentText;
            if (portrait) DrawNote(g, tab == TabSettings && note.empty() ? T("settings.footer.portrait") : footer, c, 0);
            else DrawText(g, footer, 50, 666, c, Small, HintsLeft(hints) - 90);
        }
        DrawHints(g, hints);
        if (!portrait && tab == TabFiles && !grid)
        {
            bool in_ = std::find(libDirs.begin(), libDirs.end(), dir) != libDirs.end();
            Fill(g, AddX, AddY, AddW, AddH, in_ ? 45 : 0, in_ ? 52 : 120, in_ ? 60 : 150);
            DrawText(g, T(in_ ? "folder.added" : "folder.add"), AddX + AddW / 2, AddY + 18, Text, Normal, AddW - 20, 1);
        }
        long fadeMs = (long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - openedAt).count();
        if (fadeMs < 250) { Fill(g, 0, 0, g->W(), g->H(), 35, 38, 44, (int)(255 - fadeMs * 255 / 250)); animating = true; }
        GfxPresent(g);
        Trim();

        Input in;
        if (!Poll(in, animating ? 16 : 100)) continue;
        if (in.Button == BtnPlus || (!portrait && in.Button == BtnMinus)) return HomeChoice();
        if (in.Button == BtnL || in.Button == BtnR || in.Button == BtnZL || in.Button == BtnZR)
        {
            tab = (tab + ((in.Button == BtnL || in.Button == BtnZL) ? TabCount - 1 : 1)) % TabCount;
            note.clear();
            continue;
        }
        if (in.Tap && (portrait ? in.TouchY >= Portrait::MidY && in.TouchY < Portrait::TabY + 62 : in.TouchY < 88))
        {
            for (int i = 0; i < TabCount; i++)
                if (in.TouchX >= tabX[i] && in.TouchX < tabX[i] + tabW[i]) tab = i;
            continue;
        }
        if (tab == TabSettings) { PageInput(g, settingItems, settingsSt, in); continue; }
        if (tab == TabHelp) continue;

        int n = (int)list.size();
        // A on a game: its page (continue, states, settings); on a folder: open it
        auto open = [&](Entry& e) -> HomeChoice {
            HomeChoice c;
            if (e.Dir)
            {
                dir = e.Path;
                files = ListDir(dir);
                fileSt = ListState();
                home["dir"] = dir;
                WriteKeyValues(homeFile, home);
                ForgetIcons();
                return c;
            }
            bool changed = false;
            int slot = GamePage(g, e, configDir, general, tab == TabRecent, favs, homeFile, home, changed);
            if (changed)
            {
                std::string keep = e.Path;
                loadRecent();
                for (Entry& x : library) x.Favorite = std::find(favs.begin(), favs.end(), x.Path) != favs.end();
                std::stable_sort(library.begin(), library.end(), [](const Entry& a, const Entry& b) {
                    if (a.Favorite != b.Favorite) return a.Favorite;
                    return LowerCase(a.Title) < LowerCase(b.Title);
                });
                for (int i = 0; i < (int)library.size(); i++) if (library[i].Path == keep) libSt.Sel = i;
            }
            if (slot >= -1) { c.Path = e.Path; c.LoadSlot = slot; }
            return c;
        };
        auto toggleFav = [&](Entry& e) {
            if (e.Dir) return;
            bool on = std::find(favs.begin(), favs.end(), e.Path) == favs.end();
            favs.erase(std::remove(favs.begin(), favs.end(), e.Path), favs.end());
            if (on) favs.push_back(e.Path);
            saveHome();
            std::string keep = e.Path;
            for (Entry& x : library) x.Favorite = std::find(favs.begin(), favs.end(), x.Path) != favs.end();
            for (Entry& x : recent) x.Favorite = std::find(favs.begin(), favs.end(), x.Path) != favs.end();
            std::stable_sort(library.begin(), library.end(), [](const Entry& a, const Entry& b) {
                if (a.Favorite != b.Favorite) return a.Favorite;
                return LowerCase(a.Title) < LowerCase(b.Title);
            });
            if (tab == TabLibrary) for (int i = 0; i < (int)library.size(); i++) if (library[i].Path == keep) libSt.Sel = i;
        };
        const int rows = portrait ? Portrait::Rows : Rows, rowH = portrait ? Portrait::RowH : RowH;
        // A (or a second tap) on a game: portrait starts it from its save, without loading a state
        auto activate = [&](Entry& e) -> HomeChoice {
            if (e.Dir || !portrait) return open(e);
            HomeChoice c;
            c.Path = e.Path;
            c.LoadSlot = -1;
            return c;
        };
        auto addFolder = [&]() {
            if (std::find(libDirs.begin(), libDirs.end(), dir) == libDirs.end()) libDirs.push_back(dir);
            saveHome();
            loadLibrary();
            tab = TabLibrary;
        };
        const int step = grid ? GridCols : 1, page = grid ? GridCols * GridRows : rows;
        if (in.Button == BtnUp && n)
            st.Sel = grid ? (st.Sel >= step ? st.Sel - step : st.Sel) : (st.Sel + n - 1) % n;
        else if (in.Button == BtnDown && n)
        {
            if (!grid) st.Sel = (st.Sel + 1) % n;
            else if (st.Sel / step < (n - 1) / step) st.Sel = std::min(st.Sel + step, n - 1);   // next row (last game if shorter)
        }
        else if (in.Button == BtnLeft && n) st.Sel = grid ? std::max(st.Sel - 1, 0) : std::max(st.Sel - page, 0);
        else if (in.Button == BtnRight && n) st.Sel = grid ? std::min(st.Sel + 1, n - 1) : std::min(st.Sel + page, n - 1);
        else if (in.Button == BtnA && sel) { HomeChoice c = activate(*sel); if (!c.Path.empty()) return c; }
        else if (portrait && in.Button == BtnY && sel && !sel->Dir) { HomeChoice c = open(*sel); if (!c.Path.empty()) return c; }
        else if (in.Button == BtnX && sel) toggleFav(*sel);
        else if (in.Button == BtnB && tab == TabFiles && !files.empty() && files[0].Up) open(files[0]);
        else if (tab == TabFiles && (portrait ? in.Button == BtnMinus || (in.Tap && in.TouchY >= PAddY && in.TouchY < PAddY + PAddH)
                                              : in.Button == BtnY || (in.Tap && !grid && in.TouchX >= AddX && in.TouchX < AddX + AddW && in.TouchY >= AddY && in.TouchY < AddY + AddH)))
            addFolder();
        else if (in.DragY)
        {
            static int acc = 0;
            const int unit = grid ? TileH + TileGap : rowH;
            acc += in.DragY;
            int rowsTotal = grid ? (n + GridCols - 1) / GridCols : n, vis = grid ? GridRows : rows;
            while (acc <= -unit) { acc += unit; st.Top = std::min(st.Top + 1, std::max(rowsTotal - vis, 0)); }
            while (acc >= unit) { acc -= unit; st.Top = std::max(st.Top - 1, 0); }
            if (grid) st.Sel = std::clamp(st.Sel, st.Top * GridCols, std::min((st.Top + GridRows) * GridCols - 1, std::max(n - 1, 0)));
            else st.Sel = std::clamp(st.Sel, st.Top, std::max(st.Top + rows - 1, 0));
        }
        else if (in.Tap && n)
        {
            // tap: select, tap again: open
            int i = -1;
            if (portrait)
            {
                if (in.TouchY >= Portrait::BottomY && in.TouchY < Portrait::BottomY + Portrait::ScreenH) i = st.Top + (in.TouchY - Portrait::BottomY) / rowH;
            }
            else if (grid && in.TouchY >= GridY && in.TouchX >= GridX)
            {
                int c = (in.TouchX - GridX) / (TileW + TileGap), r = (in.TouchY - GridY) / (TileH + TileGap);
                if (c < GridCols && r < GridRows) i = (st.Top + r) * GridCols + c;
            }
            else if (!grid && in.TouchX >= ListX && in.TouchX < ListX + ListW && in.TouchY >= ListY && in.TouchY < ListY + Rows * RowH)
                i = st.Top + (in.TouchY - ListY) / RowH;
            else if (!grid && in.TouchX >= 810 && in.TouchY >= ListY && in.TouchY < 646 && sel)
                i = st.Sel;
            if (i >= 0 && i < n)
            {
                if (i == st.Sel) { HomeChoice c = activate(list[i]); if (!c.Path.empty()) return c; }
                else st.Sel = i;
            }
        }
    }
    return HomeChoice();
}
