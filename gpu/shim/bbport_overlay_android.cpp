// SPDX-License-Identifier: GPL-2.0-or-later
// g2-arm64: the in-game menu for touch screens. The PC menu (bbport_overlay.cpp) is a floating
// window of combo boxes sized for a mouse; here the same BbSettings values are edited in a panel
// on the left for Elden Ring, on the right otherwise of the screen with rows a finger can hit, choices as rows of buttons, and
// Swipe right from the left edge, L3+R3 or Insert.

#include "bbport_locale.h"
#include <algorithm>
#include <atomic>
#include <cfloat>
#include <type_traits>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "imgui.h"

#include "bbport_overlay_android.h"
#include "bbport_settings.h"
#include "bbport_touchpad.h"
#include "bbport_touch_layout.h"
#include "core/emulator_settings.h"
#include "video_core/renderer_vulkan/vk_frame_capture.h"

extern "C" void runtime_restart(void);
extern "C" void runtime_mobile_action(int);

namespace BbOverlay {

namespace {

constexpr float TouchScale = 1.35f;   // on top of the display scale: 32 px text at 1080p
constexpr float PanelShare = 0.48f;  // of the screen width

std::atomic<float> panel_right_norm{1.f};
std::atomic<float> panel_left_norm{1.0f}; // the panel's left edge, 0..1 of the screen width
std::atomic<float> pending_scroll{0.0f};  // a finger's travel inside the panel, 0..1 of the height

// A change is written to bbport.ini a second after the last one, or when the panel closes
// (BbSettings::Save on every tap would rewrite the file while a slider is dragged).
bool dirty = false;
double last_change = 0.0;

void Changed() {
    dirty = true;
    last_change = ImGui::GetTime();
}

template <typename T>
void Store(std::atomic<T>& target, std::type_identity_t<T> value) {
    if (target.load() != value) {
        target.store(value);
        Changed();
    }
}

/// A row of equal buttons, the chosen one lit. Returns true when the choice changed.
bool Segmented(const char* id, int& value, const char* const* labels, int count,
               const bool* enabled = nullptr) {
    bool changed = false;
    const ImGuiStyle& style = ImGui::GetStyle();
    const float width =
        (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x * float(count - 1)) / float(count);
    ImGui::PushID(id);
    const float factor = BbSettings::Get().elden_ring ? style.FontScaleMain : 1.f;
    ImGui::PushFont(nullptr, ImGui::GetFontSize() * (BbSettings::Get().elden_ring ? .95f : .85f) / factor);
    for (int i = 0; i < count; ++i) {
        if (i) {
            ImGui::SameLine();
        }
        const bool selected = value == i;
        const bool usable = !enabled || enabled[i];
        ImGui::BeginDisabled(!usable);
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.77f,.64f,.39f,1));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.88f,.75f,.47f,1));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.08f,.11f,.08f,1));
        }
        if (ImGui::Button(BbLocale::Text(labels[i]), ImVec2(width, 0.0f)) && !selected) {
            value = i;
            changed = true;
        }
        if (selected) {
            ImGui::PopStyleColor(3);
        }
        ImGui::EndDisabled();
    }
    ImGui::PopFont();
    ImGui::PopID();
    return changed;
}

void Section(const char* title) {
    ImGui::Spacing();
    ImGui::SeparatorText(BbLocale::Text(title));
}

void Toggle(const char* label, std::atomic<bool>& value) {
    ImGui::PushID(label);
    const float font=ImGui::GetFontSize(),padding=font*.55f;
    const char* state=BbLocale::Text(value?"On":"Off");
    const float pill=std::max(font*2.4f,ImGui::CalcTextSize(state).x+padding*2);
    const float width=ImGui::GetContentRegionAvail().x;
    const float wrap=std::max(font*3,width-pill-padding*3);
    const auto text_size=ImGui::CalcTextSize(BbLocale::Text(label),nullptr,false,wrap);
    const float height=std::max(font*2.0f,text_size.y+padding*2);
    const auto start=ImGui::GetCursorScreenPos();
    if(ImGui::Button("##toggle",ImVec2(width,height))){
        value=!value;Changed();
        if(&value==&BbSettings::Get().fullscreen){BbSettings::Save();dirty=false;}
    }
    auto* dl=ImGui::GetWindowDrawList();
    dl->AddText(nullptr,font,ImVec2(start.x+padding,start.y+(height-text_size.y)*.5f),IM_COL32(240,235,221,255),BbLocale::Text(label),nullptr,wrap);
    const ImVec2 a(start.x+width-pill-padding,start.y+(height-font*1.4f)*.5f),b(a.x+pill,a.y+font*1.4f);
    dl->AddRectFilled(a,b,value?IM_COL32(199,164,99,255):IM_COL32(48,57,49,255),font*.5f);
    const auto ts=ImGui::CalcTextSize(state);
    dl->AddText(ImVec2(a.x+(pill-ts.x)*.5f,a.y+(b.y-a.y-ts.y)*.5f),value?IM_COL32(24,30,24,255):IM_COL32(210,209,195,255),state);
    ImGui::PopID();
}

