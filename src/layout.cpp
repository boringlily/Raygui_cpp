// src/layout.cpp — the flex layout engine. Zero heap, no raylib.
//
// Per-axis Clay-style sizing: each of width/height is independently Fit, Grow,
// or Fixed (with min/max clamps). Three logical passes:
//
//   1. Measure (bottom-up):   each node's content/Fit size → nat_w/nat_h, then
//                             seed cw/ch from its AxisSize.
//   2. Grow/shrink (top-down): distribute a container's leftover main-axis space
//                             to Grow children (or shrink on overflow); Grow
//                             children fill the cross axis.
//   3. Position:              place children with gap + Align(x,y) mapping.
//
// Text sizing reaches raylib only through MeasureTextWidth() (defined in
// rgf_impl.cpp), so this file stays platform-agnostic.
#include "internal.h"

namespace FlexGui {
namespace {

// Default intrinsic sizes (px) for leaf widgets that declare no explicit size.
struct DefaultSize { float w, h; };

DefaultSize IntrinsicDefault(const Node& n) noexcept {
    switch (n.type) {
        case Node::Type::Button:      return {120, 28};
        case Node::Type::Toggle:      return {110, 28};
        case Node::Type::Checkbox:    return {120, 24};
        case Node::Type::Slider:      return {220, 24};
        case Node::Type::SliderBar:   return {220, 24};
        case Node::Type::Spinner:     return {140, 28};
        case Node::Type::TextBox:     return {200, 28};
        case Node::Type::ComboBox:    return {160, 28};
        case Node::Type::DropdownBox: return {160, 28};
        case Node::Type::ListView:    return {180, 120};
        case Node::Type::Label:       return {  0, 22};  // width measured below
        case Node::Type::ProgressBar: return {220, 22};
        case Node::Type::ColorPicker: return {180, 140};
        default:                      return {  0,  0};
    }
}

bool IsContainer(const Node& n) noexcept {
    switch (n.type) {
        case Node::Type::Container:
        case Node::Type::Panel:
        case Node::Type::GroupBox:
        case Node::Type::ScrollPanel: return true;
        default:                      return false;
    }
}

// Extra inset that titled containers reserve so their children don't overlap
// the chrome RayGui draws (panel header / group-box border).
float ChromeTop(const Node& n) noexcept {
    switch (n.type) {
        case Node::Type::Panel:    return 24.0f;  // status-bar header
        case Node::Type::GroupBox: return 16.0f;  // label sits on the top border
        default:                   return 0.0f;
    }
}

bool IsRow(const Node& n) noexcept { return n.layout.flex_direction == Direction::Row; }

// Main/cross extent of a child as seen by its parent's orientation.
float NodeMain (const Node& parent, const Node& c) noexcept { return IsRow(parent) ? c.cw : c.ch; }
float NodeCross(const Node& parent, const Node& c) noexcept { return IsRow(parent) ? c.ch : c.cw; }

// A child's outer margin along the parent's main / cross axes. "Lead" is the
// leading edge (left/top); the totals include both edges.
float MarginMainLead (const Node& parent, const Node& c) noexcept {
    return IsRow(parent) ? c.layout.margin.left : c.layout.margin.top; }
float MarginCrossLead(const Node& parent, const Node& c) noexcept {
    return IsRow(parent) ? c.layout.margin.top  : c.layout.margin.left; }
float MarginMain (const Node& parent, const Node& c) noexcept {
    const Edges& m = c.layout.margin;
    return IsRow(parent) ? m.left + m.right : m.top + m.bottom; }
float MarginCross(const Node& parent, const Node& c) noexcept {
    const Edges& m = c.layout.margin;
    return IsRow(parent) ? m.top + m.bottom : m.left + m.right; }

// Seed an axis to its starting size given the measured content size.
float SeedAxis(const AxisSize& a, float content) noexcept {
    switch (a.mode) {
        case SizeMode::Fixed: return a.value;
        case SizeMode::Fit:
        case SizeMode::Grow:  return content > a.min ? content : a.min;  // Grow expands later
    }
    return content;
}

// Map Align(x,y) onto a Start/Center/End code (0/1/2) for the main & cross axes.
int AxSCE(AlignX x) noexcept { return x == AlignX::Left ? 0 : x == AlignX::Center ? 1 : 2; }
int AySCE(AlignY y) noexcept { return y == AlignY::Top  ? 0 : y == AlignY::Middle ? 1 : 2; }
int MainAlign (const Node& p) noexcept { return IsRow(p) ? AxSCE(p.layout.align_x) : AySCE(p.layout.align_y); }
int CrossAlign(const Node& p) noexcept { return IsRow(p) ? AySCE(p.layout.align_y) : AxSCE(p.layout.align_x); }

int g_font_for_measure = 16;  // set per ResolveLayout() call

// ---- Pass 1: measure -------------------------------------------------------

void Measure(Node* n) noexcept {
    if (!n) return;

    if (!IsContainer(*n)) {
        DefaultSize d = IntrinsicDefault(*n);
        float w_content = d.w;
        float h_content = d.h;
        if (n->type == Node::Type::Label && n->p().label.text) {
            w_content = MeasureTextWidth(n->p().label.text, g_font_for_measure) + 4.0f;
        } else if (n->type == Node::Type::Checkbox) {
            // Square box (= row height) plus the label drawn to its right.
            w_content = d.h;
            if (n->p().checkbox.text && *n->p().checkbox.text)
                w_content += MeasureTextWidth(n->p().checkbox.text, g_font_for_measure) + 8.0f;
        } else {
            // Widgets whose left label is drawn inside the cell need extra width
            // to keep the interactive area usable (see rgf_impl.cpp).
            const char* lbl = nullptr;
            switch (n->type) {
                case Node::Type::Slider:
                case Node::Type::SliderBar:   lbl = n->p().slider.lbl;   break;
                case Node::Type::Spinner:     lbl = n->p().spinner.lbl;  break;
                case Node::Type::ProgressBar: lbl = n->p().progress.lbl; break;
                default: break;
            }
            if (lbl && *lbl) w_content += MeasureTextWidth(lbl, g_font_for_measure) + 8.0f;
        }
        n->nat_w = w_content;
        n->nat_h = h_content;
        n->cw = SeedAxis(n->layout.width, w_content);
        n->ch = SeedAxis(n->layout.height, h_content);
        return;
    }

    // Measure children first, then shrink-wrap content around them.
    for (Node* c = n->first_child; c; c = c->next_sibling) Measure(c);

    const bool   row = IsRow(*n);
    const float  gap = n->layout.gap;
    const Edges& pad = n->layout.padding;
    float main_sum  = 0.0f;
    float cross_max = 0.0f;
    int   count     = 0;
    for (Node* c = n->first_child; c; c = c->next_sibling) {
        main_sum += NodeMain(*n, *c) + MarginMain(*n, *c);
        const float cs = NodeCross(*n, *c) + MarginCross(*n, *c);
        if (cs > cross_max) cross_max = cs;
        ++count;
    }
    if (count > 1) main_sum += gap * (count - 1);

    float content_w = row ? main_sum  : cross_max;
    float content_h = row ? cross_max : main_sum;
    content_w += pad.left + pad.right;
    content_h += pad.top + pad.bottom + ChromeTop(*n);

    n->nat_w = content_w;
    n->nat_h = content_h;
    n->cw = SeedAxis(n->layout.width, content_w);
    n->ch = SeedAxis(n->layout.height, content_h);
}

// ---- Pass 2 + 3: distribute and place a single run of children -------------

void PlaceLine(Node& parent, Node** items, int n, float main0, float main_extent,
               float cross0, float cross_extent) noexcept {
    const bool  row = IsRow(parent);
    const float gap = parent.layout.gap;
    const float gaps = n > 1 ? gap * (n - 1) : 0.0f;

    auto mainOf      = [&](Node* c) -> float& { return row ? c->cw : c->ch; };
    auto crossOf     = [&](Node* c) -> float& { return row ? c->ch : c->cw; };
    auto mainAxisOf  = [&](Node* c) -> const AxisSize& { return row ? c->layout.width : c->layout.height; };
    auto crossAxisOf = [&](Node* c) -> const AxisSize& { return row ? c->layout.height : c->layout.width; };

    // 1a. Main-axis grow: hand leftover space to Grow children, equal shares,
    //     clamped to each child's max, redistributing the remainder. Each child's
    //     outer margin consumes main-axis space but never grows/shrinks itself.
    float used = gaps;
    for (int i = 0; i < n; ++i) used += mainOf(items[i]) + MarginMain(parent, *items[i]);
    float leftover = main_extent - used;

    if (leftover > 0.5f) {
        for (int guard = 0; guard < 8 && leftover > 0.5f; ++guard) {
            int growable = 0;
            for (int i = 0; i < n; ++i) {
                const AxisSize& a = mainAxisOf(items[i]);
                if (a.mode == SizeMode::Grow && (a.max == 0.0f || mainOf(items[i]) < a.max))
                    ++growable;
            }
            if (growable == 0) break;
            const float share = leftover / growable;
            float consumed = 0.0f;
            for (int i = 0; i < n; ++i) {
                const AxisSize& a = mainAxisOf(items[i]);
                if (a.mode != SizeMode::Grow) continue;
                if (a.max != 0.0f && mainOf(items[i]) >= a.max) continue;
                float room = share;
                if (a.max != 0.0f && mainOf(items[i]) + room > a.max)
                    room = a.max - mainOf(items[i]);
                mainOf(items[i]) += room;
                consumed += room;
            }
            leftover -= consumed;
            if (consumed < 0.5f) break;
        }
    } else if (leftover < -0.5f) {
        // 1b. Overflow: shrink children that sit above their min, proportionally.
        float deficit = -leftover;
        for (int guard = 0; guard < 8 && deficit > 0.5f; ++guard) {
            float pool = 0.0f;
            for (int i = 0; i < n; ++i) {
                const float room = mainOf(items[i]) - mainAxisOf(items[i]).min;
                if (room > 0.0f) pool += room;
            }
            if (pool < 0.5f) break;
            const float take  = deficit < pool ? deficit : pool;
            const float ratio = take / pool;
            float consumed = 0.0f;
            for (int i = 0; i < n; ++i) {
                const float room = mainOf(items[i]) - mainAxisOf(items[i]).min;
                if (room > 0.0f) { const float d = room * ratio; mainOf(items[i]) -= d; consumed += d; }
            }
            deficit -= consumed;
            if (consumed < 0.5f) break;
        }
    }

    // 2. Cross-axis: Grow children fill the cross extent minus their margin.
    for (int i = 0; i < n; ++i) {
        const AxisSize& a = crossAxisOf(items[i]);
        if (a.mode == SizeMode::Grow) {
            float v = cross_extent - MarginCross(parent, *items[i]);
            if (a.max != 0.0f && v > a.max) v = a.max;
            if (v < a.min) v = a.min;
            crossOf(items[i]) = v;
        }
    }

    // 3. Main-axis distribution / alignment.
    float used2 = gaps;
    for (int i = 0; i < n; ++i) used2 += mainOf(items[i]) + MarginMain(parent, *items[i]);
    float slack = main_extent - used2;
    if (slack < 0.0f) slack = 0.0f;

    float cursor  = main0;
    float spacing = gap;
    if (parent.layout.space_between && n > 1) {
        spacing = gap + slack / (n - 1);
    } else if (parent.layout.space_around && n > 0) {
        const float unit = slack / n;
        cursor  += unit * 0.5f;
        spacing  = gap + unit;
    } else {
        const int ma = MainAlign(parent);
        if (ma == 1)      cursor += slack * 0.5f;
        else if (ma == 2) cursor += slack;
    }

    const int ca = CrossAlign(parent);
    for (int i = 0; i < n; ++i) {
        Node* c = items[i];
        const float cs = crossOf(c);
        // Align within the cross extent left after this child's cross margin.
        const float cross_avail = cross_extent - MarginCross(parent, *c);
        float cross_pos = cross0 + MarginCrossLead(parent, *c);
        if (ca == 1)      cross_pos += (cross_avail - cs) * 0.5f;
        else if (ca == 2) cross_pos += (cross_avail - cs);

        const float place_main = cursor + MarginMainLead(parent, *c);
        if (row) { c->cx = place_main; c->cy = cross_pos; }
        else     { c->cx = cross_pos;  c->cy = place_main; }

        cursor += MarginMain(parent, *c) + mainOf(c) + spacing;

        if (IsContainer(*c)) LayoutTree(c, c->cx, c->cy, c->cw, c->ch);
    }
}

}  // namespace

void LayoutTree(Node* root, float x, float y, float w, float h) noexcept {
    if (!root) return;
    root->cx = x; root->cy = y; root->cw = w; root->ch = h;

    const Edges& pad   = root->layout.padding;
    const float chrome = ChromeTop(*root);
    const float inner_x = x + pad.left;
    const float inner_y = y + pad.top + chrome;
    const float inner_w = w - pad.left - pad.right;
    const float inner_h = h - pad.top - pad.bottom - chrome;

    const bool  row = IsRow(*root);
    const float gap = root->layout.gap;

    // A ScrollPanel lays its children out at their natural content extent on the
    // main axis (so content can exceed the view and become scrollable); the
    // render pass clips to the view and applies the scroll offset.
    float main_override = -1.0f;
    if (root->type == Node::Type::ScrollPanel) {
        const float pad_main   = row ? pad.left + pad.right : pad.top + pad.bottom;
        const float nat_main   = row ? root->nat_w : root->nat_h;
        const float nat_inner  = nat_main - pad_main - (row ? 0.0f : chrome);
        const float view_inner = row ? inner_w : inner_h;
        main_override = nat_inner > view_inner ? nat_inner : view_inner;
    }

    const float main_extent  = main_override >= 0.0f ? main_override
                                                     : (row ? inner_w : inner_h);
    const float cross_extent = row ? inner_h : inner_w;

    if (root->child_count == 0) return;

    Node* line[Context::MAX_WIDGETS];

    if (root->layout.wrap == Wrap::NoWrap) {
        int n = 0;
        for (Node* c = root->first_child; c && n < Context::MAX_WIDGETS;
             c = c->next_sibling)
            line[n++] = c;
        PlaceLine(*root, line, n, row ? inner_x : inner_y, main_extent,
                  row ? inner_y : inner_x, cross_extent);
        return;
    }

    // Wrapping: greedily fill lines along the main axis, stack on the cross axis.
    float cross_cursor = row ? inner_y : inner_x;
    int   n = 0;
    float run_main = 0.0f;
    float line_cross = 0.0f;
    Node* c = root->first_child;
    while (c) {
        const float ms = NodeMain(*root, *c) + MarginMain(*root, *c);
        const float add = (n > 0 ? gap : 0.0f) + ms;
        if (n > 0 && run_main + add > main_extent) {
            PlaceLine(*root, line, n, row ? inner_x : inner_y, main_extent,
                      cross_cursor, line_cross);
            cross_cursor += line_cross + gap;
            n = 0; run_main = 0.0f; line_cross = 0.0f;
        }
        line[n++] = c;
        run_main += (n > 1 ? gap : 0.0f) + ms;
        const float cs = NodeCross(*root, *c) + MarginCross(*root, *c);
        if (cs > line_cross) line_cross = cs;
        c = c->next_sibling;
    }
    if (n > 0)
        PlaceLine(*root, line, n, row ? inner_x : inner_y, main_extent,
                  cross_cursor, line_cross);
}

// Entry point used by EndFrame(): measure then place the whole tree.
void ResolveLayout(Node* root, int font_size) noexcept {
    g_font_for_measure = font_size;
    Measure(root);
    LayoutTree(root, root->cx, root->cy, root->cw, root->ch);
}

}  // namespace FlexGui
