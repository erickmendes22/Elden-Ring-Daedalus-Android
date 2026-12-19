// SPDX-License-Identifier: GPL-2.0-or-later
// g2-arm64: the on-screen gamepad (bbport_touchpad.h). Layout in units of the display height
// (1080 at 1080p), anchored to the screen's edges so phones of any aspect ratio get the same
// controls: the face buttons bottom right, L1/L2 and R1/R2 in the top corners, the D-pad on the
// left, L3/R3 at the bottom centre, the touch pad button and Options at the top. A finger that
// In Elden Ring only the fixed stick circles accept analog touches. Elsewhere a free touch drives the left stick on the left half (the stick appears under it) or
// turns the camera on the right half (its movement becomes right stick deflection for that
// frame, as mobile shooters do). Fingers are followed by id, so several work at once.
#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <mutex>

#include "imgui.h"
#include "bbport_locale.h"

#include "bbport_settings.h"
#include "elden_a1.h"
#include "bbport_touchpad.h"
#include "bbport_touch_layout.h"

extern "C" void runtime_touch_pad(uint32_t buttons, const int sticks[4], uint8_t l2, uint8_t r2);
extern "C" int runtime_gamepad_connected(void);

namespace BbOverlay {

namespace {

// OrbisPadData button bits (src/runtime_pad.c).
enum : uint32_t {
    BtnL3 = 0x2, BtnR3 = 0x4, BtnOptions = 0x8, BtnUp = 0x10, BtnRight = 0x20, BtnDown = 0x40,
    BtnLeft = 0x80, BtnL2 = 0x100, BtnR2 = 0x200, BtnL1 = 0x400, BtnR1 = 0x800,
    BtnTriangle = 0x1000, BtnCircle = 0x2000, BtnCross = 0x4000, BtnSquare = 0x8000,
    BtnTouchpad = 0x100000,
};

/// PlayStation labels and button bits; all geometry lives in bbport_touch_layout.h.
enum class Glyph { Text, Cross, Circle, Square, Triangle };
struct Control {const char* label;uint32_t bit;Glyph glyph;};
constexpr Control Controls[]={
    {"",BtnTriangle,Glyph::Triangle},{"",BtnCircle,Glyph::Circle},
    {"",BtnCross,Glyph::Cross},{"",BtnSquare,Glyph::Square},
    {"L2",BtnL2,Glyph::Text},{"L1",BtnL1,Glyph::Text},
    {"R2",BtnR2,Glyph::Text},{"R1",BtnR1,Glyph::Text},
    {"PAD",BtnTouchpad,Glyph::Text},{"II",BtnOptions,Glyph::Text},
    {"L3",BtnL3,Glyph::Text},{"R3",BtnR3,Glyph::Text},
};
constexpr int ControlCount=int(sizeof(Controls)/sizeof(Controls[0]));

// The D-pad: a plus on the left, above the stick's usual place.
// The shared geometry solver expands spacing with button size and reserves the HUD.

// The camera drag: full right stick deflection at this finger speed (display heights per second)
// times the sensitivity setting; slower drags turn proportionally slower. Independent of the
// frame rate (the deflection is the finger's speed over the time since the last frame).
constexpr float LookFullSpeed = 0.5f;
constexpr float EdgeZone = 0.03f;   // the menu's swipe-in strip (AndroidTouch)
constexpr double MinHold = 0.09;    // seconds a tapped button stays pressed (a tap can be shorter than a frame)

enum class Kind { None, Button, Dpad, Stick, Look };

double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct Finger {
    SDL_FingerID id = 0;
    bool down = false;
    bool lifted = false;            // released before MinHold: still pressed until then
    double down_time = 0.0;
    Kind kind = Kind::None;
    int control = -1;               // Controls index for Kind::Button
    float x0 = 0, y0 = 0;           // where it landed (normalized)
    float x = 0, y = 0;             // where it is
    float look_dx = 0, look_dy = 0; // normalized travel since the last frame (Kind::Look)
    float look_vx = 0, look_vy = 0; // the smoothed deflection (Kind::Look)
};

std::mutex fingers_mutex;
Finger fingers[10];
bool was_active = false;
double last_push = 0.0;

float Width = 1920.0f, Height = 1080.0f;

BbTouchLayout::Layout layout;
BbTouchLayout::Rect hud_bounds;
static thread_local BbTouchLayout::LayoutCache pad_geometry;
ImVec2 Centre(const Control& c) {
    const auto& slot=layout.slots[&c-Controls];return {slot.x,slot.y};
}
bool Hits(const Control& c,float px,float py,float) {
    const auto& slot=layout.slots[&c-Controls];
    const float dx=px-slot.x,dy=py-slot.y;
    if(slot.circle)return dx*dx+dy*dy<=slot.w*slot.w*.25f;
    return std::abs(dx)<=slot.w*.5f && std::abs(dy)<=slot.h*.5f;
}
uint32_t DpadBits(float px,float py,float) {
    const uint32_t bits[]={BtnUp,BtnDown,BtnLeft,BtnRight};
    for(int i=0;i<4;++i){const auto& slot=layout.slots[12+i];float dx=px-slot.x,dy=py-slot.y;
        if(dx*dx+dy*dy<=slot.w*slot.w*.25f)return bits[i];}
    return 0;
}

Finger* Find(SDL_FingerID id) {
    for (auto& f : fingers) {
        if (f.down && !f.lifted && f.id == id) return &f;
    }
    return nullptr;
}

Finger* Free() {
    for (auto& f : fingers) {
        if (!f.down) return &f;
    }
    return nullptr;
}

/// The pad state of this frame to the runtime (fingers_mutex held).
void Push(bool neutral) {
    uint32_t buttons = 0;
    int sticks[4] = {-1, -1, -1, -1};
    uint8_t l2 = 0, r2 = 0;
    const double now = Now();
    const float dt = float(std::clamp(now - last_push, 0.004, 0.1));
    last_push = now;
    if (!neutral) {
        const float scale = layout.scale;
        const float sensitivity = std::clamp(BbSettings::Get().touch_pad_look.load(), 0.25f, 4.0f);
        for (auto& f : fingers) {
            if (f.down && f.lifted && now - f.down_time >= MinHold) {
                f.down = f.lifted = false; // a short tap held long enough
            }
            if (!f.down) continue;
            switch (f.kind) {
            case Kind::Button:
                buttons |= Controls[f.control].bit;
                if (Controls[f.control].bit == BtnL2) l2 = 255;
                if (Controls[f.control].bit == BtnR2) r2 = 255;
                break;
            case Kind::Dpad:
                buttons |= DpadBits(f.x * Width, f.y * Height, scale);
                break;
            case Kind::Stick: {
                const float r = layout.slots[16].w*.5f;
                float dx = (f.x - f.x0) * Width / r, dy = (f.y - f.y0) * Height / r;
                const float len = std::sqrt(dx * dx + dy * dy);
                if (len > 1.0f) { dx /= len; dy /= len; }
                sticks[0] = int(std::lround(128.0f + dx * 127.0f));
                sticks[1] = int(std::lround(128.0f + dy * 127.0f));
                break;
            }
            case Kind::Look: {
                // the finger's speed since the last frame: the camera turns while it moves
                const float full = LookFullSpeed * Height / sensitivity; // pixels per second
                // finger events and frames tick at different rates: smooth over ~2 frames
                f.look_vx = 0.5f * f.look_vx + 0.5f * (f.look_dx * Width / dt / full);
                f.look_vy = 0.5f * f.look_vy + 0.5f * (f.look_dy * Height / dt / full);
                float dx = std::clamp(f.look_vx, -1.0f, 1.0f);
                float dy = std::clamp(f.look_vy, -1.0f, 1.0f);
                if(BbSettings::Get().elden_ring || !BbSettings::Get().touch_mobile) {
                    const float radius=layout.slots[17].w*.5f/sensitivity;
                    dx=(f.x-f.x0)*Width/radius;dy=(f.y-f.y0)*Height/radius;
                    const float length=std::sqrt(dx*dx+dy*dy);
                    if(length>1){dx/=length;dy/=length;}
                }
                f.look_dx = f.look_dy = 0.0f;
                sticks[2] = int(std::lround(128.0f + dx * 127.0f));
                sticks[3] = int(std::lround(128.0f + dy * 127.0f));
                break;
            }
            case Kind::None:
                break;
            }
        }
        for (int& s : sticks) {
            if (s >= 0) s = std::clamp(s, 0, 255);
        }
    }
    runtime_touch_pad(buttons, sticks, l2, r2);
}

void DrawGlyph(ImDrawList* dl, Glyph glyph, ImVec2 c, float r, ImU32 colour, float thick) {
    switch (glyph) {
    case Glyph::Cross:
        dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), colour, thick);
        dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), colour, thick);
        break;
    case Glyph::Circle:
        dl->AddCircle(c, r, colour, 32, thick);
        break;
    case Glyph::Square:
        dl->AddRect(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), colour, 0.0f, 0, thick);
        break;
    case Glyph::Triangle:
        dl->AddTriangle(ImVec2(c.x, c.y - r * 1.1f), ImVec2(c.x + r * 1.05f, c.y + r * 0.8f),
                        ImVec2(c.x - r * 1.05f, c.y + r * 0.8f), colour, thick);
        break;
    case Glyph::Text:
        break;
    }
}