void Slider(const char* label, std::atomic<float>& value, float lo, float hi,bool percent=false) {
    ImGui::PushID(label);
    ImGui::TextUnformatted(BbLocale::Text(label));
    float v=value.load()*(percent?100.f:1.f);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if(ImGui::SliderFloat("##value",&v,lo*(percent?100.f:1.f),hi*(percent?100.f:1.f),percent?"%.0f%%":"%.2f")) {
        value.store(v/(percent?100.f:1.f));Changed();
    }
    ImGui::PopID();
}

// Use wide, independent touch targets and draw the icons without a symbol font.
enum class Glyph { Play, Hud, Pad, Log, Capture, Exit };

bool DrawerRow(const char* key, Glyph icon, int expanded = -1) {
    const bool primary = icon == Glyph::Play, danger = icon == Glyph::Exit;
    const float em = ImGui::GetFontSize(), width = ImGui::GetContentRegionAvail().x;
    const auto origin = ImGui::GetCursorScreenPos();
    const char* label = BbLocale::Text(key);
    const float wrap = std::max(em, width - (expanded < 0 ? 3.3f : 4.6f)*em);
    const auto text = ImGui::CalcTextSize(label,nullptr,false,wrap);
    const float height = std::max(2.55f*em,text.y+em);
    ImGui::PushID(key);
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.87f,.74f,.46f,1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(.96f,.84f,.57f,1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(.76f,.61f,.36f,1));
    } else if (danger) ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.23f,.105f,.09f,1));
    const bool pressed=ImGui::Button("##action",{width,height});
    if (primary || danger) ImGui::PopStyleColor(primary ? 3 : 1);
    ImGui::PopID();
    auto* d=ImGui::GetWindowDrawList();
    const ImU32 ink=primary ? IM_COL32(22,31,28,255) : danger ? IM_COL32(255,187,162,255) : IM_COL32(240,233,213,255);
    const ImU32 accent=primary || danger ? ink : IM_COL32(226,194,129,255);
    const float x=origin.x+1.2f*em,y=origin.y+height*.5f,r=.48f*em,t=std::max(1.f,.08f*em);
    auto line=[&](float a,float b,float c,float e){d->AddLine({x+a*r,y+b*r},{x+c*r,y+e*r},accent,t);};
    switch(icon) {
    case Glyph::Play: d->AddTriangleFilled({x-r*.65f,y-r},{x+r,y},{x-r*.65f,y+r},accent);break;
    case Glyph::Hud: for(int i=-1;i<=1;++i)line(.7f*i,.8f,.7f*i,-.4f-.48f*i);break;
    case Glyph::Pad:
        d->AddRect({x-r*1.2f,y-r*.7f},{x+r*1.2f,y+r*.7f},accent,r*.45f,0,t);
        line(-.9f,0,-.2f,0);line(-.55f,-.35f,-.55f,.35f);
        d->AddCircleFilled({x+r*.5f,y},t*1.4f,accent);break;
    case Glyph::Log: line(0,-1,0,.45f);line(-.55f,-.1f,0,.45f);line(.55f,-.1f,0,.45f);line(-.9f,.95f,.9f,.95f);break;
    case Glyph::Capture:
        d->AddRect({x-r,y-r*.8f},{x+r,y+r*.8f},accent,r*.25f,0,t);
        d->AddCircle({x,y},r*.41f,accent,16,t);break;
    case Glyph::Exit: line(-.8f,-.9f,-.8f,.9f);line(-.3f,0,1,0);line(.4f,-.6f,1,0);line(.4f,.6f,1,0);break;
    }
    d->AddText(nullptr,em,{origin.x+2.45f*em,y-text.y*.5f},ink,label,nullptr,wrap);
    if(expanded>=0) {
        float cx=origin.x+width-em,dy=(expanded ? -1 : 1)*r*.32f;
        for(float sign:{-1.f,1.f})d->AddLine({cx+sign*r*.6f,y-dy},{cx,y+dy},accent,t);
    }
    return pressed;
}

