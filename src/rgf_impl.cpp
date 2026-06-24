// src/rgf_impl.cpp — the ONE translation unit that includes raylib + raygui.
//
// Everything platform-specific (windows.h pulled in by raylib, GL headers, the
// RayGui implementation itself) is confined here so the public headers stay
// clean. The rest of the library talks to raylib only through the shims
// declared in internal.h (MeasureTextWidth) and the functions defined below.
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

#include "raylib.h"

#define RAYGUI_IMPLEMENTATION
#include "raygui.h"

#include "internal.h"

namespace FlexGui {

// Single global context (no heap; lives in this TU's static storage).
Context g_ctx;

namespace {

// ---- type bridges ----------------------------------------------------------
inline Color ToColor(RGFColor c) { return Color{c.r, c.g, c.b, c.a}; }
inline RGFColor ToRGF(Color c)   { return RGFColor{c.r, c.g, c.b, c.a}; }
inline Rectangle Rect(const Node& n, float ox, float oy) {
    return Rectangle{n.cx + ox, n.cy + oy, n.cw, n.ch};
}

// ---- font table ------------------------------------------------------------
constexpr int kMaxFonts = 16;
Font g_fonts[kMaxFonts] = {};   // index 0 unused (DEFAULT_FONT = raylib default)
int  g_font_count = 1;

// ---- persistent per-widget scroll state for ScrollPanel --------------------
constexpr int kMaxScroll = 64;
Vector2 g_scroll_state[kMaxScroll] = {};
int     g_scroll_cursor = 0;  // reset each frame, advanced per ScrollPanel

}  // namespace

// ---------------------------------------------------------------------------
// Shims used by layout.cpp
// ---------------------------------------------------------------------------
float MeasureTextWidth(const char* text, int font_size) noexcept {
    if (!text || !*text) return 0.0f;
    Font f = GuiGetFont();
    const float spacing = (float)GuiGetStyle(DEFAULT, TEXT_SPACING);
    Vector2 sz = MeasureTextEx(f, text, (float)font_size, spacing);
    return sz.x;
}

// ---------------------------------------------------------------------------
// Arena / node helpers
// ---------------------------------------------------------------------------
Node* AllocNode(Node::Type type) noexcept {
    if (!g_ctx.arena) return nullptr;
    void* mem = g_ctx.arena->alloc(sizeof(Node), alignof(Node));
    if (!mem) return nullptr;
    Node* n = new (mem) Node();  // placement-new: runs member initializers
    n->type = type;
    return n;
}

void AttachChild(Node* child) noexcept {
    if (!child) return;
    Node* parent = g_ctx.stack_depth > 0 ? g_ctx.stack[g_ctx.stack_depth - 1]
                                         : g_ctx.root;
    if (!parent) return;
    if (parent->last_child) parent->last_child->next_sibling = child;
    else                    parent->first_child = child;
    parent->last_child = child;
    parent->child_count++;
}

int ReserveResult(WidgetResult* prev) noexcept {
    if (g_ctx.read_idx >= Context::MAX_WIDGETS) {
        if (prev) *prev = WidgetResult{};
        return -1;
    }
    const int idx = g_ctx.read_idx++;
    if (prev) *prev = g_ctx.results[g_ctx.read_buf][idx];
    return idx;
}

namespace detail {
char* FrameAllocChars(std::size_t n) noexcept {
    if (!g_ctx.in_frame || !g_ctx.arena) return nullptr;
    return static_cast<char*>(g_ctx.arena->alloc(n, 1));
}
}  // namespace detail

namespace {
// Copy a string_view into the frame arena with a null terminator and return it.
// RayGui needs null-terminated C strings; copying also makes it safe to pass a
// view over a temporary (the bytes are duplicated immediately). "" on failure.
const char* ArenaDupZ(std::string_view s) noexcept {
    char* buf = detail::FrameAllocChars(s.size() + 1);
    if (!buf) return "";
    std::memcpy(buf, s.data(), s.size());
    buf[s.size()] = '\0';
    return buf;
}
}  // namespace

// ---------------------------------------------------------------------------
// Window lifecycle
// ---------------------------------------------------------------------------
void Init(const WindowConfig& cfg) {
    if (cfg.resizable) SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(cfg.width, cfg.height, std::string(cfg.title).c_str());
    SetTargetFPS(cfg.target_fps);
    g_ctx.background  = cfg.background;
    g_ctx.initialized = true;
}

void Shutdown() {
    for (int i = 1; i < g_font_count; ++i)
        if (g_fonts[i].texture.id) UnloadFont(static_cast<FontHandle>(i));
    if (g_ctx.initialized) CloseWindow();
    g_ctx.initialized = false;
}

bool ShouldClose() { return WindowShouldClose(); }

void SaveScreenshot(std::string_view path) { TakeScreenshot(std::string(path).c_str()); }

// ---------------------------------------------------------------------------
// Frame lifecycle
// ---------------------------------------------------------------------------
void BeginFrame(IArenaAllocator& arena) {
    g_ctx.arena = &arena;
    g_ctx.arena->reset();
    g_ctx.in_frame    = true;
    g_ctx.screen_w    = GetScreenWidth();
    g_ctx.screen_h    = GetScreenHeight();
    g_ctx.read_idx    = 0;
    g_ctx.write_idx   = 0;
    g_scroll_cursor   = 0;

    g_ctx.root = AllocNode(Node::Type::Container);
    if (g_ctx.root) {
        g_ctx.root->cx = 0;
        g_ctx.root->cy = 0;
        // Root is pinned to the window so children can Grow to fill it.
        g_ctx.root->layout.width = {SizeMode::Fixed, (float)g_ctx.screen_w, 0.0f, 0.0f};
        g_ctx.root->layout.height = {SizeMode::Fixed, (float)g_ctx.screen_h, 0.0f, 0.0f};
        g_ctx.root->cw = (float)g_ctx.screen_w;
        g_ctx.root->ch = (float)g_ctx.screen_h;
    }
    g_ctx.stack_depth = 0;
}

namespace {

// Forward decl.
void RenderNode(Node* n, float ox, float oy);

void RenderChildren(Node* n, float ox, float oy) {
    for (Node* c = n->first_child; c; c = c->next_sibling) RenderNode(c, ox, oy);
}

void StoreResult(const Node* n, const WidgetResult& r) {
    if (n->result_index >= 0 && n->result_index < Context::MAX_WIDGETS)
        g_ctx.results[g_ctx.write_buf][n->result_index] = r;
}

// RayGui draws a widget's left label OUTSIDE its bounds (to the left). To keep
// it inside the cell the flex engine allocated, shift the interactive bounds
// right by the label width and hand RayGui the reduced rect.
float LeftLabelWidth(const char* lbl) {
    if (!lbl || !*lbl) return 0.0f;
    const int ts = GuiGetStyle(DEFAULT, TEXT_SIZE);
    return MeasureTextWidth(lbl, ts) + 8.0f;
}

void RenderNode(Node* n, float ox, float oy) {
    if (!n) return;
    Rectangle b = Rect(*n, ox, oy);
    auto& P = n->payload;

    switch (n->type) {
        case Node::Type::Container:
            RenderChildren(n, ox, oy);
            break;

        case Node::Type::Panel:
            GuiPanel(b, P.titled.title);
            RenderChildren(n, ox, oy);
            break;

        case Node::Type::GroupBox:
            GuiGroupBox(b, P.titled.title);
            RenderChildren(n, ox, oy);
            break;

        case Node::Type::ScrollPanel: {
            // Content rect = natural size of the subtree on each axis.
            Rectangle content{b.x, b.y,
                              n->nat_w > n->cw ? n->nat_w : n->cw,
                              n->nat_h > n->ch ? n->nat_h : n->ch};
            Vector2* scroll = P.scroll.scroll_x
                                  ? reinterpret_cast<Vector2*>(P.scroll.scroll_x)
                                  : nullptr;
            Rectangle view{};
            GuiScrollPanel(b, nullptr, content, scroll, &view);
            BeginScissorMode((int)view.x, (int)view.y, (int)view.width,
                             (int)view.height);
            const float sx = scroll ? scroll->x : 0.0f;
            const float sy = scroll ? scroll->y : 0.0f;
            RenderChildren(n, ox + sx, oy + sy);
            EndScissorMode();
            break;
        }

        case Node::Type::Button: {
            WidgetResult r;
            r.b = GuiButton(b, P.button.text) != 0;
            StoreResult(n, r);
            break;
        }
        case Node::Type::Toggle: {
            WidgetResult r;
            r.b = GuiToggle(b, P.toggle.text, P.toggle.value) != 0;
            StoreResult(n, r);
            break;
        }
        case Node::Type::Checkbox: {
            // Draw the box as a square (height x height); RayGui renders the
            // label to the right of it. The cell already reserves the extra width.
            Rectangle cb{b.x, b.y, b.height, b.height};
            WidgetResult r;
            r.b = GuiCheckBox(cb, P.checkbox.text, P.checkbox.value) != 0;
            StoreResult(n, r);
            break;
        }
        case Node::Type::Slider: {
            const float lw = LeftLabelWidth(P.slider.lbl);
            Rectangle ib{b.x + lw, b.y, b.width - lw, b.height};
            const float before = *P.slider.v;
            GuiSlider(ib, P.slider.lbl, nullptr, P.slider.v, P.slider.mn, P.slider.mx);
            WidgetResult r; r.b = *P.slider.v != before; r.f = *P.slider.v;
            StoreResult(n, r);
            break;
        }
        case Node::Type::SliderBar: {
            const float lw = LeftLabelWidth(P.slider.lbl);
            Rectangle ib{b.x + lw, b.y, b.width - lw, b.height};
            const float before = *P.slider.v;
            GuiSliderBar(ib, P.slider.lbl, nullptr, P.slider.v, P.slider.mn, P.slider.mx);
            WidgetResult r; r.b = *P.slider.v != before; r.f = *P.slider.v;
            StoreResult(n, r);
            break;
        }
        case Node::Type::Spinner: {
            const float lw = LeftLabelWidth(P.spinner.lbl);
            Rectangle ib{b.x + lw, b.y, b.width - lw, b.height};
            const int before = *P.spinner.v;
            // editMode=false: the +/- buttons still adjust the value.
            GuiSpinner(ib, P.spinner.lbl, P.spinner.v, P.spinner.mn, P.spinner.mx, false);
            WidgetResult r; r.b = *P.spinner.v != before; r.i = *P.spinner.v;
            StoreResult(n, r);
            break;
        }
        case Node::Type::TextBox: {
            const int pressed = GuiTextBox(b, P.textbox.buf, P.textbox.len,
                                           P.textbox.edit ? *P.textbox.edit : false);
            if (pressed && P.textbox.edit) *P.textbox.edit = !*P.textbox.edit;
            WidgetResult r; r.b = pressed != 0;
            StoreResult(n, r);
            break;
        }
        case Node::Type::ComboBox: {
            GuiComboBox(b, P.combo.items, P.combo.active);
            WidgetResult r; r.i = *P.combo.active;
            StoreResult(n, r);
            break;
        }
        case Node::Type::DropdownBox: {
            const bool edit = P.dropdown.edit ? *P.dropdown.edit : false;
            const int pressed = GuiDropdownBox(b, P.dropdown.items, P.dropdown.active, edit);
            if (pressed && P.dropdown.edit) *P.dropdown.edit = !*P.dropdown.edit;
            WidgetResult r; r.b = pressed != 0; r.i = *P.dropdown.active;
            StoreResult(n, r);
            break;
        }
        case Node::Type::ListView: {
            GuiListView(b, P.listview.items, P.listview.scroll, P.listview.active);
            WidgetResult r; r.i = P.listview.active ? *P.listview.active : -1;
            StoreResult(n, r);
            break;
        }
        case Node::Type::Label:
            GuiLabel(b, P.label.text);
            break;
        case Node::Type::ProgressBar: {
            const float lw = LeftLabelWidth(P.progress.lbl);
            Rectangle ib{b.x + lw, b.y, b.width - lw, b.height};
            float v = P.progress.v;  // GuiProgressBar wants a mutable pointer
            GuiProgressBar(ib, P.progress.lbl, nullptr, &v, P.progress.mn, P.progress.mx);
            break;
        }
        case Node::Type::ColorPicker: {
            Color c = ToColor(*P.colorpicker.value);
            GuiColorPicker(b, P.colorpicker.lbl, &c);
            *P.colorpicker.value = ToRGF(c);
            break;
        }
    }
}

}  // namespace

void EndFrame() {
    if (g_ctx.root) {
        ResolveLayout(g_ctx.root, g_ctx.font_size);
        BeginDrawing();
        ClearBackground(ToColor(g_ctx.background));
        RenderNode(g_ctx.root, 0.0f, 0.0f);
        EndDrawing();
    }
    // Swap result buffers: what we just wrote becomes readable next frame.
    int tmp = g_ctx.read_buf; g_ctx.read_buf = g_ctx.write_buf; g_ctx.write_buf = tmp;
    g_ctx.in_frame = false;
    g_ctx.arena    = nullptr;
}

// ---------------------------------------------------------------------------
// Containers
// ---------------------------------------------------------------------------
namespace {
Node* OpenContainer(Node::Type type, const ContainerLayout& cfg) {
    Node* n = AllocNode(type);
    if (!n) return nullptr;
    n->layout = cfg;
    AttachChild(n);
    if (g_ctx.stack_depth < Context::MAX_DEPTH)
        g_ctx.stack[g_ctx.stack_depth++] = n;
    return n;
}
void CloseContainer() {
    if (g_ctx.stack_depth > 0) g_ctx.stack_depth--;
}

// Copy only the fields a widget exposes (sizing + margin) into a node's layout.
void ApplyWidgetLayout(Node* n, const WidgetLayout& cfg) {
    n->layout.width  = cfg.width;
    n->layout.height = cfg.height;
    n->layout.margin = cfg.margin;
}
}  // namespace

void BeginContainer(const ContainerLayout& cfg) {
    OpenContainer(Node::Type::Container, cfg);
}
void EndContainer() { CloseContainer(); }

void BeginPanel(std::string_view title, const ContainerLayout& cfg) {
    Node* n = OpenContainer(Node::Type::Panel, cfg);
    if (n) n->payload.titled.title = ArenaDupZ(title);
}
void EndPanel() { CloseContainer(); }

void BeginGroupBox(std::string_view title, const ContainerLayout& cfg) {
    Node* n = OpenContainer(Node::Type::GroupBox, cfg);
    if (n) n->payload.titled.title = ArenaDupZ(title);
}
void EndGroupBox() { CloseContainer(); }

void BeginScrollPanel(const ContainerLayout& cfg) {
    Node* n = OpenContainer(Node::Type::ScrollPanel, cfg);
    if (n) {
        // Bind a persistent scroll slot (round-robin; survives across frames).
        const int idx = g_scroll_cursor < kMaxScroll ? g_scroll_cursor++ : 0;
        n->payload.scroll.scroll_x = &g_scroll_state[idx].x;
        n->payload.scroll.scroll_y = &g_scroll_state[idx].y;
    }
}
void EndScrollPanel() { CloseContainer(); }

// ---------------------------------------------------------------------------
// Widgets — build a node, reserve a result slot, return last frame's result.
// Text views are copied into the frame arena (null-terminated) for RayGui.
// ---------------------------------------------------------------------------
namespace {
Node* MakeWidget(Node::Type type, const WidgetLayout& cfg, WidgetResult* prev) {
    Node* n = AllocNode(type);
    if (!n) { if (prev) *prev = WidgetResult{}; return nullptr; }
    ApplyWidgetLayout(n, cfg);
    n->result_index = ReserveResult(prev);
    AttachChild(n);
    return n;
}
}  // namespace

bool Button(std::string_view text, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::Button, cfg, &prev);
    if (n) n->payload.button.text = ArenaDupZ(text);
    return prev.b;
}