static bool CustomPad() {
    const auto& s=BbSettings::Get();
    return s.elden_ring && !s.er_classic.load(std::memory_order_relaxed);
}

ImFontAtlasRectId art=ImFontAtlasRectId_Invalid;

bool Sprite(int i, ImDrawList* dl, float alpha, bool pressed) {
    ImFontAtlasRect rect;
    auto* atlas=ImGui::GetIO().Fonts;
    if(art==ImFontAtlasRectId_Invalid || !atlas->GetCustomRect(art,&rect))return false;
    const auto& k=layout.slots[i];
    const float radius=k.w*.5f;
    const float half=radius*64.f/((i==8||i==9)?59.f:i>=12?54.f:55.f);
    const float u=rect.x+(i%4)*128, v=rect.y+(i/4)*128;
    const auto uv=atlas->TexUvScale;
    const int opacity=int(255*std::min(1.f,alpha*1.28f));
    dl->AddImage(atlas->TexRef,{k.x-half,k.y-half},{k.x+half,k.y+half},
                 {u*uv.x,v*uv.y},{(u+128)*uv.x,(v+128)*uv.y},IM_COL32(255,255,255,opacity));
    if(pressed)dl->AddCircleFilled({k.x,k.y},std::min(k.w,k.h)*.46f,IM_COL32(255,194,65,105),24);
    return true;
}

