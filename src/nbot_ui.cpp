#include "nbot_ui.hpp"
#include <imgui_internal.h>
#include <Geode/Geode.hpp>
#include <algorithm>
#include <cfloat>
#include <cstdio>

namespace nbot {
namespace {

const ImU32 BG     = IM_COL32(16, 18, 24, 255);
const ImU32 SIDE   = IM_COL32(23, 26, 34, 255);
const ImU32 CARD   = IM_COL32(29, 33, 43, 255);
const ImU32 LINE   = IM_COL32(58, 65, 83, 255);
const ImU32 TEXT   = IM_COL32(238, 240, 246, 255);
const ImU32 MUTED  = IM_COL32(154, 161, 181, 255);
const ImU32 ACCENT = IM_COL32(200, 245, 90, 255);
const ImU32 RED    = IM_COL32(255, 107, 107, 255);

float S = 1.0f; // density scale
float dp(float v) { return v * S; }

// Sets the text size (in pixels) for the current window for as long as the object lives.
// Works on both the old (<=1.91) and new (1.92+) Dear ImGui font APIs.
struct FontSize {
#if IMGUI_VERSION_NUM >= 19200
    explicit FontSize(float px) { ImGui::PushFont(nullptr, px); }
    ~FontSize() { ImGui::PopFont(); }
#else
    float prev;
    explicit FontSize(float px) {
        prev = ImGui::GetCurrentWindow()->FontWindowScale;
        ImGui::SetWindowFontScale(px / ImGui::GetFont()->FontSize);
    }
    ~FontSize() { ImGui::SetWindowFontScale(prev); }
#endif
    FontSize(const FontSize&) = delete;
    FontSize& operator=(const FontSize&) = delete;
};

// Smoothly moves a per-widget value toward target.
float Anim(ImGuiID id, float target, float speed = 14.0f) {
    float* v = ImGui::GetStateStorage()->GetFloatRef(id, target);
    *v = ImLerp(*v, target, ImMin(1.0f, ImGui::GetIO().DeltaTime * speed));
    return *v;
}

ImU32 Mix(ImU32 a, ImU32 b, float t) {
    return ImGui::GetColorU32(ImLerp(ImGui::ColorConvertU32ToFloat4(a), ImGui::ColorConvertU32ToFloat4(b), t));
}

ImU32 Fade(ImU32 c) { return ImGui::GetColorU32(c); } // applies style alpha

void TextAt(ImVec2 pos, ImU32 col, const char* text, float size = 15.0f) {
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), dp(size), pos, Fade(col), text);
}

void TextCentered(ImVec2 a, ImVec2 b, ImU32 col, const char* text, float size = 15.0f) {
    ImVec2 t = ImGui::GetFont()->CalcTextSizeA(dp(size), FLT_MAX, 0, text);
    TextAt(ImVec2((a.x + b.x - t.x) * 0.5f, (a.y + b.y - t.y) * 0.5f), col, text, size);
}

// Button that shrinks while pressed and flashes a ring on release.
bool Button(const char* label, ImVec2 size, ImU32 fill, ImU32 fg, ImU32 border = 0, float font = 15.0f) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(label, size);
    ImGuiID id = ImGui::GetItemID();
    float press = Anim(id, ImGui::IsItemActive() ? 1.0f : 0.0f, 22.0f);
    float* ring = ImGui::GetStateStorage()->GetFloatRef(id + 1, 0.0f);
    if (clicked) *ring = 1.0f;
    *ring = ImMax(0.0f, *ring - ImGui::GetIO().DeltaTime * 3.0f);

    ImVec2 shrink(size.x * 0.03f * press, size.y * 0.03f * press);
    ImVec2 a(p.x + shrink.x, p.y + shrink.y), b(p.x + size.x - shrink.x, p.y + size.y - shrink.y);
    ImDrawList* d = ImGui::GetWindowDrawList();
    if (fill) d->AddRectFilled(a, b, Fade(fill), dp(10));
    if (press > 0.01f) d->AddRectFilled(a, b, Fade(IM_COL32(255, 255, 255, (int)(30 * press))), dp(10));
    if (border) d->AddRect(a, b, Fade(border), dp(10), 0, dp(2));
    if (*ring > 0.0f) {
        float g = dp(4) * (1.0f - *ring);
        d->AddRect(ImVec2(a.x - g, a.y - g), ImVec2(b.x + g, b.y + g),
                   Fade(IM_COL32(255, 255, 255, (int)(110 * *ring))), dp(10) + g, 0, dp(2));
    }
    const char* end = ImGui::FindRenderedTextEnd(label);
    char shown[64];
    snprintf(shown, sizeof(shown), "%.*s", (int)(end - label), label);
    TextCentered(a, b, fg, shown, font);
    return clicked;
}

