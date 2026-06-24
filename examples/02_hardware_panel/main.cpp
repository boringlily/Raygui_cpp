// 02_hardware_panel — a realistic firmware/hardware bring-up panel.
//
// Demonstrates the two tailored configs: ContainerLayout (flex) for panels and
// group boxes, WidgetLayout (sizing + margin) for the controls. A top status
// strip sits over a two-column control area. Uses the DynamicArenaAllocator.
#include "rgf/rgf.h"

#include <print>

namespace gui = FlexGui;
namespace presets = FlexGui::presets;
using gui::ContainerLayout;
using gui::WidgetLayout;

namespace LayoutConfig {
    // App-specific configs, each derived from a preset by copy + extend.
    constexpr ContainerLayout ROOT = presets::ColumnFill;       // grow to fill window

    constexpr ContainerLayout TWO_COLUMN =
        ContainerLayout(presets::RowCentered)
            .WidthGrow().HeightGrow()
            .Padding(20, 12, 20, 12)   // per-side: wider L/R than T/B
            .ChildrenGap(10);

    constexpr ContainerLayout GROUP_COLUMN =
        ContainerLayout(presets::ColumnFill)
            .ChildrenGap(10).Padding(14)
            .Align(gui::AlignX::Left, gui::AlignY::Middle);
}

int main() {
    gui::Init({ .width = 900, .height = 560, .title = "FlexGui - 02 hardware panel" });

    gui::DynamicArenaAllocator arena;  // grows in 64 KiB slabs as needed

    // --- persistent UI state --------------------------------------------------
    float voltage = 3.30f, current = 0.50f, speed = 1200.0f;
    bool  power = false, relay = false, verbose = true;
    int   address = 0x10;
    int   mode_active = 0;            // ComboBox selection
    int   log_scroll = 0, log_active = -1;
    bool  cmd_edit = false;
    char  cmd[64] = "status --all";
    float health = 0.0f;             // animated progress

    while (!gui::ShouldClose()) {
        health += 0.004f;
        if (health > 1.0f) health = 0.0f;

        gui::BeginFrame(arena);

        // Root: a full-window column.
        gui::BeginContainer(LayoutConfig::ROOT);

            // --- top status strip (config built inline from the Row preset) -
            gui::BeginPanel("Device Status",
                ContainerLayout(presets::Row).ChildrenGap(16).Padding(10)
                                             .WidthGrow().HeightFixed(70));
                gui::Labelf(WidgetLayout().WidthFixed(140), "Addr: 0x{:02X}", address);
                gui::Label(power ? "PWR: ON" : "PWR: OFF", WidgetLayout().WidthFixed(120));
                gui::ProgressBar("Link", health, 0.0f, 1.0f, presets::FillWidth);
            gui::EndPanel();

            // --- two-column control area (grows to fill remaining height) ----
            gui::BeginContainer(LayoutConfig::TWO_COLUMN);

                // Left: analog setpoints.
                gui::BeginGroupBox("Setpoints", LayoutConfig::GROUP_COLUMN);
                    gui::Slider("Voltage", &voltage, 0.0f, 12.0f, presets::FillWidth);
                    gui::Labelf({}, "{:.2f} V", voltage);
                    gui::Slider("Current", &current, 0.0f, 3.0f, presets::FillWidth);
                    gui::Labelf({}, "{:.2f} A", current);
                    gui::SliderBar("Speed", &speed, 0.0f, 5000.0f, presets::FillWidth);
                    gui::Labelf({}, "{:.0f} RPM", speed);
                gui::EndGroupBox();

                // Right: digital controls.
                gui::BeginGroupBox("Controls", LayoutConfig::GROUP_COLUMN);
                    gui::Toggle(power ? "Power: ON" : "Power: OFF", &power, presets::FillWidth);
                    gui::Checkbox("Relay closed", &relay);
                    gui::Checkbox("Verbose logging", &verbose);
                    gui::Spinner("I2C addr", &address, 0, 127);
                    gui::ComboBox("Idle;Run;Calibrate;Fault", &mode_active);

                    gui::Label("Command:", WidgetLayout().MarginY(4));
                    gui::TextBox(cmd, (int)sizeof(cmd), &cmd_edit,
                                 WidgetLayout(presets::FillWidth).HeightFixed(30));
                    if (gui::Button("Send", presets::FillWidth)) {
                        std::println("SEND CLICKED");
                    }
                gui::EndGroupBox();

            gui::EndContainer();

            // --- log list (fixed height, full width) ------------------------
            gui::ListView("boot ok;sensor online;calibrating;ready;idle",
                          &log_scroll, &log_active,
                          WidgetLayout(presets::FillWidth).HeightFixed(96));

        gui::EndContainer();

        gui::EndFrame();
    }

    gui::Shutdown();
    return 0;
}
