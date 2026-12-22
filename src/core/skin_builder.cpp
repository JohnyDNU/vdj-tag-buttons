#include "skin_builder.h"

#include <cmath>

#include <algorithm>
#include <vector>

namespace tagbuttons {

namespace {

// Layout constants (pixels).
constexpr int kWindowWidth = 420;
constexpr int kMargin = 8;
constexpr int kHeaderHeight = 26;
constexpr int kButtonHeight = 26;
constexpr int kButtonGap = 6;
constexpr int kGroupGap = 14;
constexpr int kColumns = 4;
constexpr int kButtonWidth = (kWindowWidth - 2 * kMargin - (kColumns - 1) * kButtonGap) / kColumns;
constexpr int kRadius = 5;

constexpr const char* kFont = "arial";
constexpr int kStatusFontSize = 12;

// Colors (0xRRGGBBAA).
constexpr Color kBorder = 0x0A0A0AFF;

struct Palette {
    Color normal;
    Color highlighted;
};
constexpr Palette kNeutral{0x2F3034FF, 0x1287E0FF};
constexpr Palette kDanger{0x4A2A2AFF, 0xB03030FF};
constexpr Palette kSelected{0xC07A10FF, 0xE09A30FF};
// Word buttons by state over the selection.
constexpr Palette kWordOff{0x2F3034FF, 0x44474DFF};
constexpr Palette kWordMixed{0x2A4F6EFF, 0x3A6F98FF};
constexpr Palette kWordOn{0x1287E0FF, 0x3AA0F0FF};
// Header icon buttons: background until the mouse is over them.
constexpr Palette kHeaderFlat{0x1E1F22FE, 0x2F3034FF};

// Button colours for VirtualDJ's light "Daylight" scheme, from the default
// Pro skin's light-mode defines.
Color Themed(Color c, bool light) {
    if (!light) return c;
    struct Pair {
        Color dark, light;
    };
    static const Pair kMap[] = {
        {0x1E1F22FE, 0xDDDDDDFE},  // header icon buttons
        {0x0A0A0AFF, 0x6B6C6DFF},  // border
        {0x2F3034FF, 0xEEEEEEFF},  // neutral / word off
        {0x44474DFF, 0xCFD0D2FF},  // word off, highlighted
        {0x1287E0FF, 0x8CBBD0FF},  // neutral highlighted, word on
        {0x3AA0F0FF, 0x6FA8C2FF},  // word on, highlighted
        {0x2A4F6EFF, 0xC6DCE6FF},  // word mixed
        {0x3A6F98FF, 0xA9CBDAFF},  // word mixed, highlighted
        {0x4A2A2AFF, 0xE7C3C5FF},  // danger
        {0xB03030FF, 0xD2979BFF},  // danger, highlighted
        {0xC07A10FF, 0xF5C5ABFF},  // selected
        {0xE09A30FF, 0xEFAF8CFF},  // selected, highlighted
    };
    for (const Pair& p : kMap) {
        if (p.dark == c) return p.light;
    }
    return c;
}

const char* ButtonTextColor(bool light) { return light ? "#000000" : "#FFFFFF"; }
const char* LabelTextColor(bool light) { return light ? "#333333" : "#BBBBBB"; }

// Colours of VirtualDJ's default Pro skin (Skins\Default\Pro.xml,
// deck="master" values) per '@$colorscheme'. display: body of an effect
// window; background2: its title bar; white: its title text.
struct SchemeColors {
    Color display, background2, white, lines;
};
const SchemeColors kSchemes[4] = {
    {0x131315FF, 0x323336FF, 0xE3E3E3FF, 0x454545FF},  // 0 Default
    {0x0D0E10FF, 0x262628FF, 0xE3E3E3FF, 0x454545FF},  // 1 Contrast
    {0xEEEEEEFF, 0xD7D7D7FF, 0x000000FF, 0xBCBCBCFF},  // 2 Daylight ("white" is black)
    {0x0D0E10FF, 0x262628FF, 0xE3E3E3FF, 0x282828FF},  // 3 Dark Mode
};
std::string HexColor(Color c);

// The layout uses the palette constants as roles; buttons keep the plugin's
// look, the window takes the scheme's background, title bar and lines.
struct Theme {
    bool light = false;
    SchemeColors c{};