void Draw(float alpha, float scale) {
    const bool custom=CustomPad();
    // Lift contrast at the default opacity, while preserving the slider endpoints.
    if (custom) alpha=std::sqrt(alpha);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    const float H = Height;
    const auto col = [alpha](int a) { return IM_COL32(232, 229, 216, int(alpha * float(a))); };
    const auto fill = [alpha](bool on) { return on ? IM_COL32(187,145,68,int(alpha*170)) : IM_COL32(8,15,13,int(alpha*125)); };
    const float text_size = 0.036f * H * scale;
    const auto gold = [alpha](int a) { return IM_COL32(228,193,124,int(alpha*a)); };
    const auto shadow = [alpha](int a) { return IM_COL32(0, 0, 0, int(alpha * float(a))); };
    const auto label = [&](const char* text, ImVec2 at, float size) {
        const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
        const ImVec2 pos(at.x - ts.x * 0.5f, at.y - ts.y * 0.5f);
        const float o = std::max(1.0f, size * 0.05f); // a dark shadow: white text over a bright scene
        dl->AddText(font, size, ImVec2(pos.x + o, pos.y + o), shadow(200), text);
        dl->AddText(font, size, pos, col(250), text);

    };
    uint32_t held = 0;
    {
        std::scoped_lock lock{fingers_mutex};
        for (const auto& f : fingers) {
            if (!f.down) continue;
            if (f.kind == Kind::Button) held |= Controls[f.control].bit;
            if (f.kind == Kind::Dpad) held |= DpadBits(f.x * Width, f.y * H, scale);

        }
    }
    const float line = std::max(1.0f, 2.5f * scale * H/1080.0f);
    for (const auto& c : Controls) {
        const ImVec2 centre = Centre(c);
        const bool on = held & c.bit;
        if(custom && Sprite(int(&c-Controls),dl,alpha,on))continue;
        if (layout.slots[&c-Controls].circle) {
            const float r = layout.slots[&c-Controls].w*.5f;
            const auto tint=[&](int a) {
                const int opacity=int(a*(.45f+.55f*alpha));
                switch(c.glyph){
                case Glyph::Triangle:return IM_COL32(133,211,181,opacity);
                case Glyph::Circle:return IM_COL32(235,128,145,opacity);
                case Glyph::Cross:return IM_COL32(142,168,255,opacity);
                case Glyph::Square:return IM_COL32(210,153,214,opacity);
                default:return col(a);
                }
            };
            dl->AddCircleFilled(centre,r,on?tint(130):IM_COL32(7,22,21,int(148*alpha)),32);
            dl->AddCircle(centre,r,on?tint(255):gold(200),32,on?line*1.5f:line);
            if (on) dl->AddCircle(centre,r*.86f,gold(250),32,line);
            if(c.glyph!=Glyph::Text)DrawGlyph(dl,c.glyph,centre,r*.40f,tint(255),line*1.55f);

        } else {
            const auto box=layout.slots[&c-Controls].Bounds();
            const ImVec2 a(box.left,box.top);
            const ImVec2 b(box.right,box.bottom);
            const float h=b.y-a.y;
            const float rounding = h*.34f;
            dl->AddRectFilled(a,b,on?gold(188):IM_COL32(8,22,21,int(156*alpha)),rounding);
            dl->AddRect(a,b,gold(on?255:190),rounding,0,line);
            if (c.bit==BtnTouchpad) {
                // Dotted pad and pause bars distinguish the two central buttons.
                for (int x=-2;x<=2;++x) for(int y=-1;y<=1;++y)
                    dl->AddCircleFilled({centre.x+x*h*.28f,centre.y+y*h*.19f},h*.039f,col(224),6);
                continue;
            }
            if (c.bit==BtnOptions) {
                for(int side : {-1,1}) {
                    float x=centre.x+side*h*.11f;
                    dl->AddLine({x,centre.y-h*.20f},{x,centre.y+h*.20f},col(245),h*.115f);
                }
                continue;
            }
            if (c.bit==BtnL2 || c.bit==BtnR2) {
                dl->AddLine({centre.x-h*.36f,b.y-h*.10f},{centre.x+h*.36f,b.y-h*.10f},gold(215),line);
            }
        }
        if (c.glyph == Glyph::Text) {
            label(c.label, centre, layout.slots[&c-Controls].circle ? text_size*.78f : text_size);
        }
    }
    // the D-pad
    {

        const struct { uint32_t bit;float x,y; } keys[] = {
            {BtnUp,0,-1},{BtnDown,0,1},{BtnLeft,-1,0},{BtnRight,1,0}};
        int key_index=12;
        for(const auto& key:keys) {
            const bool on=held&key.bit;
            const auto& slot=layout.slots[key_index++];
            const float r=slot.w*.5f;
            if(custom && Sprite(key_index-1,dl,alpha,on))continue;
            const ImVec2 centre(slot.x,slot.y);
            const ImVec2 a(centre.x-r*.91f,centre.y-r*.91f);
            const ImVec2 b(centre.x+r*.91f,centre.y+r*.91f);
            dl->AddRectFilled(a,b,custom && !on ? IM_COL32(6,15,14,int(220*alpha)) : fill(on),r*.50f);
            dl->AddRect(a,b,gold(on?255:185),r*.50f,0,line);
            const float size=r*(custom?.405f:.32f);
            ImVec2 tip,b1,b2;
            if(key.bit==BtnUp){tip={centre.x,centre.y-size};b1={centre.x-size,centre.y+size};b2={centre.x+size,centre.y+size};}
            else if(key.bit==BtnDown){tip={centre.x,centre.y+size};b1={centre.x-size,centre.y-size};b2={centre.x+size,centre.y-size};}
            else if(key.bit==BtnLeft){tip={centre.x-size,centre.y};b1={centre.x+size,centre.y-size};b2={centre.x+size,centre.y+size};}
            else {tip={centre.x+size,centre.y};b1={centre.x-size,centre.y-size};b2={centre.x-size,centre.y+size};}
            dl->AddTriangleFilled(tip,b1,b2,col(245));
        }
    }

    // Twin analogs like the original console layout. No game-specific action names:
    // all three games and their menu prompts keep their real PlayStation mappings.
    for(int side=0;side<2;++side) {
        const float radius=layout.slots[16+side].w*.5f, knob=radius*.5f;
        ImVec2 centre(layout.slots[16+side].x,layout.slots[16+side].y), point=centre;
        bool down=false;
        {
            std::scoped_lock lock{fingers_mutex};
            for(const auto& f:fingers) {
                if(!f.down || f.kind!=(side?Kind::Look:Kind::Stick))continue;
                down=true;
                if(!BbSettings::Get().elden_ring) centre=ImVec2(f.x0*Width,f.y0*H);
                float dx=f.x*Width-centre.x,dy=f.y*H-centre.y;
                const float length=std::sqrt(dx*dx+dy*dy);
                if(length>radius){dx*=radius/length;dy*=radius/length;}
                point=ImVec2(centre.x+dx,centre.y+dy);
            }
        }
        if(custom){
            dl->AddCircleFilled(centre,radius,IM_COL32(19,31,28,int(166*alpha)),48);
            dl->AddCircle(centre,radius,gold(255),48,line*1.3f);
            dl->AddCircle(centre,radius*.88f,gold(215),48,line*.7f);
            for(int i=0;i<8;++i){
                const float x=centre.x+radius*std::cos(i*.78539816f),y=centre.y+radius*std::sin(i*.78539816f);
                const float d=radius*(i%2?.036f:.08f);
                dl->AddQuadFilled({x-d,y},{x,y-d},{x+d,y},{x,y+d},gold(255));
            }
            dl->AddCircleFilled(point,knob,IM_COL32(13,20,16,220),32);
            dl->AddCircle(point,knob,gold(255),32,line*1.6f);
            dl->AddCircle(point,knob*.90f,gold(200),32,line*.7f);
            label(side?"R":"L",point,knob*.82f);
            continue;
        }
        dl->AddCircleFilled(centre,radius,IM_COL32(7,21,19,int((custom?192:132)*alpha)),40);
        dl->AddCircle(centre,radius,gold(down?228:custom?215:145),40,custom?line*1.5f:line);
        for (int side : {-1,1}) {
            const float d=side*radius;
            dl->AddLine({centre.x+d*.77f,centre.y},{centre.x+d*.94f,centre.y},gold(209),line);
            dl->AddLine({centre.x,centre.y+d*.77f},{centre.x,centre.y+d*.94f},gold(209),line);
        }
        if(custom) {
            for(float dir:{-1.f,1.f}) {
                const float y=centre.y+dir*radius;
                dl->AddQuadFilled({centre.x,y-line*2.5f},{centre.x+line*1.6f,y},
                                  {centre.x,y+line*2.5f},{centre.x-line*1.6f,y},gold(235));
            }
        }
        dl->AddCircleFilled(point,knob,fill(down),32);
        dl->AddCircle(point,knob,gold(down?250:195),32,line);
        if(!down)label(side?"R":"L",point,text_size*.62f);
    }
}

} // namespace

