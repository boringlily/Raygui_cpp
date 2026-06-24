// rgf/rgf.h — public API for FlexGui, a flex-box layout wrapper over RayGui.
//
// IMPORTANT: this header (and everything it includes) is completely free of
// raylib.h / raygui.h. All platform-specific includes live in the single
// translation unit src/rgf_impl.cpp, so consumers never risk include
// collisions with windows.h, GL headers, etc.
//
// Usage sketch:
//
//     namespace gui = FlexGui;
//     using gui::ContainerLayout, gui::WidgetLayout;
//     gui::Init({ .width = 1024, .height = 600, .title = "Tool" });
//     gui::StaticArenaAllocator<16 * 1024> arena;
//     while (!gui::ShouldClose()) {
//         gui::BeginFrame(arena);
//         gui::BeginContainer(ContainerLayout().FlexDirection(gui::Direction::Column)
//                                              .ChildrenGap(6).Padding(10));
//             if (gui::Button("Ping")) doPing();
//             gui::Slider("Voltage", &voltage, 0.f, 5.f, WidgetLayout().WidthGrow());
//             gui::Labelf({}, "V = {:.2f}", voltage);
//         gui::EndContainer();
//         gui::EndFrame();
//     }
//     gui::Shutdown();
#pragma once

#include <cstdint>
#include <format>
#include <string_view>
#include <utility>

#include "rgf/arena.h"
#include "rgf/layout.h"

