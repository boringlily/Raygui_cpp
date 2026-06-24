// rgf/layout.h — flex-layout types and the fluent config builders.
//
// Sizing is per-axis and Clay-style: each of width/height is independently
//   Fit   — size to content (the default), optionally with a minimum
//   Grow  — expand to fill available space, optionally clamped to [min, max]
//   Fixed — an exact pixel size
//
// Configuration is tailored per element category, so each element only exposes
// what a user would reasonably set:
//   WidgetLayout    — sizing + margin (leaf widgets have a fixed internal layout)
//   ContainerLayout — the full flex config (direction, gap, padding, align, …)
//
// There are no styling rules here (colors, borders, …) by design — visual style
// stays RayGui's job. This header is raylib-free.
#pragma once

namespace FlexGui {

// Main-axis direction of a container's children.
enum class Direction { Row, Column };

// Whether children wrap to a new line when they overflow the main axis.
enum class Wrap { NoWrap, Wrap };

// Horizontal child alignment (Left is the default).
enum class AlignX { Left, Center, Right };

// Vertical child alignment (Top is the default).
enum class AlignY { Top, Middle, Bottom };

// How a single axis is sized.
enum class SizeMode { Fit, Grow, Fixed };

// Per-axis sizing spec.
//   Fixed → exactly `value` px.
//   Fit   → content size, clamped up to `min`.
//   Grow  → expands to fill, clamped to [min, max] (max == 0 means unbounded).
struct AxisSize {
    SizeMode mode  = SizeMode::Fit;
    float    value = 0.0f;
    float    min   = 0.0f;
    float    max   = 0.0f;
};

// Per-side edge insets, used for both margin (outer) and padding (inner).
struct Edges {
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
};

// CRTP base shared by every config: per-axis sizing + outer margin. Setters
// return Derived& so chains keep the concrete type and stay constexpr-usable.
template <class Derived>
struct LayoutSizing {
    AxisSize width, height;
    Edges    margin;

    constexpr Derived& self() noexcept { return static_cast<Derived&>(*this); }

    // ---- width -------------------------------------------------------------
    constexpr Derived& WidthFixed(float v) {
        width = {SizeMode::Fixed, v, 0.0f, 0.0f}; return self(); }
    constexpr Derived& WidthGrow() {
        width = {SizeMode::Grow, 0.0f, 0.0f, 0.0f}; return self(); }
    constexpr Derived& WidthGrowMin(float mn) {
        width = {SizeMode::Grow, 0.0f, mn, 0.0f}; return self(); }
    constexpr Derived& WidthGrowRange(float mn, float mx) {
        width = {SizeMode::Grow, 0.0f, mn, mx}; return self(); }
    constexpr Derived& WidthFit() {
        width = {SizeMode::Fit, 0.0f, 0.0f, 0.0f}; return self(); }
    constexpr Derived& WidthFitMin(float mn) {
        width = {SizeMode::Fit, 0.0f, mn, 0.0f}; return self(); }

    // ---- height ------------------------------------------------------------
    constexpr Derived& HeightFixed(float v) {
        height = {SizeMode::Fixed, v, 0.0f, 0.0f}; return self(); }
    constexpr Derived& HeightGrow() {
        height = {SizeMode::Grow, 0.0f, 0.0f, 0.0f}; return self(); }
    constexpr Derived& HeightGrowMin(float mn) {
        height = {SizeMode::Grow, 0.0f, mn, 0.0f}; return self(); }
    constexpr Derived& HeightGrowRange(float mn, float mx) {
        height = {SizeMode::Grow, 0.0f, mn, mx}; return self(); }
    constexpr Derived& HeightFit() {
        height = {SizeMode::Fit, 0.0f, 0.0f, 0.0f}; return self(); }
    constexpr Derived& HeightFitMin(float mn) {
        height = {SizeMode::Fit, 0.0f, mn, 0.0f}; return self(); }