bool Toggle(std::string_view text, bool* value, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::Toggle, cfg, &prev);
    if (n) { n->payload.toggle.text = ArenaDupZ(text); n->payload.toggle.value = value; }
    return prev.b;
}

bool Checkbox(std::string_view text, bool* value, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::Checkbox, cfg, &prev);
    if (n) { n->payload.checkbox.text = ArenaDupZ(text); n->payload.checkbox.value = value; }
    return prev.b;
}

bool Slider(std::string_view label, float* value, float min, float max, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::Slider, cfg, &prev);
    if (n) { n->payload.slider = {ArenaDupZ(label), value, min, max}; }
    return prev.b;
}

bool SliderBar(std::string_view label, float* value, float min, float max, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::SliderBar, cfg, &prev);
    if (n) { n->payload.slider = {ArenaDupZ(label), value, min, max}; }
    return prev.b;
}

bool Spinner(std::string_view label, int* value, int min, int max, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::Spinner, cfg, &prev);
    if (n) { n->payload.spinner = {ArenaDupZ(label), value, min, max}; }
    return prev.b;
}

bool TextBox(char* buf, int max_len, bool* edit_mode, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::TextBox, cfg, &prev);
    if (n) { n->payload.textbox = {buf, max_len, edit_mode}; }
    return prev.b;
}

