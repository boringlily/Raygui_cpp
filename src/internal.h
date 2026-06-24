// src/internal.h — private layout-tree + context shared by layout.cpp and
// rgf_impl.cpp. NOT installed and NOT raylib-aware (raylib lives only in
// rgf_impl.cpp). The text-measurement shim below is the one callback layout.cpp
// uses to reach raylib without including it.
#pragma once

#include "rgf/rgf.h"

namespace FlexGui {

// A single node in the per-frame layout tree. Every node — and every string it
// points at — is arena-allocated and never outlives the frame.
struct Node {
    enum class Type {
        Container, Panel, GroupBox, ScrollPanel,
        Button, Toggle, Checkbox, Slider, SliderBar, Spinner,
        TextBox, ComboBox, DropdownBox, ListView,
        Label, ProgressBar, ColorPicker
    };

    Type            type = Type::Container;
    ContainerLayout layout;   // user sizing/margin + (for containers) flex/align

    // Computed rect (filled by the layout pass, in screen pixels).
    float cx = 0, cy = 0, cw = 0, ch = 0;

    // Natural/intrinsic (Fit) size from the measure pass, before a parent grows
    // or shrinks it. Used by ScrollPanel to know its scrollable content size.
    float nat_w = 0, nat_h = 0;

    // Index into the frame's widget-result ring (-1 for pure containers/labels).
    int result_index = -1;

    // Tree links (intrusive, all into the arena).
    Node* first_child  = nullptr;
    Node* last_child   = nullptr;
    Node* next_sibling = nullptr;
    int   child_count  = 0;

    // Per-type payload. Pointers marked `*` are caller-owned persistent state.
    union Payload {
        struct { const char* text; }                              button;
        struct { const char* text; bool* value; }                 toggle;
        struct { const char* text; bool* value; }                 checkbox;
        struct { const char* lbl; float* v; float mn, mx; }       slider;
        struct { const char* lbl; int*   v; int   mn, mx; }       spinner;
        struct { char* buf; int len; bool* edit; }                textbox;
        struct { const char* items; int* active; }                combo;
        struct { const char* items; int* active; bool* edit; }    dropdown;
        struct { const char* items; int* scroll; int* active; }   listview;
        struct { const char* text; }                              label;
        struct { const char* lbl; float v, mn, mx; }              progress;
        struct { const char* lbl; RGFColor* value; }              colorpicker;
        struct { const char* title; }                             titled;  // panel/groupbox
        struct { float* scroll_x; float* scroll_y; }              scroll;
    } payload{};

    Payload& p() noexcept { return payload; }
};

// Per-frame, double-buffered widget results so call sites can read the previous
// frame's outcome synchronously. Lives in Context (outside the arena).
struct WidgetResult {
    bool  b = false;
    int   i = 0;
    float f = 0.0f;
};

struct Context {
    IArenaAllocator* arena = nullptr;
    Node*            root  = nullptr;

    // Open-container stack while building the tree.
    static constexpr int MAX_DEPTH = 64;
    Node* stack[MAX_DEPTH] = {};
    int   stack_depth      = 0;

    bool       in_frame    = false;
    bool       initialized = false;
    FontHandle active_font = DEFAULT_FONT;
    int        font_size   = 16;
    int        screen_w    = 0;
    int        screen_h    = 0;
    RGFColor   background   = colors::DarkGray;

    // Double-buffered results, indexed by sequential widget order.
    static constexpr int MAX_WIDGETS = 512;
    WidgetResult results[2][MAX_WIDGETS] = {};
    int read_buf  = 0;  // call sites read from here
    int write_buf = 1;  // EndFrame render pass writes here
    int read_idx  = 0;  // bumped at each widget call site
    int write_idx = 0;  // bumped during EndFrame render
};

extern Context g_ctx;

// ---- helpers shared across the two TUs -------------------------------------

// Allocate + zero-init a Node in the frame arena (nullptr on OOM).
Node* AllocNode(Node::Type type) noexcept;

// Append `child` to the currently-open container (or the root).
void AttachChild(Node* child) noexcept;

// Reserve the next result slot for an event/value widget. Returns the slot
// index (to store on the node) and writes the previous frame's result through
// `prev` when non-null. Returns -1 if the ring is full.
int ReserveResult(WidgetResult* prev) noexcept;

// Recursively resolve the layout of `root` into a box of the given size.
// Implemented in layout.cpp.
void LayoutTree(Node* root, float x, float y, float w, float h) noexcept;

// Full layout entry point: measure intrinsic sizes then place the whole tree.
// `root` must already have its cx/cy/cw/ch set to the window rect.
void ResolveLayout(Node* root, int font_size) noexcept;

// Text-measurement shim: implemented in rgf_impl.cpp (the only TU that may call
// raylib). layout.cpp calls this to size auto/Label nodes.
float MeasureTextWidth(const char* text, int font_size) noexcept;

}  // namespace FlexGui