// Full-width row with a sliding switch. The whole row is the touch target.
void Toggle(const char* label, bool* value) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 size(ImGui::GetContentRegionAvail().x, dp(56));
    if (ImGui::InvisibleButton(label, size)) *value = !*value;
    float t = Anim(ImGui::GetItemID(), *value ? 1.0f : 0.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    d->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), Fade(CARD), dp(10));
    TextAt(ImVec2(p.x + dp(16), p.y + dp(20)), TEXT, label);
    ImVec2 tr(p.x + size.x - dp(68), p.y + dp(14));
    d->AddRectFilled(tr, ImVec2(tr.x + dp(52), tr.y + dp(28)), Fade(Mix(LINE, ACCENT, t)), dp(14));
    d->AddCircleFilled(ImVec2(tr.x + dp(14) + dp(24) * t, tr.y + dp(14)), dp(11), Fade(Mix(TEXT, BG, t)));
}

float Third() { return (ImGui::GetContentRegionAvail().x - dp(20)) / 3.0f; }

void Recorder(State& s) {
    ImGui::TextColored(ImColor(MUTED), "Macro name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputText("##name", s.name, sizeof(s.name));

    // Record / Play / Stop are intentionally not wired up yet.
    float w = Third();
    if (Button("Record", ImVec2(w, dp(72)), 0, TEXT, RED, 17)) { /* TODO */ }
    ImGui::SameLine(0, dp(10));
    if (Button("Play", ImVec2(w, dp(72)), 0, TEXT, ACCENT, 17)) { /* TODO */ }
    ImGui::SameLine(0, dp(10));
    if (Button("Stop", ImVec2(w, dp(72)), 0, TEXT, LINE, 17)) { /* TODO */ }

    const char* titles[] = { "Frame", "Inputs", "Time" };
    const char* values[] = { "0", "0", "0.00s" };
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int i = 0; i < 3; i++) {
        ImVec2 a(p.x + i * (w + dp(10)), p.y);
        d->AddRectFilled(a, ImVec2(a.x + w, a.y + dp(68)), Fade(CARD), dp(10));
        TextAt(ImVec2(a.x + dp(12), a.y + dp(10)), MUTED, titles[i], 12);
        TextAt(ImVec2(a.x + dp(12), a.y + dp(32)), TEXT, values[i], 22);
    }
    ImGui::Dummy(ImVec2(0, dp(68)));

    p = ImGui::GetCursorScreenPos();
    float full = ImGui::GetContentRegionAvail().x;
    d->AddRectFilled(p, ImVec2(p.x + full, p.y + dp(90)), Fade(CARD), dp(10));
    TextAt(ImVec2(p.x + dp(12), p.y + dp(10)), MUTED, "Input timeline", 13);
    float step = (full - dp(24)) / 48.0f;
    for (int i = 0; i < 48; i++) {
        float x = p.x + dp(12) + i * step;
        d->AddRectFilled(ImVec2(x, p.y + dp(66)), ImVec2(x + step * 0.7f, p.y + dp(76)), Fade(LINE), dp(2));
    }
    ImGui::Dummy(ImVec2(0, dp(90)));
}

void Macros() {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 b(p.x + ImGui::GetContentRegionAvail().x, p.y + dp(110));
    ImGui::GetWindowDrawList()->AddRectFilled(p, b, Fade(CARD), dp(10));
    TextCentered(p, b, MUTED, "No macros yet");
    ImGui::Dummy(ImVec2(0, dp(110)));
}

void Assist(State& s) {
    ImGui::Text("Speedhack");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##speed", &s.speed, 0.1f, 2.0f, "%.1fx", ImGuiSliderFlags_AlwaysClamp);
    Toggle("Frame advance", &s.frameAdvance);
    Toggle("Show hitboxes", &s.hitboxes);
    Toggle("Practice mode fixes", &s.practiceFix);
    Toggle("Input display", &s.inputDisplay);
}

void Settings(State& s) {
    ImGui::TextColored(ImColor(MUTED), "Ticks per second");
    float w = Third();
    const int options[] = { 240, 360, 480 };
    for (int i = 0; i < 3; i++) {
        char label[8];
        snprintf(label, sizeof(label), "%d", options[i]);
        if (i) ImGui::SameLine(0, dp(10));
        bool on = s.tps == options[i];
        if (Button(label, ImVec2(w, dp(52)), on ? ACCENT : CARD, on ? BG : TEXT)) s.tps = options[i];
    }
}

// Lets a finger drag scroll the content area (but not while using a slider or text box).
void TouchScroll() {
    ImGuiIO& io = ImGui::GetIO();
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    bool slider = ImGui::GetActiveID() == win->GetID("##speed");
    if (!slider && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseDragging(0, dp(8))) {
        ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
        if (ImGui::GetActiveID() && io.MouseDelta.y != 0) ImGui::ClearActiveID(); // cancel the tap
    }
}

} // namespace

float AutoScale() {
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    float shortSide = std::min(ds.x, ds.y);
#ifdef GEODE_IS_MOBILE
    return std::max(1.0f, shortSide / 400.0f);  // phone: ~1080px short side -> ~2.7x
#else
    return std::max(1.0f, shortSide / 540.0f);  // desktop: 720p -> 1.33x, 1080p -> 2x
#endif
}