int ComboBox(std::string_view items, int* active, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::ComboBox, cfg, &prev);
    if (n) { n->payload.combo = {ArenaDupZ(items), active}; }
    return prev.i;
}

bool DropdownBox(std::string_view items, int* active, bool* edit_mode, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::DropdownBox, cfg, &prev);
    if (n) { n->payload.dropdown = {ArenaDupZ(items), active, edit_mode}; }
    return prev.b;
}

int ListView(std::string_view items, int* scroll_idx, int* active, const WidgetLayout& cfg) {
    WidgetResult prev;
    Node* n = MakeWidget(Node::Type::ListView, cfg, &prev);
    if (n) { n->payload.listview = {ArenaDupZ(items), scroll_idx, active}; }
    return prev.i;
}

void Label(std::string_view text, const WidgetLayout& cfg) {
    Node* n = AllocNode(Node::Type::Label);
    if (!n) return;
    ApplyWidgetLayout(n, cfg);
    n->payload.label.text = ArenaDupZ(text);
    AttachChild(n);
}

void ProgressBar(std::string_view label, float value, float min, float max, const WidgetLayout& cfg) {
    Node* n = AllocNode(Node::Type::ProgressBar);
    if (!n) return;
    ApplyWidgetLayout(n, cfg);
    n->payload.progress = {ArenaDupZ(label), value, min, max};
    AttachChild(n);
}