void Note(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::TextWrapped("%s", BbLocale::Text(text));
    ImGui::PopStyleColor();
}

} // namespace

void AndroidMenuButton(float) {}

void AndroidMenu(float base_scale, float frame_ms, bool& keep_open) {
    if(TouchEditing()){DrawTouchEditor();return;}
    auto& s=BbSettings::Get();
    const bool spider_man=s.spider_man;
    const auto* viewport=ImGui::GetMainViewport();
    const float scale=base_scale*TouchScale;
    const float screen=viewport->WorkSize.x;
    const float width=std::floor(s.elden_ring
        ? std::min(screen, std::clamp(screen*.42f, 510.f*scale, 740.f*scale))
        : screen*PanelShare);
    const float left=s.elden_ring ? 0.f : screen-width;
    panel_left_norm.store(left/std::max(screen,1.f));
    panel_right_norm.store((left+width)/std::max(screen,1.f));
    if(s.elden_ring)
        ImGui::GetBackgroundDrawList()->AddRectFilled(viewport->WorkPos,
            {viewport->WorkPos.x+screen,viewport->WorkPos.y+viewport->WorkSize.y},IM_COL32(0,8,7,78));
    ImGui::SetNextWindowPos({viewport->WorkPos.x+left,viewport->WorkPos.y});
    ImGui::SetNextWindowSize({width,viewport->WorkSize.y});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(18*scale,14*scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(10*scale,9*scale));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(8*scale,10*scale));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,9*scale);
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize,18*scale);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize,12*scale);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,s.elden_ring ? ImVec4(.035f,.092f,.084f,.98f) : spider_man ? ImVec4(.07f,.07f,.10f,.98f) : ImVec4(.055f,.08f,.06f,.98f));
    ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.14f,.19f,.145f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(.25f,.30f,.20f,1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(.42f,.37f,.23f,1));
    ImGui::PushStyleColor(ImGuiCol_FrameBg,ImVec4(.11f,.16f,.12f,1));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab,ImVec4(.78f,.66f,.42f,1));
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive,ImVec4(.95f,.81f,.53f,1));
    ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.94f,.92f,.86f,1));
    // ImGui applies FontScaleMain to PushFont sizes. Avoid scaling twice on high-DPI screens.
    ImGui::PushFont(nullptr,s.elden_ring ? 20*TouchScale : 18*scale);
    const auto flags=ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoCollapse|ImGuiWindowFlags_NoSavedSettings;
    ImGui::GetIO().MouseDrawCursor=false;
    if(ImGui::Begin("##android_menu",nullptr,flags)) {
        static int tab=0;
        static int expanded=0;
        bool switched=false;
        if(s.elden_ring) {
            ImGui::TextColored({.91f,.79f,.52f,1},"ELDEN RING");
            if(frame_ms>0 && std::isfinite(frame_ms)) {
                char stats[64];
                const auto rates=s.menu_fps.load(std::memory_order_relaxed);
                const unsigned real=rates>>16, total=rates&65535;
                if(s.zero_factor>1 && real && total>real)
                    std::snprintf(stats,sizeof(stats),"FPS %u → %u   %.2f ms",real,total,1000.f/real);
                else if(real)std::snprintf(stats,sizeof(stats),"FPS %u   %.2f ms",real,1000.f/real);
                else std::snprintf(stats,sizeof(stats),"FPS --");
                const float x=width-ImGui::GetStyle().WindowPadding.x-ImGui::CalcTextSize(stats).x;
                if(x>ImGui::GetItemRectMax().x-ImGui::GetWindowPos().x+12*scale)ImGui::SameLine(x);
                ImGui::TextUnformatted(stats);
            }
            if(DrawerRow("Resume",Glyph::Play))keep_open=false;
        } else {
            const float resume_width=std::max(ImGui::CalcTextSize(BbLocale::Text("Resume")).x+24*scale,ImGui::GetContentRegionAvail().x*.34f);
            ImGui::TextColored(spider_man ? ImVec4(.98f,.55f,.53f,1) : ImVec4(.85f,.73f,.48f,1), "%s",
                               spider_man ? "SPIDER-MAN DAEDALUS" : "ELDEN RING DAEDALUS");
            ImGui::SameLine(width-ImGui::GetStyle().WindowPadding.x-resume_width);
            if(ImGui::Button(BbLocale::Text("Resume"),{resume_width,0}))keep_open=false;
            ImGui::Separator();
            const char* tabs[]={"Video","HUD","Controls"};
            switched=Segmented("tabs",tab,tabs,3);
        }
        const float footer=s.elden_ring ? 2.55f*ImGui::GetFontSize()+3*ImGui::GetStyle().ItemSpacing.y :
            ImGui::GetFrameHeightWithSpacing()+12*scale;
        ImGui::BeginChild("settings-scroll",{0,-footer},false);
        if(switched)ImGui::SetScrollY(0);
        if(const float travel=pending_scroll.exchange(0.f);travel!=0.f)ImGui::SetScrollY(ImGui::GetScrollY()-travel*viewport->WorkSize.y);
        if(s.elden_ring) {
            Section("Display");
            ImGui::TextUnformatted(BbLocale::Text("Fullscreen"));
            ImGui::SameLine(ImGui::GetWindowWidth()*.43f);
            const char* display_modes[]={"Off","On"};
            int fullscreen=s.fullscreen ? 1 : 0;
            if(Segmented("fullscreen",fullscreen,display_modes,2)){
                Store(s.fullscreen,fullscreen==1);
                BbSettings::Save();dirty=false;
            }
            Section("ZeroFG");
            const char* factors[]={"Off","2x","3x","4x"};
            int choice=std::clamp(s.zero_factor.load()-1,0,3);
            if(Segmented("zerofg",choice,factors,4)){
                Store(s.zero_factor,choice+1);
                s.menu_fps=0;
                s.zero_unavailable=false;
                BbSettings::Save();
                dirty=false;
            }
            if(choice && s.zero_unavailable)Note("ZeroFG unavailable");
            Section("Game");
            if(DrawerRow("Performance HUD",Glyph::Hud,expanded==1))expanded=expanded==1?0:1;
        }
        if(!s.elden_ring && tab==0) {
            Section("Display");Toggle("Fullscreen",s.fullscreen);
            Note(s.fullscreen?"Fill the entire screen":"Keep the original aspect ratio");
            if (!spider_man && !s.elden_ring) {
                Section("Upscaling");
                const char* upscalers[]={"Off","FSR 3.1","TAA"};const int providers[]={BbSettings::UpscalerOff,BbSettings::UpscalerFsr3,BbSettings::UpscalerTaa};
                int up=0;for(int i=0;i<3;++i)if(providers[i]==s.upscaler)up=i;
                if(Segmented("upscaler",up,upscalers,3))Store(s.upscaler,providers[up]);
                Note("FSR mode and resolution apply on the next game start.");
                if(s.upscaler!=BbSettings::UpscalerOff)Note(s.temporal_running?"Temporal reconstruction: running":"Temporal reconstruction: waiting for a compatible scene");
                Slider("Sharpening",s.sharpness,0.f,2.f);Toggle("Sharpen (RCAS)",s.sharpen);
            }
            Section("Frame rate limit");
            const char* limits[]={"30","60","120","Off"};const int values[]={30,60,120,0};
            int limit=-1;for(int i=0;i<4;++i)if(values[i]==int(EmulatorSettings.GetFrameLimit()))limit=i;
            if(Segmented("fps-limit",limit,limits,4))Store(s.fps_limit,values[limit]);
            Note("Unlimited may affect game speed above 120 FPS.");
            Section("Frame generation");
            ImGui::BeginDisabled(!s.show_fps);
            const char* modes[]={"Off","LSFG 2x","LSFG 3x","LSFG 4x"};
            int fg=s.frame_gen==BbSettings::FrameGenLsfg?std::clamp(s.frame_gen_multiplier.load()-1,1,3):0;
            const bool enabled[]={true,!s.lsfg_dll.empty(),!s.lsfg_dll.empty(),!s.lsfg_dll.empty()};
            if(Segmented("lsfg",fg,modes,4,enabled)){Store(s.frame_gen,fg?BbSettings::FrameGenLsfg:BbSettings::FrameGenOff);if(fg)Store(s.frame_gen_multiplier,fg+1);}
            Note("LSFG requires your own Lossless.dll.");
            ImGui::EndDisabled();
        } else if(s.elden_ring ? expanded==1 : tab==1) {
            if(!s.elden_ring)Section("Performance HUD");
            Toggle("Show performance HUD",s.show_fps);
            ImGui::BeginDisabled(!s.show_fps);
            const char* modes[]={"Minimal","Compact","Full"};int mode=s.hud_mode;
            if(Segmented("hud",mode,modes,3))Store(s.hud_mode,mode);
            Section("HUD position");
            const char* positions[]={"Top L","Top R","Bottom L","Bottom R"};int corner=s.hud_position;
            if(Segmented("position",corner,positions,4))Store(s.hud_position,corner);
            Slider("HUD size",s.hud_scale,.7f,3.f,true);
            ImGui::EndDisabled();
        }
        if(s.elden_ring && DrawerRow("Controls",Glyph::Pad,expanded==2)) {
            expanded=expanded==2?0:2;
            ImGui::SetScrollY(0.f);
        }
        if(s.elden_ring ? expanded==2 : tab==2) {
            Section("On-screen gamepad");
            const char* pads[]={"Off","Auto","On"};const int pad_values[]={0,2,1};int pad=s.touch_pad==0?0:s.touch_pad==1?2:1;
            if(Segmented("pad",pad,pads,3))Store(s.touch_pad,pad_values[pad]);
            Note("Auto: show touch controls when no controller is connected.");
            ImGui::BeginDisabled(s.touch_pad==0);
            if(s.elden_ring) {
                if(ImGui::Button(BbLocale::Text("Edit controller layout"),{-1,0}))BeginTouchEditor();
                Section("Control style");
                const char* styles[]={"Custom","Classic"};
                int style=s.er_classic ? 1 : 0;
                if(Segmented("style",style,styles,2))Store(s.er_classic,style==1);
            }
            Slider("Opacity",s.touch_pad_alpha,.1f,1.f,true);
            Slider("Size",s.touch_pad_scale,.6f,1.6f,true);
            if (!s.elden_ring) Toggle("Swipe camera (instead of analog)",s.touch_mobile);
            if (!s.elden_ring) Slider("Camera drag sensitivity",s.touch_pad_look,.25f,4.f);
            if(s.elden_ring) {
                if(ImGui::Button(BbLocale::Text("Reset controls"),{-1,0})) {
                    Store(s.touch_pad_alpha,.55f);
                    Store(s.touch_pad_scale,1.f);
                    ResetTouchProfile();
                    Store(s.er_classic,false);
                    Changed();
                }
            } else Note("Left: movement. Right: camera.");
            ImGui::EndDisabled();
        }
        if(s.elden_ring) {
            Section("Diagnostics");
            if(DrawerRow("Export log",Glyph::Log))runtime_mobile_action(0);
        }
        ImGui::EndChild();ImGui::Separator();
        if(s.elden_ring) {
            if(DrawerRow("Return to main menu",Glyph::Exit))ImGui::OpenPopup("##return_launcher");
            if(DrawerRow("Exit game",Glyph::Exit))ImGui::OpenPopup("##exit_game");
        } else {
            const float half=(ImGui::GetContentRegionAvail().x-ImGui::GetStyle().ItemSpacing.x)*.5f;
            if(ImGui::Button(BbLocale::Text("Export log"),{half,0}))runtime_mobile_action(0);
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Button,ImVec4(.29f,.12f,.09f,1));
            if(ImGui::Button(BbLocale::Text("Exit game"),{half,0})){BbSettings::Save();runtime_mobile_action(1);}
            ImGui::PopStyleColor();
        }
        const ImVec2 confirm_center{viewport->WorkPos.x+left+width*.5f,
                                    viewport->WorkPos.y+viewport->WorkSize.y*.5f};
        ImGui::SetNextWindowPos(confirm_center,ImGuiCond_Always,{.5f,.5f});
        if(ImGui::BeginPopupModal("##return_launcher",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted(BbLocale::Text("Return to main menu?"));
            if(ImGui::Button(BbLocale::Text("Return to main menu"))){BbSettings::Save();runtime_mobile_action(3);ImGui::CloseCurrentPopup();}
            ImGui::SameLine();
            if(ImGui::Button(BbLocale::Text("Cancel")))ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        // BeginPopupModal consumes pending window data even when the first popup is closed.
        ImGui::SetNextWindowPos(confirm_center,ImGuiCond_Always,{.5f,.5f});
        if(ImGui::BeginPopupModal("##exit_game",nullptr,ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted(BbLocale::Text("Exit game?"));
            if(ImGui::Button(BbLocale::Text("Exit game"))){BbSettings::Save();runtime_mobile_action(1);ImGui::CloseCurrentPopup();}
            ImGui::SameLine();
            if(ImGui::Button(BbLocale::Text("Cancel")))ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
    ImGui::End();ImGui::PopFont();ImGui::PopStyleColor(8);ImGui::PopStyleVar(8);
    if(dirty && (!keep_open || ImGui::GetTime()-last_change>1)){BbSettings::Save();dirty=false;}
}

TouchAction AndroidTouch(const SDL_Event& event, bool open) {
    if(open && TouchEditing()){
        EditTouchEvent(event);
        pending_scroll.store(0.f);
        return TouchAction::None;
    }
    static SDL_FingerID edge_finger = 0;
    static bool edge_tracking = false;
    static float edge_start_x = 0.0f, edge_start_y = 0.0f;
    static float down_x = 0.0f, down_y = 0.0f;
    static float last_y = 0.0f;
    static SDL_FingerID panel_finger = 0;
    static bool down_outside = false, down_inside = false;
    constexpr float EdgeZone = 0.06f;   // of the screen width
    constexpr float SwipeLength = 0.05f;
    constexpr float TapSlop = 0.02f;
    // A modal can extend beyond the drawer (e.g. translated labels on a narrow
    // screen). SDL's touch-generated mouse events must reach its buttons
    // without an outside tap closing the entire overlay before mouse-up.
    if (open && ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        edge_tracking = down_inside = down_outside = false;
        pending_scroll.store(0.f);
        return TouchAction::None;
    }
    if (!open) {
        down_inside = down_outside = false;
        pending_scroll.store(0.f);
    }
    if (open || event.type == SDL_EVENT_FINGER_CANCELED) edge_tracking = false;
    if (edge_tracking && event.tfinger.fingerID == edge_finger &&
        (event.type == SDL_EVENT_FINGER_MOTION || event.type == SDL_EVENT_FINGER_UP)) {
        const float dy = std::abs(event.tfinger.y - edge_start_y);
        if (dy > .085f) edge_tracking = false;
        else if (event.tfinger.x - edge_start_x >= SwipeLength) {
            edge_tracking = false;
            return TouchAction::Open;
        }
    }
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN:
        if (!open && event.tfinger.x <= EdgeZone) {
            edge_finger = event.tfinger.fingerID;
            edge_tracking = true;
            edge_start_x = event.tfinger.x;
            edge_start_y = event.tfinger.y;
        }
        if (open && (down_inside || down_outside) && event.tfinger.fingerID != panel_finger)
            return TouchAction::None;
        panel_finger = event.tfinger.fingerID;
        down_x = event.tfinger.x;
        down_y = last_y = event.tfinger.y;
        down_outside = open && (event.tfinger.x < panel_left_norm.load() || event.tfinger.x > panel_right_norm.load());
        down_inside = open && !down_outside;
        return TouchAction::None;
    case SDL_EVENT_FINGER_MOTION:
        if (open && down_inside && event.tfinger.fingerID == panel_finger) {
            // Scroll by the finger's travel once it is clearly a drag, not a tap.
            if (std::abs(event.tfinger.y - down_y) >= TapSlop) {
                pending_scroll.fetch_add(event.tfinger.y - last_y);
            }
            last_y = event.tfinger.y;
        }
        return TouchAction::None;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        if (edge_tracking && event.tfinger.fingerID == edge_finger) {
            edge_tracking = false;
        }
        if (event.tfinger.fingerID != panel_finger) return TouchAction::None;
        down_inside = false;
        const bool outside = down_outside;
        down_outside = false;
        if (open && outside && event.type == SDL_EVENT_FINGER_UP &&
            std::abs(event.tfinger.x - down_x) < TapSlop &&
            std::abs(event.tfinger.y - down_y) < TapSlop) {
            down_outside = false;
            return TouchAction::Close;
        }
        return TouchAction::None;
    }
    default:
        return TouchAction::None;
    }
}

} // namespace BbOverlay