// SDL input and present both hold imgui_mutex. Gameplay uses a cached copy;
// no settings parsing, validation or allocations in the steady-state draw loop.
namespace {
using BbTouchLayout::Layout;
using BbTouchLayout::Slot;
using BbTouchLayout::Rect;
using Profile = std::array<uint64_t,18>;
Rect lastHud;
struct Editor {
    bool active=false, bottom=false, pinch=false;
    int selected=-1, command=-1;
    SDL_FingerID first{}, second{};
    float w{},h{}, dx{},dy{}, x{},y{}, distance{}, ratio{};
    Layout base{}, draft{};
    Rect hud{};
    Slot original{};
    Profile changes{};
    std::array<Rect,4> buttons{};
} edit;

Profile ReadProfile() {
    Profile result{};
    auto& src=BbSettings::Get().er_layout[CustomPad()?0:1];
    for(size_t i=0;i<result.size();++i)result[i]=src[i].load();
    return result;
}
void WriteProfile(const Profile& p) {
    auto& dst=BbSettings::Get().er_layout[CustomPad()?0:1];
    for(size_t i=0;i<p.size();++i)dst[i]=p[i];
    ++BbSettings::Get().er_layout_revision;
}
uint64_t Encode(const Slot& a,const Slot& base,float w,float h) {
    return (uint64_t(std::lround(a.x/w*65535))<<32) |
           (uint64_t(std::lround(a.y/h*65535))<<16) |
           uint64_t(std::lround(a.w/base.w*10000));
}
bool Compose(Layout& target,const Profile& p,float w,float h,Rect hud) {
    Layout next=target;
    for(size_t i=0;i<p.size();++i)if(const auto v=p[i]) {
        const unsigned factor=v&65535;
        if((v>>48)||factor<6000||factor>18000)return false;
        auto& a=next.slots[i];
        a.x=float(v>>32)*w/65535.f;a.y=float((v>>16)&65535)*h/65535.f;
        a.w*=factor*.0001f;a.h*=factor*.0001f;
        if(a.Bounds().left<w*.03f || a.Bounds().right>w*.97f)return false;
    }
    if(!BbTouchLayout::Valid(next,w,h,hud))return false;
    target=next;
    return true;
}
bool Inside(Rect b,float x,float y){
    return x>=b.left && x<=b.right && y>=b.top && y<=b.bottom;
}
bool Candidate(Layout& out,Profile& p){
    out=edit.base;p=edit.changes;
    const int i=edit.selected;
    p[i]=Encode(edit.draft.slots[i],edit.base.slots[i],edit.w,edit.h);
    return Compose(out,p,edit.w,edit.h,edit.hud);
}
void DiscardGesture(){
    if(edit.selected>=0)edit.draft.slots[edit.selected]=edit.original;
    edit.selected=edit.command=-1;edit.pinch=false;
}
}