    Color Background() const { return c.display; }
    Color HeaderBackground() const { return c.background2; }
    std::string TitleColor() const { return HexColor(c.white); }
    Color Lines() const { return c.lines; }
    Color Border() const { return Themed(kBorder, light); }
    Palette Map(const Palette& p) const {
        if (p.normal == kHeaderFlat.normal) {
            return {HeaderBackground(), Themed(kNeutral.normal, light)};
        }
        return {Themed(p.normal, light), Themed(p.highlighted, light)};
    }
    std::string ButtonText() const { return ButtonTextColor(light); }
    std::string LabelColor() const { return LabelTextColor(light); }
    Color IconPixels() const { return light ? 0x000000FFu : 0xFFFFFFFFu; }
};

Theme MakeTheme(const SkinOptions& options) {
    Theme t;
    t.light = options.colorScheme == 2;
    const int scheme = options.colorScheme >= 0 && options.colorScheme < 4 ? options.colorScheme : 0;
    t.c = kSchemes[scheme];
    return t;
}

struct Rect {
    int x, y, w, h;
};

struct ButtonItem {
    Rect rect;
    std::string action;
    std::string label;
    std::string tooltip;
    Palette palette;
    // Variant buttons: drawn once per palette in `variants`; copy i is
    // visible only while `variantVar` equals `variantBase + i`.
    std::string variantVar;
    int variantBase = 0;
    std::vector<Palette> variants;
    // If set, the label is read from this variable.
    std::string textVar;
    // If set, a VirtualDJ system icon (sysicon) instead of the label.
    std::string icon;
    // Optional visibility script for plain buttons.
    std::string visibility;
};

struct LabelItem {
    Rect rect;
    std::string text;
    int size;
    const char* align;
    // If set, the text is read from this variable instead of `text`.
    const char* variable = nullptr;
    std::string visibility;
    bool title = false;  // window title: brighter, bold
};

struct Separator {
    int y;
    std::string visibility;
};

struct Layout {
    std::vector<ButtonItem> buttons;
    std::vector<LabelItem> labels;
    std::vector<Separator> separators;
    int height = 0;
};

std::string Num(int value) {
    return std::to_string(value);
}

// `text`, not `format`: format interprets %-codes and backticks.
std::string TextElement(const std::string& text, int size, const char* color, const char* align) {
    return "<text font=\"" + std::string(kFont) + "\" size=\"" + Num(size) + "\" fontsize=\"" +
           Num(size) + "\" color=\"" + color + "\" align=\"" + align + "\" text=\"" +
           EscapeXml(text) + "\"/>";
}

// Returns the y below the last row.
int LayoutWordGrid(Layout& layout, const WordList& list, int top, const SkinOptions& options) {
    int y = top;
    size_t flatIndex = 0;
    for (size_t g = 0; g < list.size(); ++g) {
        if (g > 0) {
            layout.separators.push_back({y + kGroupGap / 2 - 1, ""});
            y += kGroupGap;
        }
        const WordGroup& group = list[g];
        for (size_t w = 0; w < group.size(); ++w, ++flatIndex) {
            const int col = static_cast<int>(w % kColumns);
            const int row = static_cast<int>(w / kColumns);
            const Rect r{kMargin + col * (kButtonWidth + kButtonGap),
                         y + row * (kButtonHeight + kButtonGap), kButtonWidth, kButtonHeight};
            ButtonItem b{r, options.actionFor(UiCommand::ToggleWord, flatIndex), group[w],
                         Tr(options.language, Text::WordTip), kWordOff};
            b.variantVar = StateVarName(flatIndex);
            b.variants = {kWordOff, kWordMixed, kWordOn};
            layout.buttons.push_back(b);
        }
        const int rows = static_cast<int>((group.size() + kColumns - 1) / kColumns);
        y += rows * (kButtonHeight + kButtonGap) - kButtonGap;
    }
    return y;
}

constexpr int kHeaderButtonH = kHeaderHeight - 4;
// Icons drawn into the skin image: VirtualDJ has no system icon for them.
constexpr const char* kDrawnRefresh = "drawn:refresh";
constexpr const char* kDrawnPin = "drawn:pin";
constexpr const char* kDrawnCheck = "drawn:check";  // check box, on
constexpr const char* kDrawnEmpty = "drawn:empty";  // check box, off (no picture)
bool IsDrawnIcon(const std::string& icon) { return icon.rfind("drawn:", 0) == 0; }

constexpr int kContentTop = kMargin + kHeaderHeight + kButtonGap;

// Window header shared by both views, like an effect window of the default
// skin.
void LayoutHeader(Layout& layout, const SkinOptions& options) {
    const int y = kMargin;
    const int h = kHeaderButtonH;
    LabelItem title{Rect{kMargin, y, 200, h}, "Tag Buttons", 14, "left"};
    title.title = true;
    layout.labels.push_back(title);
    int x = kWindowWidth - kMargin;
    auto icon = [&](UiCommand command, const char* sysicon, Text tooltip,
                    const std::string& visibility) {
        ButtonItem b{Rect{x - h, y, h, h}, options.actionFor(command, 0), "",
                     Tr(options.language, tooltip), kHeaderFlat};
        b.icon = sysicon;
        b.visibility = visibility;
        layout.buttons.push_back(b);
    };
    const std::string always = "";
    icon(UiCommand::CloseWindow, "close", Text::CloseTip, always);
    x -= h + 4;
    icon(UiCommand::DockWindow, kDrawnPin, Text::DockTip, always);
    x -= h + 4;
    const std::string view = std::string("var_equal '") + kViewVarName + "' ";
    icon(UiCommand::OpenSettings, "settings", Text::SettingsTip, view + "0 ? true : false");
    icon(UiCommand::CloseSettings, kDrawnCheck, Text::DoneTip, view + "1 ? true : false");
    x -= h + 4;
    icon(UiCommand::ScanSelection, kDrawnRefresh, Text::RefreshTip, view + "0 ? true : false");
    layout.separators.push_back({kMargin + kHeaderHeight, ""});
}

// Returns the y below the main view.
int LayoutMain(Layout& layout, const WordList& list, const SkinOptions& options) {
    int y = kContentTop;
    if (CountWords(list) == 0) {
        layout.labels.push_back({Rect{kMargin, y, kWindowWidth - 2 * kMargin, kButtonHeight},
                                 Tr(options.language, Text::NoButtons), 12, "left"});
        y += kButtonHeight;
    } else {
        y = LayoutWordGrid(layout, list, y, options);
    }
    // Status line; its text comes from kStatusVarName.
    y += kButtonGap + kStatusFontSize;
    layout.labels.push_back({Rect{kMargin, y, kWindowWidth - 2 * kMargin, 18}, options.status,
                             kStatusFontSize, "left", kStatusVarName});
    return y + 18;
}

// Returns the y below the settings view.
int LayoutSettings(Layout& layout, const SkinOptions& options) {
    int y = kContentTop;
    const int headerH = kHeaderButtonH;
    layout.buttons.push_back({Rect{kMargin, y, 30, headerH},
                              options.actionFor(UiCommand::AddWord, 0), "+",
                              Tr(options.language, Text::AddTip), kNeutral});
    ButtonItem reload{Rect{kMargin + 36, y, 30, headerH},
                      options.actionFor(UiCommand::ReloadList, 0), "",
                      Tr(options.language, Text::ReloadTip), kNeutral};
    reload.icon = kDrawnRefresh;
    layout.buttons.push_back(reload);
    // One button per field, picked by kFieldVarName.
    const int fieldX = kMargin + 36 + 36;
    const int fieldW = 140;
    const TagField fields[] = {TagField::Comment, TagField::User1, TagField::User2};
    for (TagField f : fields) {
        const std::string name = f == TagField::Comment ? Tr(options.language, Text::FieldComment)
                                                         : FieldDisplayName(f);
        ButtonItem field{Rect{fieldX, y, fieldW, headerH},
                         options.actionFor(UiCommand::CycleField, 0),
                         Tr(options.language, Text::FieldLabel, {name}),
                         Tr(options.language, Text::FieldTip), kNeutral};
        field.visibility = std::string("var_equal '") + kFieldVarName + "' " +
                           Num(FieldIndex(f)) + " ? true : false";
        layout.buttons.push_back(field);
    }
    // Check box: one button per state, picked by kDebugLogVarName.
    const int boxX = fieldX + fieldW + 12;
    for (int on = 0; on <= 1; ++on) {
        ButtonItem box{Rect{boxX, y, headerH, headerH},
                       options.actionFor(UiCommand::ToggleDebugLog, 0), "",
                       Tr(options.language, Text::DebugLogTip), kNeutral};
        box.icon = on ? kDrawnCheck : kDrawnEmpty;
        box.visibility = std::string("var_equal '") + kDebugLogVarName + "' " + Num(on) +
                         " ? true : false";
        layout.buttons.push_back(box);
    }
    const int labelX = boxX + headerH + 6;
    layout.labels.push_back({Rect{labelX, y, kWindowWidth - kMargin - labelX, headerH},
                             Tr(options.language, Text::DebugLog), 12, "left"});
    y += kHeaderHeight + kButtonGap;

    // The skin has no drag and drop: tools act on the selected button.
    const std::string hasSel = std::string("var_equal '") + kHasSelectionVarName + "' 1";
    const int toolW = (kWindowWidth - 2 * kMargin - 3 * kButtonGap) / 4;
    const struct {
        UiCommand command;
        Text label;
        Text tooltip;
        Palette palette;
    } tools[] = {
        {UiCommand::MoveLeft, Text::MoveLeft, Text::MoveLeftTip, kNeutral},
        {UiCommand::MoveRight, Text::MoveRight, Text::MoveRightTip, kNeutral},
        {UiCommand::NewGroup, Text::NewGroup, Text::NewGroupTip, kNeutral},
        {UiCommand::DeleteSelected, Text::Delete, Text::DeleteTip, kDanger},
    };
    for (int i = 0; i < 4; ++i) {
        ButtonItem t{Rect{kMargin + i * (toolW + kButtonGap), y, toolW, headerH},
                     options.actionFor(tools[i].command, 0), Tr(options.language, tools[i].label),
                     Tr(options.language, tools[i].tooltip),
                     tools[i].palette};
        t.visibility = hasSel + " ? true : false";
        layout.buttons.push_back(t);
    }
    LabelItem hint{Rect{kMargin, y, kWindowWidth - 2 * kMargin, headerH},
                   Tr(options.language, Text::SettingsHint), 12,
                   "left"};
    hint.visibility = std::string("var_equal '") + kHasSelectionVarName + "' 0 ? true : false";
    layout.labels.push_back(hint);
    y += headerH + kGroupGap + 4;

    // Fixed slot grid, so edits only change variables; the line above a row
    // shows where a group starts.
    const int slots = options.settingsSlots;
    const int rowStep = kButtonHeight + kGroupGap;
    for (int row = 1; row * kColumns < slots; ++row) {
        Separator sep{y + row * rowStep - kGroupGap / 2 - 1,
                      "var_equal '" + RowSeparatorVarName(static_cast<size_t>(row)) +
                          "' 1 ? true : false"};
        layout.separators.push_back(sep);
    }
    for (int i = 0; i < slots; ++i) {
        const int col = i % kColumns;
        const int row = i / kColumns;
        ButtonItem slot{Rect{kMargin + col * (kButtonWidth + kButtonGap), y + row * rowStep,
                             kButtonWidth, kButtonHeight},
                        options.actionFor(UiCommand::SelectWord, static_cast<size_t>(i)), "",
                        Tr(options.language, Text::SlotTip), kNeutral};
        slot.variantVar = SlotKindVarName(static_cast<size_t>(i));
        slot.variantBase = 1;
        slot.variants = {kNeutral, kSelected};
        slot.textVar = SlotLabelVarName(static_cast<size_t>(i));
        layout.buttons.push_back(slot);
    }
    const int rows = (slots + kColumns - 1) / kColumns;
    if (rows > 0) y += rows * rowStep - kGroupGap;
    return y;
}

// Shows everything added since the given counts only in `view`.
void AssignView(Layout& layout, size_t buttonsFrom, size_t labelsFrom, size_t separatorsFrom,
                int view) {
    const std::string vis =
        std::string("var_equal '") + kViewVarName + "' " + Num(view) + " ? true : false";
    for (size_t i = buttonsFrom; i < layout.buttons.size(); ++i) {
        // Buttons with their own condition are hidden through its variable.
        ButtonItem& b = layout.buttons[i];
        if (b.variants.empty() && b.visibility.empty()) b.visibility = vis;
    }
    for (size_t i = labelsFrom; i < layout.labels.size(); ++i) {
        if (layout.labels[i].visibility.empty()) layout.labels[i].visibility = vis;
    }
    for (size_t i = separatorsFrom; i < layout.separators.size(); ++i) {
        if (layout.separators[i].visibility.empty()) layout.separators[i].visibility = vis;
    }
}

Layout MakeLayout(const WordList& list, const SkinOptions& options) {
    Layout layout;
    const int mainBottom = LayoutMain(layout, list, options);
    AssignView(layout, 0, 0, 0, 0);
    const size_t b0 = layout.buttons.size(), l0 = layout.labels.size(),
                 s0 = layout.separators.size();
    const int settingsBottom = LayoutSettings(layout, options);
    AssignView(layout, b0, l0, s0, 1);
    LayoutHeader(layout, options);
    const int y = std::max(mainBottom, settingsBottom);
    layout.height = std::max(y + kMargin, 60);
    return layout;
}

Palette VariantPalette(const ButtonItem& b, int variant) {
    if (b.variants.empty()) return b.palette;
    return b.variants[std::min<size_t>(static_cast<size_t>(variant), b.variants.size() - 1)];
}

std::string LabelText(const ButtonItem& b, const std::string& color) {
    if (!b.icon.empty()) {
        return "<icon sysicon=\"" + b.icon + "\" color=\"" + color + "\" colorover=\"" + color +
               "\" width=\"16\" height=\"16\"/>";
    }
    if (b.textVar.empty()) return TextElement(b.label, 12, color.c_str(), "center");
    return "<text font=\"" + std::string(kFont) + "\" size=\"12\" fontsize=\"12\" "
           "color=\"" + color + "\" align=\"center\" action=\"get_var '" +
           b.textVar + "'\"/>";
}

void AppendButton(std::string& xml, const std::string& action, const std::string& tooltip,
                  const Rect& r, int upX, int overX, const std::string& visibility,
                  const std::string& text) {
    xml += "<button action=\"" + EscapeXml(action) + "\"";
    if (!visibility.empty()) xml += " visibility=\"" + EscapeXml(visibility) + "\"";
    xml += ">\n";
    if (!tooltip.empty()) xml += "  <tooltip>" + EscapeXml(tooltip) + "</tooltip>\n";
    xml += "  <size width=\"" + Num(r.w) + "\" height=\"" + Num(r.h) + "\"/>\n";
    xml += "  <pos x=\"" + Num(r.x) + "\" y=\"" + Num(r.y) + "\"/>\n";
    xml += "  <up x=\"+" + Num(upX - r.x) + "\" y=\"+0\"/>\n";
    xml += "  <over x=\"+" + Num(overX - r.x) + "\" y=\"+0\"/>\n";
    xml += "  <down x=\"+" + Num(overX - r.x) + "\" y=\"+0\"/>\n";
    if (!text.empty()) xml += "  " + text + "\n";
    xml += "</button>\n";
}

// Separators are buttons that do nothing: a textzone with an image area is
// not drawn.
constexpr const char* kNoAction = "get_var 'tagbuttons_noop'";

std::string HexColor(Color c) {
    static const char* digits = "0123456789ABCDEF";
    std::string out = "#";
    for (int shift = 28; shift >= 8; shift -= 4) out += digits[(c >> shift) & 0xF];
    return out;
}

// One button state drawn by the skin engine, as VirtualDJ's own skins do.
std::string ShapeState(const char* tag, Color fill, Color border, int radius) {
    return std::string("  <") + tag + " color=\"" + HexColor(fill) +
           "\" shape=\"square\" border=\"" + HexColor(border) + "\" border_size=\"" +
           (border == fill ? "0" : "1") + "\" radius=\"" + Num(radius) + "\"/>\n";
}

void AppendShapeButton(std::string& xml, const std::string& action, const std::string& tooltip,
                       const Rect& r, Color normal, Color highlighted, Color border, int radius,
                       const std::string& visibility, const std::string& text) {
    xml += "<button action=\"" + EscapeXml(action) + "\"";
    if (!visibility.empty()) xml += " visibility=\"" + EscapeXml(visibility) + "\"";
    xml += ">\n";
    if (!tooltip.empty()) xml += "  <tooltip>" + EscapeXml(tooltip) + "</tooltip>\n";
    xml += "  <size width=\"" + Num(r.w) + "\" height=\"" + Num(r.h) + "\"/>\n";
    xml += "  <pos x=\"" + Num(r.x) + "\" y=\"" + Num(r.y) + "\"/>\n";
    xml += ShapeState("off", normal, border, radius);
    xml += ShapeState("over", highlighted, border, radius);
    xml += ShapeState("down", highlighted, border, radius);
    if (!text.empty()) xml += "  " + text + "\n";
    xml += "</button>\n";
}

void RenderLabels(const Layout& layout, const std::string& color, std::string& xml,
                  const std::string& titleColor);

// Refresh: an open ring with an arrowhead.
void PaintRefreshIcon(Image& image, int x, int y, int size, Color color) {
    const double c = size / 2.0, k = size / 16.0, rOut = size * 0.40, rIn = rOut - 1.6 * k;
    const double kPi = 3.14159265358979;
    const double gapFrom = -100 * kPi / 180, gapTo = -30 * kPi / 180;  // open at the top right
    image.Paint(x, y, size, size, color, [=](double px, double py) {
        const double dx = px - c, dy = py - c, d = std::sqrt(dx * dx + dy * dy);
        const double angle = std::atan2(dy, dx);
        return d <= rOut && d >= rIn && !(angle > gapFrom && angle < gapTo);
    });
    const double rm = (rOut + rIn) / 2;
    const double ax = c + rm * std::cos(gapFrom), ay = c + rm * std::sin(gapFrom);
    const double tx[3] = {ax + 3.4 * k, ax - 0.4 * k, ax - 0.4 * k};
    const double ty[3] = {ay, ay - 3.0 * k, ay + 3.0 * k};
    image.Paint(x, y, size, size, color, [=](double px, double py) {
        bool neg = false, pos = false;
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3;
            const double cross = (tx[j] - tx[i]) * (py - ty[i]) - (ty[j] - ty[i]) * (px - tx[i]);
            if (cross < 0) neg = true;
            if (cross > 0) pos = true;
        }
        return !(neg && pos);
    });
}

// Push pin, tilted by 45 degrees.
void PaintPinIcon(Image& image, int x, int y, int size, Color color) {
    const double c = size / 2.0, k = size / 16.0;
    image.Paint(x, y, size, size, color, [=](double px, double py) {
        // Rotate into the pin's own axes: v along the needle (head at the top
        // right, needle towards the bottom left), u across it.
        const double dx = px - c, dy = py - c;
        const double u = (dx + dy) * 0.70710678, v = (dy - dx) * 0.70710678;
        const double au = std::fabs(u);
        if (v >= -7 * k && v <= -2 * k) return au <= 2.6 * k;     // head
        if (v > -2 * k && v <= -0.6 * k) return au <= 4.8 * k;    // collar
        if (v > -0.6 * k && v <= 7 * k) return au <= 0.75 * k;    // needle
        return false;
    });
}

void PaintCheckIcon(Image& image, int x, int y, int size, Color color) {
    const double k = size / 16.0, half = 1.1 * k;
    const double px[3] = {3 * k, 6.5 * k, 13 * k};
    const double py[3] = {8.5 * k, 12 * k, 4 * k};
    image.Paint(x, y, size, size, color, [=](double qx, double qy) {
        for (int i = 0; i < 2; ++i) {
            const double ax = px[i], ay = py[i], bx = px[i + 1], by = py[i + 1];
            const double dx = bx - ax, dy = by - ay;
            double t = ((qx - ax) * dx + (qy - ay) * dy) / (dx * dx + dy * dy);
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            const double ex = qx - (ax + t * dx), ey = qy - (ay + t * dy);
            if (ex * ex + ey * ey <= half * half) return true;
        }
        return false;
    });
}

void PaintDrawnIcon(Image& image, const std::string& icon, int x, int y, int size, Color color) {
    if (icon == kDrawnRefresh) PaintRefreshIcon(image, x, y, size, color);
    if (icon == kDrawnPin) PaintPinIcon(image, x, y, size, color);
    if (icon == kDrawnCheck) PaintCheckIcon(image, x, y, size, color);
}

void RenderShapes(const Layout& layout, const Theme& theme, std::string& xml, Image& image) {
    xml = "<skin name=\"Tag Buttons\" version=\"8\" width=\"" + Num(kWindowWidth) +
          "\" height=\"" + Num(layout.height) + "\">\n";
    RenderLabels(layout, theme.LabelColor(), xml, theme.TitleColor());
    const Color separator = theme.Lines();
    for (const Separator& sep : layout.separators) {
        const Rect r{kMargin, sep.y, kWindowWidth - 2 * kMargin, 1};
        const size_t from = xml.size();
        AppendShapeButton(xml, kNoAction, "", r, separator, separator, separator, 0,
                          sep.visibility, "");
        // 1.5 px: a 1 px line was sometimes not drawn.
        const std::string one = "height=\"1\"", oneAndHalf = "height=\"1.5\"";
        const size_t at = xml.find(one, from);
        if (at != std::string::npos) xml.replace(at, one.size(), oneAndHalf);
    }
    // Icon sprites, one per state, right of the window. They are referenced
    // as <up x="+dx" y="+0"/>, so a sprite lies in the rows of its button;
    // sprites share columns where rows do not overlap.
    struct IconSprite {
        int x, y, w, h;
        Color fill;
        Color border;  // same as fill for the flat header icons
        std::string icon;
    };
    std::vector<IconSprite> sprites;
    int imageWidth = kWindowWidth;
    auto place = [&](const IconSprite& want) {
        for (const IconSprite& sp : sprites) {
            if (sp.y == want.y && sp.w == want.w && sp.h == want.h && sp.fill == want.fill &&
                sp.border == want.border && sp.icon == want.icon) {
                return sp.x;
            }
        }
        int x = kWindowWidth;
        for (bool moved = true; moved;) {
            moved = false;
            for (const IconSprite& sp : sprites) {
                const bool rows = want.y < sp.y + sp.h && sp.y < want.y + want.h;
                const bool cols = x < sp.x + sp.w && sp.x < x + want.w;
                if (rows && cols) {
                    x = sp.x + sp.w;
                    moved = true;
                }
            }
        }
        IconSprite placed = want;
        placed.x = x;
        sprites.push_back(placed);
        imageWidth = std::max(imageWidth, x + want.w);
        return x;
    };
    for (const ButtonItem& b : layout.buttons) {
        if (!IsDrawnIcon(b.icon)) continue;
        const Palette m = theme.Map(b.palette);
        const bool flat = b.palette.normal == kHeaderFlat.normal;
        const int up = place({0, b.rect.y, b.rect.w, b.rect.h, m.normal,
                              flat ? m.normal : theme.Border(), b.icon});
        const int over = place({0, b.rect.y, b.rect.w, b.rect.h, m.highlighted,
                                flat ? m.highlighted : theme.Border(), b.icon});
        AppendButton(xml, b.action, b.tooltip, b.rect, up, over, b.visibility, "");
    }
    for (const ButtonItem& b : layout.buttons) {
        if (IsDrawnIcon(b.icon)) continue;
        const size_t count = b.variants.empty() ? 1 : b.variants.size();
        for (size_t v = 0; v < count; ++v) {
            const Palette p = VariantPalette(b, static_cast<int>(v));
            const std::string visibility =
                b.variants.empty() ? b.visibility
                                   : "var_equal '" + b.variantVar + "' " +
                                         Num(b.variantBase + static_cast<int>(v)) +
                                         " ? true : false";
            const Palette m = theme.Map(p);
            const bool flat = p.normal == kHeaderFlat.normal;
            const std::string text = LabelText(b, theme.ButtonText());
            AppendShapeButton(xml, b.action, b.tooltip, b.rect, m.normal, m.highlighted,
                              flat ? m.normal : theme.Border(), kRadius, visibility, text);
        }
    }
    xml += "</skin>\n";
    image = Image(imageWidth, layout.height, theme.Background());
    image.FillRect(0, 0, imageWidth, kMargin + kHeaderHeight, theme.HeaderBackground());
    for (const IconSprite& sp : sprites) {
        image.FillRoundRect(sp.x, sp.y, sp.w, sp.h, kRadius, sp.fill, sp.border);
        const int icon = 12;
        PaintDrawnIcon(image, sp.icon, sp.x + (sp.w - icon) / 2, sp.y + (sp.h - icon) / 2, icon,
                       theme.IconPixels());
    }
}

void RenderLabels(const Layout& layout, const std::string& color, std::string& xml,
                  const std::string& titleColor) {
    for (const LabelItem& l : layout.labels) {
        xml += l.visibility.empty()
                   ? std::string("<textzone>\n")
                   : "<textzone visibility=\"" + EscapeXml(l.visibility) + "\">\n";
        xml += "  <size width=\"" + Num(l.rect.w) + "\" height=\"" + Num(l.rect.h) + "\"/>\n";
        xml += "  <pos x=\"" + Num(l.rect.x) + "\" y=\"" + Num(l.rect.y) + "\"/>\n";
        if (l.variable) {
                    xml += "  <text font=\"" + std::string(kFont) + "\" size=\"" + Num(l.size) +
                   "\" fontsize=\"" + Num(l.size) + "\" color=\"" + color +
                   "\" align=\"" + l.align +
                   "\" action=\"get_var '" + l.variable + "'\"/>\n";
        } else {
            std::string text = TextElement(
                l.text, l.size, (l.title && !titleColor.empty() ? titleColor : color).c_str(),
                l.align);
            if (l.title) text.insert(text.size() - 2, " weight=\"bold\"");
            xml += "  " + text + "\n";
        }
        xml += "</textzone>\n";
    }
}

}  // namespace

