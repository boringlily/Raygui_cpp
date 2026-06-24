// 01_basic — the smallest useful FlexGui app.
//
// A column of controls, no manual rectangle math anywhere. Demonstrates:
//   * StaticArenaAllocator (zero heap)
//   * the two tailored configs: ContainerLayout (flex) and WidgetLayout (sizing)
//   * inline configs + extending a preset by copy (no chaining on Begin*)
//   * Labelf() formatting straight into the arena
#include "rgf/rgf.h"

namespace gui = FlexGui;
namespace presets = FlexGui::presets;
using gui::ContainerLayout;
using gui::WidgetLayout;

int main() {
    gui::Init({ .width = 640, .height = 360, .title = "FlexGui - 01 basic" });

    // 16 KiB of stack memory is plenty for this UI; no heap is ever touched.
    gui::StaticArenaAllocator<16 * 1024> arena;

    float voltage = 3.3f;
    bool  enabled = false;
    int   clicks  = 0;

    while (!gui::ShouldClose()) {
        gui::BeginFrame(arena);

        // Extend the Column preset with gap + padding (the preset is untouched).
        gui::BeginContainer(ContainerLayout(presets::Column).ChildrenGap(10).Padding(16));

            gui::Label("FlexGui basic example");

            // A row whose two buttons grow to share the width equally — the
            // Row preset passed inline, the FillWidth preset reused per button.
            gui::BeginContainer(presets::Row);
                if (gui::Button("Click me", presets::FillWidth)) clicks++;
                if (gui::Button("Reset",    presets::FillWidth)) clicks = 0;
            gui::EndContainer();

            gui::Labelf({}, "Clicks: {}", clicks);

            // Margin insets this toggle from its neighbours on the top & bottom.
            gui::Toggle(enabled ? "Output: ON" : "Output: OFF", &enabled,
                        WidgetLayout().WidthFixed(200).MarginY(6));

            // Slider grows to fill; the value label is a fixed width beside it.
            gui::BeginContainer(ContainerLayout(presets::Row).ChildrenGap(8)
                                                             .Align(gui::AlignX::Left,
                                                                    gui::AlignY::Middle));
                gui::Slider("Voltage", &voltage, 0.0f, 5.0f, presets::FillWidth);
                gui::Labelf(WidgetLayout().WidthFixed(90), "{:.2f} V", voltage);
            gui::EndContainer();

        gui::EndContainer();

        gui::EndFrame();
    }

    gui::Shutdown();
    return 0;
}
