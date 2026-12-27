// Plays a menu script of its own inside the running game: every component, property and command, with keys and a controller. The functions
// are called where the original ones are, so XMN_PORT decides which version answers. The campaign uses few of these classes.
//   LAB=FILE   where the values of all properties after each step go; run by scripts/port/menu_lab.sh
#include "lab.h"
#include "menus/actions.h"
#include "menus/bindings.h"
#include "menus/components.h"
#include "menus/original.h"
#include "menus/pictures.h"
#include "menus/script.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>
using namespace xmn;
using namespace xmn::menus;
using port::At;
using port::Original;
using port::OriginalAt;
using port::virtual_call;
using port::Convention;
addr menu_lab::at(std::string_view name) {
    for (const auto table : bindings()) for (const port::Binding& b : table) if (std::string_view(b.name).substr(7) == name) return b.at;
    std::fprintf(stderr, "no binding menus::%s\n", std::string(name).c_str());
    std::abort();
}
namespace {
using menu_lab::at;
FILE* out;
int step_ = 0;
char* text(const std::string& s) { char* t = static_cast<char*>(menus::take(uint32_t(s.size()) + 1)); std::memcpy(t, s.c_str(), s.size() + 1); return t; }
template <class T> T* room(uint32_t n = 1) { T* t = static_cast<T*>(menus::take(uint32_t(sizeof(T)) * n)); std::memset(static_cast<void*>(t), 0, sizeof(T) * n); return t; }
template <class R, class... A> R method(addr at, A... a) { return Original<R(A...)>::call(at, Convention::Thiscall, a...); }
template <class R, class... A> R plain_(addr at, A... a) { return Original<R(A...)>::call(at, Convention::Cdecl, a...); }
Slot* look(Slot* in, const char* path) { return method<Slot*>(at("find"), in, static_cast<const char*>(text(path))); }
ScriptReader* cut(const std::string& script) {
    auto* const r = room<ScriptReader>();
    method<ScriptReader*>(at("ScriptReader::construct"), r);
    OriginalAt<void(ScriptReader*, const char*, uint32_t), At::None, At::Ebx>{at("ScriptReader::cut")}(r, text(script), uint32_t(script.size()));
    return r;
}
Slot* make(Slot* in, const std::string& script) { return method<Slot*>(at("read_object"), in, cut(script)); }
bool is_property(Slot* s) { return property(s) != nullptr; }
const char* safe(const char* t) { return t ? t : "(0)"; }
void dump(Slot* s, int depth, bool values) {
    std::fprintf(out, "%*s%s %08x table %x flags %02x anchor %d indexed %d", depth * 2, "", safe(s->text_of_name.get()), s->name, s->table, s->flags, s->anchor, s->indexed);
    if (values && is_property(s)) {
        std::fprintf(out, " whole %d", virtual_call<int32_t>(s, 10));
        std::fprintf(out, " number %.9g", double(virtual_call<float>(s, 11)));
        if (s->table != original::kTextListTable || (static_cast<TextListProperty*>(s)->items && static_cast<TextListProperty*>(s)->current < static_cast<TextListProperty*>(s)->count))
            std::fprintf(out, " text '%s'", safe(virtual_call<const char*>(s, 13)));
        // a colour whose name is not in the palette is garbage
        const bool known = s->table != original::kColourTable || !static_cast<ColourProperty*>(s)->palette_name || colour_of_palette(static_cast<ColourProperty*>(s)->palette_name);
        const port::Temporary<Colour> c;
        virtual_call<void>(s, 12, &*c);
        if (known) std::fprintf(out, " colour %d %d %d %d", c->red, c->green, c->blue, c->alpha);
        const zge::Vector v = *virtual_call<const zge::Vector*>(s, 14);
        if (known) std::fprintf(out, " vector %.9g %.9g %.9g", double(v.x), double(v.y), double(v.z));
        if (s->table == original::kTextListTable) for (int i = 0; i < static_cast<TextListProperty*>(s)->count; ++i) if (static_cast<TextListProperty*>(s)->items) std::fprintf(out, " [%s]", safe(static_cast<TextListProperty*>(s)->text_of(i)));
    }
    std::fputc('\n', out);
    for (Slot* c = s->first.get(); c; c = c->next.get()) dump(c, depth + 1, values);
}
void values_of(const char* title, Slot* s) { std::fprintf(out, "== %d %s\n", step_, title); dump(s, 0, true); std::fflush(out); }
void set_everything(Slot* s, int round) {
    if (is_property(s) && s->table != original::kReferenceTable && s->table != original::kScriptTable) {
        switch (round) {
            case 0: virtual_call<void>(s, 2, int32_t(7)); break;
            case 1: virtual_call<void>(s, 3, 2.75f); break;
            case 2: { const port::Temporary<Colour> c; *c = {10, 200, 30, 255}; virtual_call<void>(s, 4, &*c); break; }
            case 3: { const port::Temporary<zge::Vector> v; *v = {1.5f, 0.25f, 300, 1}; virtual_call<void>(s, 5, &*v); break; }
            case 4: virtual_call<void>(s, 6, static_cast<const char*>(text(" -12.5 {3 +4 9"))); break;
            case 5: virtual_call<void>(s, 6, static_cast<const char*>(text("LabRed"))); break;
            case 6: virtual_call<void>(s, 6, static_cast<const char*>(text("1 2 3 4"))); break;
            case 7: virtual_call<void>(s, 6, static_cast<const char*>(text(""))); break;
            case 8: virtual_call<void>(s, 2, int32_t(-300)); break;
            case 9: virtual_call<void>(s, 3, -1234.5f); break;
            case 10: virtual_call<void>(s, 6, static_cast<const char*>(text("one\ntwo\n\nfour lines, and the last one is long enough to need more memory than before"))); break;
        }
    }
    for (Slot* c = s->first.get(); c;) { Slot* const n = c->next.get(); set_everything(c, round); c = n; }
}

// ---- script
std::string font, picture;
struct Named { Slot* library; uint32_t name; };
std::vector<Named> named;
std::string counters(const char* which) { return std::string("{ ADD root.Lab.n 1; ADD root.Lab.s \"") + which + "\"; }\n"; }
std::string all_scripts(std::initializer_list<const char*> names) { std::string s; for (const char* n : names) s += std::string(n) + " " + counters(n); return s; }
std::string conditions() {
    std::string s;
    for (const char* t : {"parent.n", "parent.f", "parent.s", "parent.c", "parent.v", "parent.b", "parent.a", "parent.c.red", "parent.v.y"}) for (const char* op : {"<=", ">=", "<", ">", "==", "=", "<>", "!="}) for (const char* with : {"parent.n", "parent.f", "parent.s", "parent.c", "parent.v", "3", "2.5", "\"one\""})
        s += std::string("IF ") + t + " " + op + " " + with + " { ADD parent.hits 1; }\n";
    return s;
}
std::string script() {
    const std::string declared = "DECLARE SINT32 n; DECLARE SINT32 hits; DECLARE ZFLOAT f; DECLARE STRING s; DECLARE ZRGBA c; DECLARE ZRGBA_PAL cp; DECLARE ASSETID a; DECLARE Z3DVECTOR v; DECLARE BOOL b; DECLARE EVENT e; DECLARE NOTHING x;\n";
    return R"(// a comment
OBJECT "guiGroup" "Lab" {
    Visible 0;
    Position 10 20.5 0;
    ANCHOR_TYPE MIDDLECENTER;
    Width 300; Height 250.5;
    OnCreate { )" + declared + R"( REGCOLOR LabR 200 10 20 255; }
    OnDestroy { SET root.LabEnd.n 5; }
    OBJECT "guiGroup" "Commands" {
        OnCreate { )" + declared + R"( DECLARE STRING s2; }
        COMMAND PLAY_X_HIT_SHOW { ADD root.Lab.Commands.n 100; }
        OBJECT "guiButton" "Values" {
            OnAccept {
                SET parent.n 7; ADD parent.n 3; SUB parent.n 2; MULT parent.n 4; DIV parent.n 3; ADD parent.n parent.f; SET parent.n "12"; ROUND parent.n 2;
                SET parent.f 2.5; ADD parent.f 1; MULT parent.f 3; DIV parent.f 2; SUB parent.f parent.n; SET parent.f "-7.25";
                SET parent.s "one"; ADD parent.s " two"; SET parent.s2 parent.s; SET parent.s parent.n; SET parent.s parent.f; SET parent.s parent.c; SET parent.s parent.v; SET parent.s "one";
                SET parent.c 40; ADD parent.c parent.c; SET parent.c "10 20 30 40"; MULT parent.c 2; DIV parent.c 3; SUB parent.c 1; SET parent.cp "LabR"; LOAD parent.c LabR; LOAD parent.c 1 2.5 3 4; SET parent.cp.red 77; SET parent.cp.green 78.5; SET parent.cp.blue "79"; ADD parent.cp.alpha 3; SET parent.s2 parent.cp.red; ADD parent.f parent.cp.green; SET parent.v.y 3.5; SET parent.v.z "4.5"; SET parent.v.x 2;
                SET parent.v 1.5; SET parent.v parent.c; ADD parent.v parent.v; SET parent.v "4 5 6"; MULT parent.v parent.v; DIV parent.v 2.0; SUB parent.v 1; LOAD parent.v 7 8.5 9;
                SET parent.b 1; SET parent.a "no.such.asset"; LOAD parent.a "nor.this";
                SET nowhere 5; SET parent.n nowhere; NONSENSE 1 2; ;
            }
            OnCancel { )" + "SET parent.n 3; SET parent.f 2.5; SET parent.s \"one\"; SET parent.v 2.5; SET parent.c 3; SET parent.b 1;\n" + [] { std::string c = conditions(); std::string r; // the names live in the parent
                for (size_t i = 0; i < c.size(); ++i) { r += c[i]; } return r; }() + R"( }
            onOption1 {
                FORMAT parent.s "%d-%5.2f %s \\%\\%% %i" parent.n parent.f parent.s2 parent.hits;
                LINEAR parent.n 0 100 0.25; LINEAR parent.f 0 10 0.3; LINEAR parent.c 0 0 0 0 255 254.5 100 255 0.5; LINEAR parent.v 0 0 0 10 20 30.5 0.5; LINEAR parent.Position.x 5 10 0.3;
                LINEAR parent.n parent.n parent.f parent.f; LINEAR parent.f parent.n parent.n parent.f; LINEAR parent.c parent.c parent.cp parent.f; LINEAR parent.v parent.v parent.Position parent.f; LINEAR parent.s 1 2 3; LINEAR parent.cp.red 0 100 0.5; LINEAR parent.cp.blue parent.n parent.hits parent.f; LINEAR parent.v.x 0 1 0.25; LINEAR parent.b 0 1 0.75;
                LINEAR nowhere 1 2 3; LINEAR parent.f nowhere 4 0.5; LINEAR parent.n nowhere nowhere 0.5;
            }
            onOption2 {
                SET parent.hits 0;
                GOTO "there"; ADD parent.hits 1000;
                { :"there"; ADD parent.hits 1; }
                :"there"; ADD parent.hits 10;
                IF parent.hits > 5 { SET parent.s "after"; GOTO parent.s; ADD parent.hits 2000; :"after"; ADD parent.hits 3; }
                IF parent.hits < 5 { ADD parent.hits 5000; }
                GOTO "nowhere at all"; ADD parent.hits 100;
                DEBUG_PRINT "x"; DEBUG_PRINT parent.n; REFRESH parent; SORT 1; STRCAT 2;
                UNDECLARE parent.b; UNDECLARE nowhere;
                CALL labcall parent.n 1 2.5 "text" nowhere; CALL unknown 1 2 3;
                PLAY parent.e; LOADLIB LabNone "no such file.zlb"; LOADIMAGE LabNone "no such file.tga"; UNLOADLIB LabNone;
                EXIT; ADD parent.hits 9000;
            }
            OnStart { SETFOCUS root.Lab.Menu; }
            OnSelect { KILLFOCUS; }
            onLTrig1 { PLAY parent.Go; } onLTrig2 { STOP parent.Go; } onLTrig3 { PLAYFROM parent.Go root.Lab; }
            onRTrig1 { PLAY parent.Swing; PLAY parent.Steps; PLAY parent.Often; } onRTrig2 { PLAYFROM parent.Swing; STOP parent.Often; } onRTrig3 { PLAY parent.Late; }
            )" + all_scripts({"OnGetFocus", "OnLostFocus"}) + R"(
        }
        ACTION "Script" "Go" { startDelay 0.1; Script { ADD hits 1; } }
        ACTION "Script" "Late" { startDelay 0.5; Script { ADD hits 50; } }
        ACTION "Interpolate" "Swing" { loopMode 2; intervalMode 0; intervalValue 300; startDelay 0; OnStart { SET hits 1; } OnUpdate { LINEAR f 0 100 Swing.ratio; LINEAR Position.y 0 100 Swing.ratio; } OnEnd { ADD hits 7; } }
        ACTION "Interpolate" "Steps" { loopMode 0; intervalMode 1; intervalValue 10; OnUpdate { LINEAR v 0 0 0 1 2 3 Steps.ratio; } OnEnd { ADD n 7; } }
        ACTION "Interpolate" "Often" { loopMode 1; intervalMode 2; intervalValue 6; OnUpdate { LINEAR c 0 0 0 0 10 20 30 40 Often.ratio; } }
        ;
    }
    OBJECT "guiImage" "Picture" { Position 30 40 0; Scale 1.5 2 1; Alignment 17; Angle 30; Width 64; Height 32; UScale 2; Material ")" + picture + R"("; TopLeftColor 255 0 0 255; ANCHOR_TYPE TOPLEFT; }
    OBJECT "guiImage" "Plain" { Position 30 40 0; Alignment 34; ANCHOR_TYPE BOTTOMRIGHT; }
    OBJECT "guiFrame" "Frame" { Position 100 100 0; Width 200.5; Height 90; Alignment 18; Material_TopLeft ")" + picture + R"("; Material_Top ")" + picture + R"("; Material_Center ")" + picture + R"("; Material_BottomRight ")" + picture + R"("; Color 1 2 3 200; ANCHOR_TYPE TOPCENTER; }
    OBJECT "guiFrame" "Stretched" { Width 100; Height 100; WidthRepeat 0; HeightRepeat 0; Material_Left ")" + picture + R"("; Material_Right ")" + picture + R"("; Material_Bottom ")" + picture + R"("; Material_TopRight ")" + picture + R"("; Material_BottomLeft ")" + picture + R"("; ANCHOR_TYPE BOTTOMLEFT; }
    OBJECT "guiLabel" "Line" { charset ")" + font + R"("; text "A line of $NOTHING text"; color LabR; scale 0.5 0.5 1; alignment 17; angle 10; spacing 2; tracking 1; monospace 1; ANCHOR_TYPE TOPRIGHT; }
    OBJECT "guiLabel" "NoFont" { text "never seen"; }
    OBJECT "guiTextBox" "Area" { charset ")" + font + R"("; text "Some words that need more than one line, and a few more to be sure"; width 100; height 60; lineOffset 1; scale 0.4 0.4 1; ANCHOR_TYPE MIDDLELEFT; }
    OBJECT "guiTextBox" "Growing" { charset ")" + font + R"("; text "Some words that need more than one line"; width 80; autoHeight 1; alignment 2; ANCHOR_TYPE BOTTOMCENTER; }
    OBJECT "guiPieTimer" "Pie" { MatOuterID ")" + picture + R"("; MatInnerID ")" + picture + R"("; Radius 30; TimeCurrent 100; ColorInner 1 200 3 255; ANCHOR_TYPE MIDDLERIGHT; }
    OBJECT "guiMenu" "Menu" { Charset ")" + font + R"("; Items { "One"; "!Two"; "!!Three"; "Four"; "Five"; "Six"; "Seven"; "!Eight"; } VisibleCount 3; Alignment 17; StartArrow Up; EndArrow Down; hideSelectionOnLostFocus 0;
        )" + all_scripts({"OnGetFocus", "OnLostFocus", "OnItemSelect", "OnCancel", "OnChange", "OnMove", "OnItemFocus", "OnItemUnFocus", "onExitingFirstItem", "onExitingLastItem"}) + R"(
        OBJECT "guiImage" "Up" { Material ")" + picture + R"("; } OBJECT "guiImage" "Down" { Material ")" + picture + R"("; } }
    OBJECT "guiMenuPlus" "Across" { Charset ")" + font + R"("; Items { "!One"; "Two"; "Three"; "!Four"; } Horizontal 1; HorizontalSpacing 20; WrapAround 0; allowOnDisableItem 1; SelectedIndex 1; Alignment 2;
        )" + all_scripts({"OnGetFocus", "OnLostFocus", "OnItemSelect", "OnCancel", "OnChange", "OnMove", "OnItemFocus", "OnItemUnFocus", "onExitingFirstItem", "onExitingLastItem", "onOption1", "onOption2", "onLeft", "onRight", "OnStart", "OnSelect", "OnLTrig1", "OnLTrig2", "OnLTrig3", "OnRTrig1", "OnRTrig2", "OnRTrig3"}) + R"( }
    OBJECT "guiMenu" "Empty" { }
    OBJECT "guiKeyboard" "Keys" { charset ")" + font + R"("; items "ABCDEFGHIJKLMNOPQRSTUVWXYZ"; RowWidth 7; string "XY"; maxLen 5; showSpace 1; showCancel 1;
        )" + all_scripts({"onGetFocus", "onLostFocus", "onChange", "onCancel", "onSelectChar", "onOk", "onItemFocus", "onItemUnFocus"}) + R"( }
    OBJECT "guiToggler" "Number" { MinValue -2; MaxValue 3; IncValue 1.5; )" + all_scripts({"OnGetFocus", "OnLostFocus", "OnAccept", "OnOption1", "OnOption2", "OnCancel", "OnChange"}) + R"( }
    OBJECT "guiToggler" "Stopped" { wrapAround 0; CurValue 9; )" + all_scripts({"OnChange"}) + R"( }
    OBJECT "guiKeySniffer" "Sniffer" { active 1; )" + all_scripts({"OnGetFocus", "OnLostFocus", "OnAccept", "OnCancel", "OnOption", "OnOption2", "OnStart", "OnSelect", "OnLTrig1", "OnLTrig2", "OnLTrig3", "OnRTrig1", "OnRTrig2", "OnRTrig3", "OnUpKey", "OnDownKey", "OnRightKey", "OnLeftKey", "OnLeftMove", "OnRightMove", "OnSpecial"}) + R"( }
    OBJECT "guiNothing" "Unknown" { }
    OBJECT "guiInputGroup" "Several" { componentList "Number"; )" + all_scripts({"onAccept", "onCancel", "onLostFocus"}) + R"( }
    OBJECT "guiScreenSpace" "Screen" { paletteEntries { REGCOLOR LabG 1 2 3 4; REGCOLOR LabR 201 11 21 254; } }
}
)";
}