std::string EscapeXml(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out += c; break;
        }
    }
    return out;
}

std::vector<SettingsSlot> SettingsSlots(const WordList& list, int selected) {
    std::vector<SettingsSlot> slots;
    int index = 0;
    for (const WordGroup& group : list) {
        while (slots.size() % kSlotColumns != 0) slots.push_back({});
        for (const std::string& word : group) {
            slots.push_back({index == selected ? SlotKind::Selected : SlotKind::Word,
                             index == selected ? "> " + word + " <" : word, index});
            ++index;
        }
    }
    while (slots.size() % kSlotColumns != 0) slots.push_back({});
    return slots;
}

std::vector<bool> SettingsGroupStarts(const WordList& list) {
    std::vector<bool> starts;
    for (size_t g = 0; g < list.size(); ++g) {
        const size_t rows = (list[g].size() + kSlotColumns - 1) / kSlotColumns;
        for (size_t r = 0; r < rows; ++r) starts.push_back(g > 0 && r == 0);
    }
    return starts;
}

int SettingsSlotCapacity(const WordList& list) {
    // Two spare rows before the grid must be rebuilt.
    return static_cast<int>(SettingsSlots(list, -1).size()) + 2 * kSlotColumns;
}

std::string RowSeparatorVarName(size_t row) {
    return "tagbuttons_sep_" + std::to_string(row);
}

std::string SlotKindVarName(size_t slot) {
    return "tagbuttons_slot_" + std::to_string(slot);
}

int FieldIndex(TagField field) {
    switch (field) {
        case TagField::Comment: return 0;
        case TagField::User1: return 1;
        case TagField::User2: return 2;
    }
    return 0;
}

std::string SlotLabelVarName(size_t slot) {
    return "tagbuttons_slotlabel_" + std::to_string(slot);
}

std::string StateVarName(size_t flatIndex) {
    return "tagbuttons_state_" + std::to_string(flatIndex);
}

int StateValue(WordState state) {
    switch (state) {
        case WordState::On: return 2;
        case WordState::Mixed: return 1;
        case WordState::Off: break;
    }
    return 0;
}

Skin BuildSkin(const WordList& list, const SkinOptions& options) {
    const Layout layout = MakeLayout(list, options);
    Skin skin;
    skin.width = kWindowWidth;
    skin.height = layout.height;
    RenderShapes(layout, MakeTheme(options), skin.xml, skin.image);
    return skin;
}

}  // namespace tagbuttons