bool TouchEditing(){return edit.active;}
void CancelTouchEditor(){edit={};}
void ResetTouchProfile(){WriteProfile({});}
void BeginTouchEditor(){
    TouchPadReset();
    edit={};edit.active=true;
    const auto size=ImGui::GetIO().DisplaySize;
    edit.w=size.x;edit.h=size.y;
    edit.hud=BbSettings::Get().show_fps ? lastHud : Rect{};
    edit.base=BbTouchLayout::Build(edit.w,edit.h,BbSettings::Get().touch_pad_scale,edit.hud,CustomPad());
    edit.draft=edit.base;edit.changes=ReadProfile();
    if(!Compose(edit.draft,edit.changes,edit.w,edit.h,edit.hud))edit.changes={};
}

void EditTouchEvent(const SDL_Event& e){
    if(!edit.active)return;
    const auto id=e.tfinger.fingerID;
    const float x=e.tfinger.x*edit.w,y=e.tfinger.y*edit.h;
    if(!std::isfinite(x)||!std::isfinite(y))return;
    if(e.type==SDL_EVENT_FINGER_CANCELED){DiscardGesture();return;}
    if(e.type==SDL_EVENT_FINGER_DOWN){
        if(edit.command>=0)return;
        if(edit.selected>=0){
            if(id!=edit.first && !edit.pinch){
                edit.distance=std::hypot(x-edit.x,y-edit.y);
                if(edit.distance<edit.h*.015f)return;
                edit.second=id;edit.pinch=true;
                edit.ratio=edit.draft.slots[edit.selected].w/edit.base.slots[edit.selected].w;
            }
            return;
        }
        edit.first=id;edit.x=x;edit.y=y;
        for(int k=0;k<4;++k)if(Inside(edit.buttons[k],x,y)){edit.command=k;return;}
        for(int i=0;i<18;++i){
            const auto& a=edit.draft.slots[i];
            if(!Inside(a.Bounds(),x,y) || (a.circle && std::hypot(x-a.x,y-a.y)>a.w*.5f))continue;
            edit.original=a;edit.selected=i;edit.dx=a.x-x;edit.dy=a.y-y;return;
        }
        return;
    }
    if(edit.command>=0 && id==edit.first && e.type==SDL_EVENT_FINGER_UP){
        int k=edit.command;edit.command=-1;
        if(!Inside(edit.buttons[k],x,y)||std::hypot(x-edit.x,y-edit.y)>edit.h*.025f)return;
        if(k==0)CancelTouchEditor();
        if(k==1){edit.draft=edit.base;edit.changes={};}
        if(k==2)edit.bottom=!edit.bottom;
        if(k==3){WriteProfile(edit.changes);BbSettings::Save();CancelTouchEditor();}
        return;
    }
    const int i=edit.selected;
    if(i<0 || (id!=edit.first && !(edit.pinch && id==edit.second)))return;
    auto& a=edit.draft.slots[i];
    if(e.type==SDL_EVENT_FINGER_MOTION){
        if(id==edit.first){edit.x=x;edit.y=y;}
        else {
            float factor=std::clamp(edit.ratio*std::hypot(x-edit.x,y-edit.y)/edit.distance,.6f,1.8f);
            a.w=edit.base.slots[i].w*factor;a.h=edit.base.slots[i].h*factor;
        }
        float mx=.031f*edit.w+a.w*.5f,my=.001f*edit.h+a.h*.5f;
        if(mx>=edit.w*.5f||my>=edit.h*.5f){DiscardGesture();return;}
        a.x=std::clamp(edit.x+edit.dx,mx,edit.w-mx);
        a.y=std::clamp(edit.y+edit.dy,my,edit.h-my);
    } else if(e.type==SDL_EVENT_FINGER_UP){
        if(id!=edit.first){edit.pinch=false;return;}
        Layout next;Profile p;
        if(Candidate(next,p)){edit.changes=p;edit.draft=next;}
        else a=edit.original;
        edit.selected=-1;edit.pinch=false;
    }
}