namespace FlexGui {

// ---------------------------------------------------------------------------
// Color (mirrors raylib's Color layout but kept independent of raylib.h).
// ---------------------------------------------------------------------------
struct RGFColor {
    unsigned char r = 0, g = 0, b = 0, a = 255;
};

namespace colors {
inline constexpr RGFColor White   {245, 245, 245, 255};
inline constexpr RGFColor Black   {  0,   0,   0, 255};
inline constexpr RGFColor Red     {230,  41,  55, 255};
inline constexpr RGFColor Green   {  0, 228,  48, 255};
inline constexpr RGFColor Blue    {  0, 121, 241, 255};
inline constexpr RGFColor Yellow  {253, 249,   0, 255};
inline constexpr RGFColor Orange  {255, 161,   0, 255};
inline constexpr RGFColor Gray    {130, 130, 130, 255};
inline constexpr RGFColor DarkGray{ 30,  30,  30, 255};
}  // namespace colors

// ---------------------------------------------------------------------------
// Window lifecycle. The underlying raylib Window type is never exposed.
// ---------------------------------------------------------------------------
struct WindowConfig {
    int              width      = 1280;
    int              height     = 720;
    std::string_view title      = "FlexGui App";
    int              target_fps = 60;
    RGFColor         background  = colors::DarkGray;
    bool             resizable  = true;
};

void Init(const WindowConfig& cfg = {});
void Shutdown();
bool ShouldClose();

// Save a PNG of the most recently rendered frame. Call after EndFrame().
// Useful for headless snapshots of a panel in automated tooling/tests.
void SaveScreenshot(std::string_view path);

// ---------------------------------------------------------------------------
// Frame lifecycle.
// ---------------------------------------------------------------------------
// Reset the arena and begin a fresh layout tree rooted at the full window.
void BeginFrame(IArenaAllocator& arena);
// Resolve layout, then draw every widget for this frame.
void EndFrame();

// ---------------------------------------------------------------------------
// Containers. Every Begin* must be matched by its corresponding End*.
//
// The layout is configured by the ContainerLayout you pass in, built inline:
//
//     BeginPanel("Status", ContainerLayout().FlexDirection(Direction::Row)
//                                            .ChildrenGap(16).Padding(10).HeightFixed(70));
//
// Or extend a preset without re-typing it (see rgf/layout.h, namespace presets):
//
//     BeginContainer(ContainerLayout(presets::Column).ChildrenGap(8));
// ---------------------------------------------------------------------------
void BeginContainer(const ContainerLayout& cfg = {});
void EndContainer();

void BeginPanel(std::string_view title, const ContainerLayout& cfg = {});
void EndPanel();

void BeginGroupBox(std::string_view title, const ContainerLayout& cfg = {});
void EndGroupBox();

void BeginScrollPanel(const ContainerLayout& cfg = {});
void EndScrollPanel();

// ---------------------------------------------------------------------------
// Widgets. Following CLAY conventions, event widgets return the PREVIOUS
// frame's result immediately at the call site (a one-frame latency that is
// imperceptible at interactive frame rates). Value widgets additionally take a
// pointer that RayGui mutates in place during EndFrame.
//
// Each takes a WidgetLayout by const reference (sizing + margin only — a widget's
// internal layout is fixed). Build one inline — Button("Go", WidgetLayout().WidthGrow())
// — or share a prebuilt config across several widgets to reduce repetition.
// ---------------------------------------------------------------------------

// Event widgets.
bool Button  (std::string_view text,                                  const WidgetLayout& cfg = {});
bool Toggle  (std::string_view text,  bool* value,                    const WidgetLayout& cfg = {});
bool Checkbox(std::string_view text,  bool* value,                    const WidgetLayout& cfg = {});

// Value widgets (return "value changed last frame").
bool Slider   (std::string_view label, float* value, float min, float max, const WidgetLayout& cfg = {});
bool SliderBar(std::string_view label, float* value, float min, float max, const WidgetLayout& cfg = {});
bool Spinner  (std::string_view label, int*   value, int   min, int   max, const WidgetLayout& cfg = {});
bool TextBox  (char* buf, int max_len, bool* edit_mode,               const WidgetLayout& cfg = {});

// Selection widgets.
int  ComboBox   (std::string_view items, int* active,                 const WidgetLayout& cfg = {});
bool DropdownBox(std::string_view items, int* active, bool* edit_mode, const WidgetLayout& cfg = {});
int  ListView   (std::string_view items, int* scroll_idx, int* active, const WidgetLayout& cfg = {});

// Display-only widgets.
void Label      (std::string_view text,                               const WidgetLayout& cfg = {});
void ProgressBar(std::string_view label, float value, float min, float max, const WidgetLayout& cfg = {});
void ColorPicker(std::string_view label, RGFColor* value,             const WidgetLayout& cfg = {});

// ---------------------------------------------------------------------------
// std::format integration — formats into the frame arena, never the heap.
// ---------------------------------------------------------------------------
namespace detail {
// Carve `n` bytes (1-byte aligned) out of the current frame arena.
// Returns nullptr if there is no active frame or the arena is exhausted.
char* FrameAllocChars(std::size_t n) noexcept;
}  // namespace detail

// Format into arena memory; result is valid until the next BeginFrame().
// Returns "" on allocation failure so callers never dereference null.
template <typename... Args>
const char* Fmt(std::format_string<Args...> fmt, Args&&... args) {
    const std::size_t needed = std::formatted_size(fmt, args...) + 1;
    char* buf = detail::FrameAllocChars(needed);
    if (!buf) return "";
    char* end = std::format_to(buf, fmt, std::forward<Args>(args)...);
    *end = '\0';
    return buf;
}

// Convenience: a Label whose text is produced via std::format.
template <typename... Args>
void Labelf(const WidgetLayout& cfg, std::format_string<Args...> fmt, Args&&... args) {
    Label(Fmt(fmt, std::forward<Args>(args)...), cfg);
}

// ---------------------------------------------------------------------------
// Fonts. Handles are opaque; the underlying raylib Font is hidden.
// ---------------------------------------------------------------------------
using FontHandle = std::uint32_t;
inline constexpr FontHandle DEFAULT_FONT = 0;

FontHandle LoadFont(std::string_view path, int size);
void       UnloadFont(FontHandle font);
void       SetActiveFont(FontHandle font);
void       SetFontSize(int size);

}  // namespace FlexGui