void Draw(State& s) { Draw(s, AutoScale(), Insets{}); }

void Draw(State& s, float scale, Insets safe) {
    S = scale > 0 ? scale : 1.0f;
    ImGuiIO& io = ImGui::GetIO();
    const char* tabs[] = { "Recorder", "Macros", "Assist", "Settings" };

    ImVec2 origin(safe.left, safe.top);
    ImVec2 area(io.DisplaySize.x - safe.left - safe.right, io.DisplaySize.y - safe.top - safe.bottom);
    bool portrait = area.y > area.x;

    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, BG);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, dp(10));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, dp(8));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(dp(12), dp(15)));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, dp(36));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(dp(10), dp(12)));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, dp(6));
    ImGui::PushStyleColor(ImGuiCol_Text, TEXT);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, BG);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, CARD);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, CARD);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, LINE);
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(110, 135, 55, 255));
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, IM_COL32(135, 165, 65, 255));

    ImGui::SetNextWindowPos(origin);
    ImGui::SetNextWindowSize(area);
    ImGui::Begin("##nbot", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse |
                 ImGuiWindowFlags_NoBringToFrontOnFocus);
    {
    FontSize baseFont(dp(15));
    ImDrawList* d = ImGui::GetWindowDrawList();

    // Navigation: bottom bar in portrait, sidebar in landscape. Top strip holds the close button.
    float side = portrait ? 0 : dp(150), bar = portrait ? dp(68) : 0, head = dp(52);
    ImVec2 navA = portrait ? ImVec2(origin.x, origin.y + area.y - bar) : origin;
    ImVec2 navB = portrait ? ImVec2(origin.x + area.x, origin.y + area.y) : ImVec2(origin.x + side, origin.y + area.y);
    d->AddRectFilled(navA, navB, SIDE);
    ImVec2 logo(origin.x + dp(24), origin.y + dp(27));
    d->AddQuadFilled(ImVec2(logo.x, logo.y - dp(12)), ImVec2(logo.x + dp(12), logo.y),
                     ImVec2(logo.x, logo.y + dp(12)), ImVec2(logo.x - dp(12), logo.y), ACCENT);
    TextAt(ImVec2(origin.x + dp(46), origin.y + dp(15)), TEXT, "nBot", 24);

    float tabW = portrait ? (area.x - dp(40)) / 4.0f : side - dp(20);
    float tabH = portrait ? dp(52) : ImMin(dp(52), (area.y - dp(60) - dp(40)) / 4.0f);
    for (int i = 0; i < 4; i++) {
        ImGui::SetCursorScreenPos(portrait ? ImVec2(navA.x + dp(8) + i * (tabW + dp(8)), navA.y + dp(8))
                                           : ImVec2(origin.x + dp(10), origin.y + dp(60) + i * (tabH + dp(8))));
        bool on = s.tab == i;
        if (Button(tabs[i], ImVec2(tabW, tabH), on ? ACCENT : 0, on ? BG : MUTED, 0, portrait ? 13.0f : 15.0f) && !on) {
            s.tab = i;
            s.tabAnim = 0;
        }
    }

    // Close button (top-right). The mod's draw callback hides ImGui when s.open becomes false.
    ImGui::SetCursorScreenPos(ImVec2(origin.x + area.x - dp(56), origin.y + dp(6)));
    if (Button("X", ImVec2(dp(48), dp(40)), CARD, TEXT, LINE, 16)) s.open = false;

    // Content, with fade + slide on tab change.
    s.tabAnim = ImMin(1.0f, s.tabAnim + io.DeltaTime * 4.0f);
    float ease = 1.0f - (1.0f - s.tabAnim) * (1.0f - s.tabAnim);
    ImGui::SetCursorScreenPos(ImVec2(origin.x + side, origin.y + head));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(dp(16), dp(12)));
#if IMGUI_VERSION_NUM >= 19000
    ImGui::BeginChild("##content", ImVec2(area.x - side, area.y - head - bar),
                      ImGuiChildFlags_AlwaysUseWindowPadding);
#else
    ImGui::BeginChild("##content", ImVec2(area.x - side, area.y - head - bar), false,
                      ImGuiWindowFlags_AlwaysUseWindowPadding);
#endif
    {
        FontSize childFont(dp(15));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImMax(0.05f, ease));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + dp(10) * (1.0f - ease));
        {
            FontSize title(dp(22));
            ImGui::TextUnformatted(tabs[s.tab]);
        }
        switch (s.tab) {
            case 0: Recorder(s); break;
            case 1: Macros(); break;
            case 2: Assist(s); break;
            default: Settings(s); break;
        }
        TouchScroll();
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    }

    ImGui::End();
    ImGui::PopStyleColor(7);
    ImGui::PopStyleVar(8);
}

} // namespace nbot