void DrawTouchEditor(){
    const auto size=ImGui::GetIO().DisplaySize;
    if(size.x!=edit.w||size.y!=edit.h){CancelTouchEditor();return;}
    auto* dl=ImGui::GetForegroundDrawList();
    dl->AddRectFilled({0,0},size,IM_COL32(0,10,8,138));
    {
        std::scoped_lock lock{fingers_mutex};
        Width=size.x;Height=size.y;layout=edit.draft;
    }
    Draw(.95f,layout.scale);
    const auto gold=IM_COL32(234,202,138,255);
    auto outline=[&](Rect b,ImU32 color){
        dl->AddRect({b.left,b.top},{b.right,b.bottom},color,size.y*.012f,0,size.y*.003f);
    };
    outline(layout.slots[18].Bounds(),gold);
    if(edit.hud.right>edit.hud.left)outline(edit.hud,gold);
    if(edit.selected>=0){
        Layout next;Profile p;
        outline(layout.slots[edit.selected].Bounds(),Candidate(next,p)?gold:IM_COL32(255,70,55,255));
    }
    float w=size.x,h=size.y,top=edit.bottom?h*.865f:h*.01f;
    auto text=[&](const char* str,float cx,float cy,float maxWidth,ImU32 col){
        auto* f=ImGui::GetFont();
        float px=h*.026f;
        auto t=f->CalcTextSizeA(px,FLT_MAX,0,str);
        if(t.x>maxWidth){px*=maxWidth/t.x;t=f->CalcTextSizeA(px,FLT_MAX,0,str);}
        dl->AddText(f,px,{cx-t.x*.5f,cy-t.y*.5f},col,str);
    };
    dl->AddRectFilled({w*.145f,top},{w*.855f,top+h*.125f},IM_COL32(7,26,23,252),h*.016f);
    text(BbLocale::Text("Drag to move · two fingers to resize"),w*.5f,top+h*.025f,w*.68f,gold);
    const char* labels[]={"Cancel","Reset controls","","Apply"};
    const float stops[]={.15f,.34f,.59f,.65f,.85f};
    for(int k=0;k<4;++k){
        Rect b{w*(stops[k]+.003f),top+h*.047f,w*(stops[k+1]-.003f),top+h*.117f};
        edit.buttons[k]=b;
        dl->AddRectFilled({b.left,b.top},{b.right,b.bottom},k==3?gold:IM_COL32(43,62,49,255),h*.012f);
        if(k==2){
            float x=(b.left+b.right)*.5f,y=(b.top+b.bottom)*.5f,dy=h*(edit.bottom?-.006f:.006f);
            for(float side:{-1.f,1.f})dl->AddLine({x+side*h*.013f,y-dy},{x,y+dy},gold,h*.003f);
            continue;
        }
        text(BbLocale::Text(labels[k]),(b.left+b.right)*.5f,(b.top+b.bottom)*.5f,
             b.right-b.left-h*.018f,k==3?IM_COL32(10,22,18,255):IM_COL32(255,247,228,255));
    }
}