void ColorPicker(std::string_view label, RGFColor* value, const WidgetLayout& cfg) {
    Node* n = AllocNode(Node::Type::ColorPicker);
    if (!n) return;
    ApplyWidgetLayout(n, cfg);
    n->payload.colorpicker = {ArenaDupZ(label), value};
    AttachChild(n);
}

// ---------------------------------------------------------------------------
// Fonts
// ---------------------------------------------------------------------------
FontHandle LoadFont(std::string_view path, int size) {
    if (g_font_count >= kMaxFonts) {
        std::fprintf(stderr, "[FlexGui] font table full (%d).\n", kMaxFonts);
        return DEFAULT_FONT;
    }
    const std::string path_z(path);
    Font f = LoadFontEx(path_z.c_str(), size, nullptr, 0);
    if (f.texture.id == 0) {
        std::fprintf(stderr, "[FlexGui] failed to load font '%s'.\n", path_z.c_str());
        return DEFAULT_FONT;
    }
    const FontHandle h = static_cast<FontHandle>(g_font_count);
    g_fonts[g_font_count++] = f;
    g_ctx.font_size = size;
    return h;
}

void UnloadFont(FontHandle font) {
    if (font == DEFAULT_FONT || font >= (FontHandle)g_font_count) return;
    if (g_fonts[font].texture.id) {
        ::UnloadFont(g_fonts[font]);
        g_fonts[font] = Font{};
    }
}

void SetActiveFont(FontHandle font) {
    g_ctx.active_font = font;
    if (font == DEFAULT_FONT)              GuiSetFont(GetFontDefault());
    else if (font < (FontHandle)g_font_count) GuiSetFont(g_fonts[font]);
}

void SetFontSize(int size) {
    g_ctx.font_size = size;
    GuiSetStyle(DEFAULT, TEXT_SIZE, size);
}

}  // namespace FlexGui