    // ---- margin (space outside the element) --------------------------------
    constexpr Derived& Margin(float all) {
        margin = {all, all, all, all}; return self(); }
    constexpr Derived& MarginX(float h) {
        margin.left = margin.right = h; return self(); }
    constexpr Derived& MarginY(float v) {
        margin.top = margin.bottom = v; return self(); }
    constexpr Derived& Margin(float l, float t, float r, float b) {
        margin = {l, t, r, b}; return self(); }
};

// Configuration for a leaf widget (button, slider, label, …). Its internal
// layout is fixed, so it exposes only sizing + margin.
//
// Copyable: derive a tweaked config from another (e.g. a preset) by copy-
// constructing and chaining, instead of re-typing it from scratch:
//   WidgetLayout(presets::FillWidth).Margin(4)
struct WidgetLayout : LayoutSizing<WidgetLayout> {
    constexpr WidgetLayout() = default;
    constexpr WidgetLayout(const WidgetLayout&) = default;
    constexpr WidgetLayout& operator=(const WidgetLayout&) = default;
};

// Configuration for a container (Container/Panel/GroupBox/ScrollPanel): the full
// flex config in addition to sizing + margin. Copyable like WidgetLayout —
// extend a preset with ContainerLayout(presets::Row).ChildrenGap(8).
struct ContainerLayout : LayoutSizing<ContainerLayout> {
    constexpr ContainerLayout() = default;
    constexpr ContainerLayout(const ContainerLayout&) = default;
    constexpr ContainerLayout& operator=(const ContainerLayout&) = default;

    Direction flex_direction = Direction::Row;
    Wrap      wrap          = Wrap::NoWrap;
    AlignX    align_x       = AlignX::Left;
    AlignY    align_y       = AlignY::Top;
    bool      space_between = false;
    bool      space_around  = false;
    float     gap           = 0.0f;
    Edges     padding;

    constexpr ContainerLayout& FlexDirection(Direction d) { flex_direction = d; return *this; }
    constexpr ContainerLayout& ChildrenGap(float g)       { gap = g;            return *this; }
    constexpr ContainerLayout& Padding(float all)         { padding = {all, all, all, all}; return *this; }
    constexpr ContainerLayout& PaddingX(float h)          { padding.left = padding.right = h; return *this; }
    constexpr ContainerLayout& PaddingY(float v)          { padding.top = padding.bottom = v; return *this; }
    constexpr ContainerLayout& Padding(float l, float t, float r, float b) {
        padding = {l, t, r, b}; return *this; }
    constexpr ContainerLayout& Wrapped()                  { wrap = Wrap::Wrap;  return *this; }
    constexpr ContainerLayout& Align(AlignX x = AlignX::Left, AlignY y = AlignY::Top) {
        align_x = x; align_y = y; return *this; }
    constexpr ContainerLayout& SpaceBetween()             { space_between = true; return *this; }
    constexpr ContainerLayout& SpaceAround()              { space_around  = true; return *this; }
};

// ---------------------------------------------------------------------------
// Pre-built configurations for the most common layouts. Use directly, or copy
// and extend without re-typing — e.g. ContainerLayout(presets::Row).ChildrenGap(8).
// ---------------------------------------------------------------------------
namespace presets {

// Containers ----------------------------------------------------------------
inline constexpr ContainerLayout Row =
    ContainerLayout().FlexDirection(Direction::Row);
inline constexpr ContainerLayout Column =
    ContainerLayout().FlexDirection(Direction::Column);
inline constexpr ContainerLayout RowFill =
    ContainerLayout().FlexDirection(Direction::Row).WidthGrow().HeightGrow();
inline constexpr ContainerLayout ColumnFill =
    ContainerLayout().FlexDirection(Direction::Column).WidthGrow().HeightGrow();
inline constexpr ContainerLayout RowCentered =
    ContainerLayout().FlexDirection(Direction::Row).Align(AlignX::Center, AlignY::Middle);
inline constexpr ContainerLayout ColumnCentered =
    ContainerLayout().FlexDirection(Direction::Column).Align(AlignX::Center, AlignY::Middle);
inline constexpr ContainerLayout Centered =
    ContainerLayout().Align(AlignX::Center, AlignY::Middle);

// Widgets -------------------------------------------------------------------
inline constexpr WidgetLayout FillWidth  = WidgetLayout().WidthGrow();
inline constexpr WidgetLayout FillHeight = WidgetLayout().HeightGrow();
inline constexpr WidgetLayout Fill       = WidgetLayout().WidthGrow().HeightGrow();

}  // namespace presets

}  // namespace FlexGui