// Upload the approved controls once. Fetch fresh UVs on each draw because
// ImGui can resize the atlas as new font glyphs are encountered.
bool InitEldenTouchArt() {
    auto* atlas=ImGui::GetIO().Fonts;
    ImFontAtlasRect rect;
    art=atlas->AddCustomRect(512,512,&rect);
    if(art==ImFontAtlasRectId_Invalid || atlas->TexData->BytesPerPixel!=4){
        art=ImFontAtlasRectId_Invalid;
        return false;
    }
    const auto index=[](char c){return c>='a'?c-'a'+36:c>='A'?c-'A'+10:c>='0'?c-'0':c=='+'?62:63;};
    int at=0;
    for(auto* p=EldenA1::pixels;*p;){
        int count=1;
        if(*p=='~'){++p;count=index(*p++)+1;}
        int color=index(*p++);
        const auto& c=EldenA1::palette[color];
        while(count-->0){
            auto* pixel=static_cast<ImU32*>(atlas->TexData->GetPixelsAt(rect.x+at%512,rect.y+at/512));
            *pixel=IM_COL32(c[0],c[1],c[2],c[3]);
            ++at;
        }
    }
    return at==512*512;
}

bool TouchPadActive() {
    const int mode = BbSettings::Get().touch_pad.load();
    return mode == 1 || (mode == 2 && !runtime_gamepad_connected());
}

