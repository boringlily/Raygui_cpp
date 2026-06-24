# raygui_flex (FlexGui)

A small **C++23** flex-box layout engine that wraps [RayGui](https://github.com/raysan5/raygui)
controls, so you build hardware/firmware tool GUIs by declaring a tree of
containers and widgets instead of hand-computing rectangles.

- **Flex layout, no styling rules** — row/column, `grow`/`shrink`, `wrap`, `gap`,
  `padding`, `align`, `justify`. Visual style stays RayGui's job.
- **Zero internal heap allocation** — every per-frame node and string comes from
  a caller-supplied `IArenaAllocator`:
  - `StaticArenaAllocator<N>` — fixed stack/static buffer; on exhaustion it logs
    to stderr and tallies the failed bytes (`.failed()`) so you can size it,
    instead of crashing.
  - `DynamicArenaAllocator` — grows in heap slabs; stable pointers within a frame.
- **raylib is fully hidden** — the public headers (`include/rgf/*.h`) never include
  `raylib.h`/`raygui.h`; all of that lives in the single TU `src/rgf_impl.cpp`,
  so you won't hit platform-include collisions.
- **`std::format` built in** — `Labelf("{:.2f} V", v)` / `Fmt(...)` format straight
  into the frame arena.
- Builds as a **static library** via CMake + FetchContent (raylib + raygui).

## Quick start

```cpp
#include "rgf/rgf.h"
namespace fg = FlexGui;
using fg::ContainerLayout, fg::WidgetLayout;

int main() {
    fg::Init({ .width = 640, .height = 360, .title = "Tool" });
    fg::StaticArenaAllocator<16 * 1024> arena;   // no heap

    float voltage = 3.3f;
    while (!fg::ShouldClose()) {
        fg::BeginFrame(arena);
        fg::BeginContainer(ContainerLayout().FlexDirection(fg::Direction::Column)
                                            .ChildrenGap(10).Padding(16));
            if (fg::Button("Ping")) { /* ... */ }       // CLAY-style: returns last frame's click
            fg::Slider("Voltage", &voltage, 0.f, 5.f, WidgetLayout().WidthGrow());
            fg::Labelf({}, "V = {:.2f}", voltage);
        fg::EndContainer();
        fg::EndFrame();
    }
    fg::Shutdown();
}
```

Text parameters are `std::string_view`; event widgets return the **previous** frame's
result at the call site (CLAY convention, one-frame latency — imperceptible at
interactive frame rates). Value widgets additionally take a pointer that RayGui
updates in place.

### Tailored fluent configs

Config is **per element category**, so each element exposes only what it can use:

- **`ContainerLayout`** — the full flex config (direction, children gap, padding,
  alignment, wrap) plus sizing + margin. Used by `Begin*`.
- **`WidgetLayout`** — sizing + margin only (a leaf widget's internal layout is
  fixed). Used by every widget.

Sizing is **per-axis** (Clay-style): each of width/height is independently `Fit`
(size to content, the default), `Grow` (fill available space), or `Fixed`. Margin
and padding are per-side (`Edges`):

```cpp
// sizing — on both configs (height has the symmetric Height* set)
.WidthFixed(400)   .WidthGrow()   .WidthGrowMin(100)   .WidthGrowRange(100,250)
.WidthFit()        .WidthFitMin(80)
.Margin(8)         .MarginX(6)    .MarginY(4)          .Margin(l,t,r,b)
// container-only
.FlexDirection(Direction::Column)  .ChildrenGap(8)  .Wrapped()
.Padding(12)  .PaddingX(10)  .PaddingY(6)  .Padding(l,t,r,b)
.Align(AlignX::Center, AlignY::Middle)   // Left/Top are the defaults
.SpaceBetween()  .SpaceAround()
```

Configs are passed **inline** to the element function (built fresh, or extended
from a preset — see below); the element functions return their normal result, not
the config:

```cpp
fg::BeginPanel("Status", ContainerLayout().FlexDirection(fg::Direction::Row)
                                          .ChildrenGap(16).Padding(10).HeightFixed(70));

const auto fill = WidgetLayout().WidthGrow();   // reuse one config
fg::Slider("V", &v, 0, 12, fill);
fg::Slider("A", &a, 0,  3, fill);
```

### Presets & extending

`namespace FlexGui::presets` ships ready-made configs. Containers: `Row`, `Column`,
`RowFill`, `ColumnFill`, `RowCentered`, `ColumnCentered`, `Centered`. Widgets:
`FillWidth`, `FillHeight`, `Fill`. Both configs are copyable, so extend a preset by
copy-constructing and chaining — the preset itself is never mutated:

```cpp
fg::BeginContainer(presets::ColumnFill);                       // use as-is
fg::BeginGroupBox("Setpoints", ContainerLayout(presets::ColumnFill)
                                   .ChildrenGap(10).Padding(14));   // extend a copy
fg::TextBox(buf, n, &edit, WidgetLayout(presets::FillWidth).HeightFixed(30));
```

## Build

Requires CMake ≥ 3.25, a C++23 compiler, and (on the bundled presets) clang via
the `LLVMCLANG21` environment variable.

```sh
cmake --preset clang21-debug
cmake --build --preset clang21-debug
./build/clang21-debug/examples/01_basic
./build/clang21-debug/examples/02_hardware_panel
```

Options (see `CMakeLists.txt`): `RGF_BUILD_EXAMPLES`, `RGF_BUILD_SHARED`,
`RGF_WARNINGS_AS_ERRORS`, `RGF_INSTALL`, and `RGF_RAYLIB_VERSION` /
`RGF_RAYGUI_VERSION`.

## Consuming it

```cmake
add_subdirectory(third_party/Raygui_flex)        # or FetchContent
target_link_libraries(my_tool PRIVATE FlexGui::FlexGui)
```

## Layout

| Type            | API |
|-----------------|-----|
| Containers      | `BeginContainer/EndContainer`, `BeginPanel`, `BeginGroupBox`, `BeginScrollPanel` |
| Inputs          | `Button`, `Toggle`, `Checkbox`, `Slider`, `SliderBar`, `Spinner`, `TextBox` |
| Selection       | `ComboBox`, `DropdownBox`, `ListView` |
| Display         | `Label`, `Labelf`, `ProgressBar`, `ColorPicker` |

`include/rgf/layout.h` defines `Direction`, `Wrap`, `AlignX`, `AlignY`,
`SizeMode`, `AxisSize`, `Edges`, and the `WidgetLayout` / `ContainerLayout` builders.