constexpr uint32_t kKeys[] = {Down, Down, Down, Up, Right, Right, Left, KeyCross, KeySquare, KeyCircle, KeyTriangle, StartKey, SelectKey, L1, R1, L2, R2, L3, R3, Up, Up, Up, Up, Up, Down, Down, Left, Left, Left, KeyCross, Down | KeyCross, 0};
Slot* lab = nullptr;
Pad* pad = nullptr;
void press(const char* name_, uint32_t key) {
    Slot* const c = look(lab, name_);
    virtual_call<void>(c, 18, key, key);
}
void draw(const char* name_) {
    Slot* const c = look(lab, name_);
    if (!c) { std::fprintf(out, "%s is missing\n", name_); return; }
    const port::Temporary<zge::Vector> at;
    *at = {40, 50, 0, 1};
    virtual_call<void>(c, 17, static_cast<const zge::Vector*>(&*at));
}
void small_functions() {
    const OriginalAt<const char*(const char*, int32_t*), At::Eax, At::Eax, At::Esi> read_whole_{at("read_whole")};
    const OriginalAt<const char*(const char*, float*), At::Eax, At::Eax, At::Edx> read_number_{at("read_number")};
    int32_t* const w = room<int32_t>();
    float* const f = room<float>();
    for (const char* t : {"", " 12 5", "{{-7", "+3x", "--4", "1e5", " {12.75 3", "-0.125}", ".5", "7.", "abc", "3000000000"}) {
        const char* const g = text(t);
        const char* a = read_whole_(g, w);
        std::fprintf(out, "read_whole '%s' %d %td\n", t, *w, a ? a - g : -1);
        a = read_number_(g, f);
        std::fprintf(out, "read_number '%s' %.9g %td\n", t, double(*f), a ? a - g : -1);
    }
    std::fprintf(out, "read 0: %p %p\n", static_cast<const void*>(read_whole_(nullptr, w)), static_cast<const void*>(read_number_(nullptr, f)));
    const OriginalAt<int32_t(const char*, const char*), At::Eax, At::Eax, At::Ecx> compare{at("compare_texts")};
    for (const char* a : {"one", " one two", "two", "", "ones", "\tone\n"}) for (const char* b : {"one", "on", "two", "", "oneb"}) std::fprintf(out, "compare %d\n", compare(text(a), text(b)));
    for (const char* a : {"one two", "", " x", "one\ttwo", "one"}) std::fprintf(out, "length %d\n", OriginalAt<int32_t(const char*), At::Eax, At::Eax>{at("length_of_word")}(text(a)));
    for (int c = 0; c < 128; ++c) std::fprintf(out, "%d", OriginalAt<bool(int), At::Eax, At::Eax>{at("is_sign")}(c));
    uint32_t* const names = room<uint32_t>(16);
    for (const char* t : {"one", "One.two.THREE", "a_b.c1.d", ""}) {
        std::fprintf(out, "\nnames %d", OriginalAt<int32_t(const char*), At::Eax, At::Eax>{at("count_names")}(text(t)));
        const int32_t n = OriginalAt<int32_t(const char*, uint32_t*), At::Eax, At::Eax, At::Ebx>{at("hash_names")}(text(t), names);
        for (int32_t i = 0; i < n; ++i) std::fprintf(out, " %x", names[i]);
    }
    char* const to = room<char>(256);
    uint8_t* const point = room<uint8_t>();
    for (const char* t : {"12.5.6x", "7", "a", "99}"}) {
        const char* const g = text(t);
        const char* const a = OriginalAt<const char*(const char*, char*, uint8_t*, int32_t*), At::Eax, At::Eax, At::Edx, At::Esi>{at("read_digits")}(g, to, point, w);
        std::fprintf(out, "\ndigits '%s' %d %d %td", to, *point, *w, a - g);
    }
    for (const char* t : {"text\" more", "a\\nb\\t\\\"c\\\\d\\x\"", "no end", "\x01\x02k\"", "caf\xe9\""}) {
        const char* const g = text(t);
        const char* const a = OriginalAt<const char*(const char*, uint32_t, char*, int32_t*), At::Eax, At::Eax, At::Ebx, At::Ecx>{at("read_quoted")}(g, '"', to, w);
        std::fprintf(out, "\nquoted '%s' %d %td", to, *w, a - g);
    }
    std::fputc('\n', out);
    for (const char* t : {"TOPLEFT", "TOPRIGHT", "TOPCENTER", "BOTTOMLEFT", "BOTTOMRIGHT", "BOTTOMCENTER", "MIDDLELEFT", "MIDDLERIGHT", "MIDDLECENTER", "NONE"}) {
        OriginalAt<void(uint32_t, Slot*), At::None, At::Eax, At::Ecx>{at("Slot::set_anchor")}(word(t), lab);
        std::fprintf(out, "anchor %d\n", lab->anchor);
    }
    Slot* const deep = look(lab, "Menu.Up.Position.x");
    method<void>(at("path_of"), deep, to);
    std::fprintf(out, "path %s\n", to);
    method<void>(at("path_of"), static_cast<Slot*>(nullptr), to);
    std::fprintf(out, "path '%s'\n", to);
    names[0] = word("Menu"), names[1] = word("Up"), names[2] = word("parent"), names[3] = word("Down");
    const OriginalAt<Slot*(Slot*, uint32_t*, int32_t), At::Eax, At::Eax> walk{at("Slot::walk")};
    std::fprintf(out, "walk %d %d %d\n", walk(lab, names, 4) == look(lab, "Menu.Down"), walk(lab, names, 0) == lab, walk(nullptr, names, 2) == nullptr);
    for (const char* t : {"root", "this", "parent", "THIS.Menu", "Menu.parent.Menu.this", "nothing", "Menu.nothing.x", "ROOT.Lab", "", "."}) {
        Slot* const s = look(lab, t);
        std::fprintf(out, "find '%s' %s\n", t, s ? safe(s->text_of_name.get()) : "none");
    }
    Slot* const plain = look(lab, "Plain");
    OriginalAt<void(Slot*, uint32_t), At::None, At::Esi>{at("Slot::set_name_hash")}(plain, word("Renamed"));
    std::fprintf(out, "renamed %s %x\n", safe(plain->text_of_name.get()), plain->name);
    OriginalAt<void(const char*, Slot*), At::None, At::Edi, At::Esi>{at("Slot::set_name")}(text("Plain"), plain);
    std::fprintf(out, "renamed %s %x\n", safe(plain->text_of_name.get()), plain->name);
    OriginalAt<void(Slot*, float), At::None, At::Esi>{at("set_opacity")}(plain, 0.5f);
    OriginalAt<void(Slot*, float), At::None, At::Esi>{at("set_opacity")}(nullptr, 0.5f);
    for (addr sound : {at("play_move"), at("play_accept"), at("play_change"), at("play_refused"), at("play_back")}) OriginalAt<void(Slot*), At::None, At::Eax>{sound}(plain);
    for (int i = 0; i < 3; ++i) std::fprintf(out, "raise %d\n", method<bool>(at("Slot::raise"), lab, look(lab, "Number")));
    std::fprintf(out, "raise first %d last %d\n", method<bool>(at("Slot::raise"), look(lab, "Commands"), look(lab, "Commands")->first.get()), method<bool>(at("Slot::raise"), look(lab, "Commands"), lab));
    for (const char* t : {"LabRed", "Lab", "", "ABCDEFGH"}) std::fprintf(out, "palette name %x\n", palette_name(t));
    for (uint32_t e = 0; e < 55; ++e) if (e == 23 || e == 35) std::fprintf(out, "event %d\n", method<uint8_t>(at("Slot::run_event"), lab, e));
    for (const char* t : {"HUDFONT.none", "", "no"}) std::fprintf(out, "font %x\n", method<addr>(at("font_of"), original::menu_library(), static_cast<const char*>(text(t))));
    std::fprintf(out, "font %d\n", method<addr>(at("font_of"), original::menu_library(), static_cast<const char*>(text(font))) != 0);
    std::fprintf(out, "slot 484a10 %d\n", method<Slot*>(at("find_in_library"), original::menu_library(), static_cast<const char*>(text(font))) != nullptr);
    std::fprintf(out, "add colour %d\n", OriginalAt<int(uint32_t, Application*, Colour), At::Eax, At::Edi, At::Esi>{at("set_colour_of_palette")}(word("LabNew"), menus::application(), {1, 2, 3, 4}));
    std::fprintf(out, "expanded %s\n", OriginalAt<const char*(Application*, const char*), At::Eax, At::Ecx, At::Eax>{at("Application::expanded")}(menus::application(), text("a $NOTHING b $")));
    std::fprintf(out, "expanded 0 %s\n", OriginalAt<const char*(Application*, const char*), At::Eax, At::Ecx, At::Eax>{at("Application::expanded")}(menus::application(), nullptr));
}
void memory_functions() {
    auto* const m = plain_<Memory*>(at("create_memory"), 0x1000u, static_cast<const Memory::Source*>(nullptr));
    void* blocks[12];
    uint32_t sizes[12] = {16, 1, 0, 200, 33, 500, 64, 8, 1000, 90, 2000, 5000};
    for (int i = 0; i < 12; ++i) { blocks[i] = plain_<void*>(at("Memory::take"), m, sizes[i]); std::fprintf(out, "take %u -> %td\n", sizes[i], blocks[i] ? static_cast<char*>(blocks[i]) - reinterpret_cast<char*>(m->first.get()) : -1); }
    const OriginalAt<void(void*), At::None, At::Eax> give{at("release")};
    void* const a = plain_<void*>(at("take"), 40u); void* const b = plain_<void*>(at("take"), 50u); void* const c = plain_<void*>(at("take"), 60u);
    give(b), give(a), give(c), give(nullptr);
    std::fprintf(out, "malloc %d %d\n", plain_<void*>(at("allocate_for_memory"), 0u) == nullptr, plain_<void*>(at("allocate_for_memory"), 30u) != nullptr);
}
Slot* second = nullptr;
void lab_step() {
    const int s = step_++;
    static const char* const kDrawn[] = {"Picture", "Plain", "Frame", "Stretched", "Line", "NoFont", "Area", "Growing", "Pie", "Menu", "Across", "Empty", "Keys", "Number", "Commands", "Screen", "Sniffer", "Unknown"};
    constexpr int kKeyCount = int(std::size(kKeys));
    static const char* const kPressed[] = {"Menu", "Across", "Empty", "Keys", "Number", "Stopped"};
    if (s == 0) {
        // Libraries are only known by hashes: two of them get a name while this lasts.
        for (Slot* l = original::menu_library()->first.get(); l; l = l->next.get()) for (Slot* i = l->first.get(); i; i = i->next.get()) {
            if (i->table != original::kAssetItemTable) continue;
            const uint32_t kind = static_cast<AssetItem*>(i)->kind;
            std::string* const to = kind == AssetItem::Font ? &font : kind == AssetItem::Material ? &picture : nullptr;
            if (!to || !to->empty() || std::strchr(safe(i->text_of_name.get()), '(')) continue;
            if (l->flags & Slot::ForeignName) named.push_back({l, l->name}), OriginalAt<void(const char*, Slot*), At::None, At::Edi, At::Esi>{at("Slot::set_name")}(text("LabLib" + std::to_string(named.size())), l);
            *to = std::string(l->text_of_name.get()) + "." + i->text_of_name.get();
        }
        std::fprintf(out, "font %s picture %s\n", font.c_str(), picture.c_str());
        method<void>(at("Application::add_function"), menus::application(), static_cast<const char*>(text("labcall")), at("radar_marks")); // any function without effects
        method<void>(at("Application::add_function"), menus::application(), static_cast<const char*>(text("labcall")), at("radar_marks")); // any function without effects
        make(root(), "OBJECT \"guiGroup\" \"LabEnd\" { Visible 0; OnCreate { DECLARE SINT32 n; } }");
        const std::string t = script();
        lab = make(root(), t);
        method<void>(at("Slot::build_index"), lab);
        values_of("made", lab);
        second = make(root(), "OBJECT \"guiGroup\" \"Lab2\" { Visible 0; OnCreate { DECLARE SINT32 n; DECLARE STRING s; DECLARE BOOL b; DECLARE ZFLOAT f; DECLARE ZRGBA c; DECLARE Z3DVECTOR v; } "
            "OBJECT \"guiImage\" \"A\" { } OBJECT \"guiMenu\" \"B\" { Items { \"1\"; \"2\"; } } OBJECT \"guiMenu\" \"C\" { Items 3; } OBJECT \"guiMenu\" \"D\" { Items \"only\"; } OBJECT \"guiMenu\" \"E\" { StartArrow NULL; } }");
        pad = room<Pad>();
        pad->flags = 1, pad->mask = ~0u, pad->axes_there = 15;
        method<void>(at("Application::set_pad"), menus::application(), 1u, pad);
    } else if (s == 1) small_functions();
    else if (s == 2) memory_functions();
    else if (s == 4) menu_lab::devices(out);
    else if (s == 5) menu_lab::key_page(out);
    else if (s >= 10 && s < 21) { set_everything(second, s - 10); values_of("set", second); component(second)->visible.value = 0; }
    else if (s == 22) { values_of("before the end", second); second->remove(); method<void>(at("Application::remove_function"), menus::application(), static_cast<const char*>(text("nobody"))); }
    else if (s >= 30 && s < 30 + 16) { // the button with the commands
        constexpr uint32_t k[] = {KeyCross, KeySquare, KeyCircle, KeyTriangle, L1, L3, R1, 0, R2, R3, L2, StartKey, SelectKey, 0x10000, KeyCross, KeyCircle};
        press("Commands.Values", k[s - 30]);
        if (s == 32 || s == 45) virtual_call<int>(look(lab, "Commands.Values.onOption1"), 16, 0u, static_cast<Slot*>(nullptr));
        if (s == 33) virtual_call<int>(look(lab, "Commands.Values.onOption2"), 16, 0u, static_cast<Slot*>(nullptr));
        if (s == 37) virtual_call<void>(look(lab, "Commands.Values"), 19), virtual_call<void>(look(lab, "Commands.Values"), 20);
        if (s == 38) { virtual_call<void>(look(lab, "Keys"), 19), virtual_call<void>(look(lab, "Keys"), 20); virtual_call<void>(look(lab, "Number"), 19), virtual_call<void>(look(lab, "Number"), 20); }
        if (s == 39) { for (uint32_t key : {uint32_t(Up), uint32_t(Down), uint32_t(KeyCross), uint32_t(KeySquare), uint32_t(Left)}) { virtual_call<void>(look(lab, "Several"), 18, key, key); values_of("several", look(lab, "Several")); }
            component(look(lab, "Several")); static_cast<InputGroup*>(look(lab, "Several"))->shown = static_cast<InputGroup*>(look(lab, "Several"))->selected.value; draw("Several"); virtual_call<void>(look(lab, "Several"), 20); }
        if (s == 40) { Slot* const lines = look(lab, "Menu.Items"); virtual_call<void>(lines, 16, static_cast<const char*>(text("first\nsecond"))); values_of("lines", lines); }
        if (s == 41) std::fprintf(out, "reference %d %d\n", virtual_call<Slot*>(look(lab, "Menu.StartArrow"), 17) == look(lab, "Menu.Up"), virtual_call<Slot*>(look(lab, "Menu.StartArrow"), 18) == nullptr);
        values_of("command", look(lab, "Commands"));
    } else if (s >= 50 && s < 170 && s % 5 == 0) values_of("actions", look(lab, "Commands"));
    else if (s >= 170 && s < 170 + 6 * (kKeyCount + 4)) {
        const int which = (s - 170) / (kKeyCount + 4), key = (s - 170) % (kKeyCount + 4);
        Slot* const c = look(lab, kPressed[which]);
        if (key == 0) OriginalAt<void(int32_t, Component*, Application*), At::None, At::Eax, At::Ebx, At::Esi>{at("Application::set_focus")}(which & 1 ? -1 : 2, component(c), menus::application());
        else if (key <= kKeyCount) { virtual_call<void>(c, 18, kKeys[key - 1], key % 7 ? kKeys[key - 1] : 0u); draw(kPressed[which]); }
        else if (key == kKeyCount + 1) OriginalAt<void(int32_t, Component*, Application*), At::None, At::Eax, At::Ebx, At::Esi>{at("Application::set_focus")}(-1, nullptr, menus::application());
        else if (key == kKeyCount + 2) std::fprintf(out, "size %.9g %.9g alignment %d\n", double(virtual_call<float>(c, 21)), double(virtual_call<float>(c, 22)), virtual_call<int>(c, 23));
        values_of(kPressed[which], c);
        if (key == kKeyCount + 3) values_of("counters", look(lab, "s"));
    } else if (s >= 400 && s < 400 + int(std::size(kDrawn))) {
        draw(kDrawn[s - 400]);
        if (Slot* const c = look(lab, kDrawn[s - 400])) { std::fprintf(out, "size %.9g %.9g alignment %d\n", double(virtual_call<float>(c, 21)), double(virtual_call<float>(c, 22)), virtual_call<int>(c, 23)); values_of("drawn", c); }
        if (s == 408) for (int t : {0, 45, 90, 135, 180, 200, 270, 300, 359, 360, 400}) { virtual_call<void>(look(lab, "Pie.TimeCurrent"), 2, int32_t(t)); draw("Pie"); }
    } else if (s >= 430 && s < 540) { // the sniffer hears a controller
        const int k = s - 430;
        pad->held = k < 90 && k % 3 ? 1u << (k / 3 % 16) : k >= 90 ? 0xf : 0;
        pad->changed = k % 3 == 1 ? pad->held : 0;
        pad->axes[0] = k % 20 < 5 ? 0.9f : k % 20 < 10 ? -0.8f : 0.1f, pad->axes[1] = k % 14 < 4 ? -0.95f : k % 14 < 8 ? 0.76f : 0;
        pad->axes[2] = 0.3f, pad->axes[3] = -0.4f;
        if (k == 0) { virtual_call<void>(look(lab, "Sniffer"), 19); }
        if (k == 60) virtual_call<void>(look(lab, "Sniffer.autoRepeat"), 2, 0);
        draw("Sniffer");
        if (k % 10 == 9) { values_of("sniffer", look(lab, "Sniffer")); values_of("counters", look(lab, "s")); }
        if (k == 109) virtual_call<void>(look(lab, "Sniffer"), 20);
        for (const PlayerInput& i : menus::application()->inputs) std::fprintf(out, "%x %x %x %x %.9g %.9g|", i.held, i.changed, i.stick_held, i.stick_changed, double(i.last_x), double(i.last_y));
        std::fputc('\n', out);
    } else if (s >= 545 && s < 556) { set_everything(lab, s - 545); values_of("set all", lab); component(lab)->visible.value = 0; }
    else if (s == 558) { // a library, twice, then away
        plain_<void>(at("open_library"));
        method<void>(at("load_library"), original::menu_library(), original::kPromptLibrary, static_cast<const char*>(original::kPromptLibraryPath), static_cast<Action*>(nullptr));
        method<void>(at("load_library"), original::menu_library(), original::kPromptLibrary, static_cast<const char*>(original::kPromptLibraryPath), static_cast<Action*>(nullptr));
        plain_<void>(at("close_library"));
        std::fprintf(out, "== library\n"); dump(original::menu_library(), 0, false);
        for (const Named& n : named) OriginalAt<void(Slot*, uint32_t), At::None, At::Esi>{at("Slot::set_name_hash")}(n.library, n.name);
    } else if (s == 560) { // removed at the end of the update
        auto* const r = static_cast<ToRemove*>(menus::take(sizeof(ToRemove)));
        r->slot = {guest::to_guest(lab)};
        zge::push_back(&menus::application()->to_remove, r);
        method<void>(at("Application::set_pad"), menus::application(), 1u, static_cast<Pad*>(nullptr));
    } else if (s == 565) { method<void>(at("Application::remove_function"), menus::application(), static_cast<const char*>(text("labcall"))); values_of("end", look(root(), "LabEnd")); look(root(), "LabEnd")->remove(); std::fprintf(out, "== root\n"); dump(root(), 0, true); }
    else if (s == 568) method<void>(at("clear_palette"), menus::application());
    else if (s == 570) { std::fprintf(out, "done\n"); std::fclose(out); out = nullptr; }
}
} // namespace
extern "C" void __real__ZN3xmn4game16interface_updateEv();
extern "C" void __wrap__ZN3xmn4game16interface_updateEv() {
    __real__ZN3xmn4game16interface_updateEv();
    static int waited = 0;
    static const char* const file = std::getenv("LAB");
    if (!file || !guest::on_guest_thread() || !menus::application() || ++waited < 200) return;
    static const bool opened = (out = std::fopen(file, "w")) != nullptr;
    if (opened && out) lab_step();
}