bool TouchPadEvent(const SDL_Event& event) {
    std::scoped_lock lock{fingers_mutex};
    const float scale = layout.scale;
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN: {
        const float px = event.tfinger.x * Width, py = event.tfinger.y * Height;
        int control = -1;
        for (int i = 0; i < ControlCount; ++i) {
            if (Hits(Controls[i], px, py, scale)) {
                control = i;
                break;
            }
        }
        // the menu's swipe-in strip, unless the finger is on a control there (R1, R2)
        if (control < 0 && event.tfinger.x >= 1.0f - EdgeZone) return false;
        Finger* f = Free();
        if (!f) return false;
        *f = Finger{};
        f->id = event.tfinger.fingerID;
        f->down = true;
        f->down_time = Now();
        f->x = f->x0 = event.tfinger.x;
        f->y = f->y0 = event.tfinger.y;
        if (control >= 0) {
            f->kind = Kind::Button;
            f->control = control;
        } else if (DpadBits(px, py, scale)) {
            f->kind = Kind::Dpad;
        } else if (BbSettings::Get().elden_ring) {
            // Use the exact same centres and radii as the two visible bases.
            f->down = false;
            for (int side=0; side<2; ++side) {
                const auto& base=layout.slots[16+side];
                const float dx=px-base.x, dy=py-base.y, radius=base.w*.5f;
                if (radius<=0 || dx*dx+dy*dy>radius*radius) continue;
                const Kind kind=side ? Kind::Look : Kind::Stick;
                for (const auto& other:fingers)
                    if (other.down && other.kind==kind) return false;
                f->kind=kind;
                f->x0=base.x/Width;
                f->y0=base.y/Height;
                f->down=true;
                return true;
            }
            return false;
        } else {
            f->kind = event.tfinger.x < 0.5f ? Kind::Stick : Kind::Look;
        }
        return true;
    }
    case SDL_EVENT_FINGER_MOTION: {
        Finger* f = Find(event.tfinger.fingerID);
        if (!f) return false;
        if (f->kind == Kind::Look) {
            f->look_dx += event.tfinger.x - f->x;
            f->look_dy += event.tfinger.y - f->y;
        }
        f->x = event.tfinger.x;
        f->y = event.tfinger.y;
        return true;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        Finger* f = Find(event.tfinger.fingerID);
        if (!f) return false;
        if ((f->kind == Kind::Button || f->kind == Kind::Dpad) && Now() - f->down_time < MinHold &&
            event.type == SDL_EVENT_FINGER_UP) {
            f->lifted = true; // pressed until MinHold (Push)
        } else {
            f->down = false;
        }
        return true;
    }
    default:
        return false;
    }
}

void TouchPadFrame(float width, float height) {
    const bool active = TouchPadActive();
    if (!active) {
        if (was_active) TouchPadReset();
        was_active = false;
        return;
    }
    was_active = true;
    const auto& s = BbSettings::Get();
    const float alpha = std::clamp(s.touch_pad_alpha.load(), 0.1f, 1.0f);
    const bool custom=CustomPad();
    const float requested=s.touch_pad_scale.load();
    const auto& next=pad_geometry.Get(width,height,requested,hud_bounds,custom);
    const Layout* activeLayout=&next;
    if(s.elden_ring){
        lastHud=hud_bounds;
        static thread_local Layout adjusted;
        static thread_local unsigned generation=0, revision=0;
        const unsigned current=s.er_layout_revision.load();
        if(generation!=pad_geometry.generation || revision!=current) {
            generation=pad_geometry.generation;
            revision=current;
            adjusted=next;
            Compose(adjusted,ReadProfile(),width,height,hud_bounds);
        }
        activeLayout=&adjusted;
    }
    {
        std::scoped_lock lock{fingers_mutex};
        layout=*activeLayout;
        Width=width; Height=height;
        if(s.elden_ring) for(auto& f:fingers) {
            if(!f.down || (f.kind!=Kind::Stick && f.kind!=Kind::Look)) continue;
            const auto& base=layout.slots[f.kind==Kind::Stick ? 16 : 17];
            f.x0=base.x/width;
            f.y0=base.y/height;
        }
        Push(false);
    }
    Draw(alpha, layout.scale);
}

BbTouchLayout::Rect TouchPadMenuRect(float width,float height) {
    return pad_geometry.Get(width,height,BbSettings::Get().touch_pad_scale.load(),hud_bounds,CustomPad()).slots[18].Bounds();
}

void TouchPadReserveHud(float left,float top,float right,float bottom) {
    hud_bounds={left,top,right,bottom};
}

void TouchPadReset() {
    std::scoped_lock lock{fingers_mutex};
    for (auto& f : fingers) f.down = f.lifted = false;
    Push(true);
}

} // namespace BbOverlay
