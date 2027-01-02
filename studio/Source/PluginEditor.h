// Eliya 377 editor. UI only: every control is bound to an automatable parameter.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace ui {
const juce::Colour ink { 0xff151515 }, cream { 0xffe9e4d9 }, gold { 0xffe0a646 }, dim { 0xff9a968d };
inline juce::Font font(float h, bool bold = false) { return juce::Font(juce::FontOptions(h, bold ? juce::Font::bold : juce::Font::plain)); }

// Right click = the host's own parameter menu (automation etc.), where the host offers it.
inline void hostMenu(juce::Component& c, juce::AudioProcessorValueTreeState& s, const juce::String& id) {
    auto* ed = c.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (ed == nullptr) return;
    if (auto* ctx = ed->getHostContext())
        if (auto menu = ctx->getContextMenuForParameter(s.getParameter(id))) {
            menu->showNativeMenu(ed->getLocalPoint(nullptr, juce::Desktop::getMousePosition()));
            return;
        }
    juce::PopupMenu m;
    m.addSectionHeader(s.getParameter(id)->getName(64));
    m.addItem(1, "FL Studio: move the control, then Tools > Last tweaked > Create automation clip", false);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&c));
}

struct Look : juce::LookAndFeel_V4 {
    juce::Image knob;
    Look() {
        setColour(juce::Slider::textBoxTextColourId, cream);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff222224));
        setColour(juce::ComboBox::textColourId, cream);
        setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff55524c));
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff222224));
        setColour(juce::TextButton::buttonColourId, juce::Colour(0xff222224));
        setColour(juce::TextButton::textColourOffId, cream);
    }
    juce::Label* createSliderTextBox(juce::Slider& s) override {
        auto* l = LookAndFeel_V4::createSliderTextBox(s);
        l->setFont(font(juce::jmax(14.0f, (float) s.getTextBoxHeight() * 0.84f)));
        l->setMinimumHorizontalScale(0.8f);
        return l;
    }
    juce::Font getPopupMenuFont() override { return font(17.0f); }
    // The knob art carries its own contact and drop shadow; only the index line turns.
    void cap(juce::Graphics& g, juce::Point<float> c, float r, float angle) const {
        const float size = 2.0f * r / 0.664f;
        g.drawImage(knob, juce::Rectangle<float>(size, size).withCentre(c));
        g.setColour(ink);
        g.drawLine({ c.getPointOnCircumference(r * 0.30f, angle), c.getPointOnCircumference(r * 0.72f, angle) }, juce::jmax(2.0f, r * 0.11f));
        g.setColour(juce::Colours::white.withAlpha(0.75f));
        g.drawLine({ c.getPointOnCircumference(r * 0.82f, angle), c.getPointOnCircumference(r * 0.98f, angle) }, juce::jmax(1.5f, r * 0.08f));
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override {
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat();
        const auto c = area.getCentre();
        float r = (float) s.getProperties().getWithDefault("r", 0.0f);
        if (r <= 0) {                                   // compact view: draw the scale too
            const float outer = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 2.0f;
            g.setColour(cream.withAlpha(0.8f));
            for (int i = 0; i <= 8; ++i) {
                const float t = a0 + (a1 - a0) * (float) i / 8.0f;
                g.drawLine({ c.getPointOnCircumference(outer * 0.86f, t), c.getPointOnCircumference(outer, t) }, juce::jmax(1.0f, outer * 0.04f));
            }
            r = outer * 0.74f;
        }
        cap(g, c, r, a0 + pos * (a1 - a0));
    }
};

class Knob : public juce::Slider {
public:
    Knob(juce::AudioProcessorValueTreeState& s, const juce::String& i) : state(s), id(i) {
        setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(s, i, *this);
        auto* q = s.getParameter(i);
        setDoubleClickReturnValue(true, q->convertFrom0to1(q->getDefaultValue()));
        const auto unit = q->getLabel();
        textFromValueFunction = [unit](double v) { return juce::String(v, std::abs(v) >= 100 ? 0 : unit == "x" ? 2 : 1) + " " + unit; };
        updateText();
        setTitle(q->getName(64));
        setTooltip(q->getName(64));
        setPaintingIsUnclipped(true);                   // shadows fall outside the bounds
    }
    void setTextHeight(int h) { textH = h; resized(); }
    void resized() override {
        setTextBoxStyle(juce::Slider::TextBoxBelow, false, getWidth(), textH > 0 ? textH : juce::jmax(16, getHeight() / 6));
        juce::Slider::resized();
    }
    void mouseDown(const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) hostMenu(*this, state, id); else juce::Slider::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu()) juce::Slider::mouseDrag(e); }
    juce::AudioProcessorValueTreeState& state;
    const juce::String id;
private:
    int textH = 0;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// Any parameter shown as a switch or a selector. Positions for the full view are in face pixels.
class Choice : public juce::Component, public juce::SettableTooltipClient {
public:
    enum Style { lamp, lever, selector, toggle3 };
    struct Art {
        juce::Point<float> knob;  float radius = 0;      // selector knob, or lever centre
        juce::Rectangle<float> list;                     // selector rows
        juce::Point<float> first, second;                // lever labels (top, bottom)
        int upValue = 1;                                 // lever position that points up
        bool silver = false;
        juce::String inside;                             // text on a lamp button
    };
    Choice(juce::AudioProcessorValueTreeState& s, const juce::String& i, Style st, juce::StringArray names = {})
        : state(s), id(i), style(st), items(names.isEmpty() ? s.getParameter(i)->getAllValueStrings() : names),
          att(*s.getParameter(i), [this](float v) { value = juce::roundToInt(v); repaint(); }, nullptr) {
        setTitle(s.getParameter(i)->getName(64));
        setTooltip(getTitle());
        att.sendInitialUpdate();
    }
    Art art;
    juce::Rectangle<int> fullBounds() const {
        juce::Rectangle<float> r;
        if (style == lamp) r = juce::Rectangle<float>(124, 124).withCentre(art.knob);
        else if (style == lever)
            r = juce::Rectangle<float>(52, 120).withCentre(art.knob)
                    .getUnion(juce::Rectangle<float>(100, 30).withCentre(art.first))
                    .getUnion(juce::Rectangle<float>(100, 30).withCentre(art.second));
        else if (style == toggle3) r = { art.knob.x - 46.0f, art.knob.y - 53.0f, 240.0f, 106.0f };
        else r = juce::Rectangle<float>(art.radius * 2.6f, art.radius * 2.6f).withCentre(art.knob).getUnion(art.list);
        return r.getSmallestIntegerContainer();
    }
    void setCompact(bool c) { compact = c; repaint(); }
    int index() const { return value; }
    void choose(int v) { att.setValueAsCompleteGesture((float) juce::jlimit(0, count() - 1, v)); }
    void click() { choose(style == selector || style == toggle3 ? (value + 1) % count() : 1 - value); }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) { hostMenu(*this, state, id); return; }
        if (style == toggle3) {                          // a label picks it; the lever steps through
            const auto q = e.position + getPosition().toFloat();
            if (!compact && q.x > art.knob.x + 50) choose((int) ((q.y - (art.knob.y - 51.0f)) / 34.0f));
            else click();
            return;
        }
        if (style != selector) { choose(1 - value); return; }
        if (compact) {
            juce::PopupMenu m;
            for (int i = 0; i < count(); ++i) m.addItem(i + 1, items[i], true, i == value);
            juce::Component::SafePointer<Choice> safe(this);
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                            [safe](int r) { if (safe != nullptr && r > 0) safe->choose(r - 1); });
            return;
        }
        const auto p = e.position + getPosition().toFloat();
        if (art.list.contains(p)) choose((int) ((p.y - art.list.getY()) / (art.list.getHeight() / (float) count())));
        else click();
    }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w) override {
        if (style == selector && w.deltaY != 0) choose(value + (w.deltaY > 0 ? -1 : 1));
    }
    void paint(juce::Graphics& g) override { if (compact) paintCompact(g); else paintFull(g); }

private:
    static void lampBody(juce::Graphics& g, juce::Rectangle<float> sq, bool on) {
        const float side = sq.getWidth();
        g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillRoundedRectangle(sq.translated(4, 8), 9.0f);
        if (on) { g.setColour(gold.withAlpha(0.30f)); g.fillRoundedRectangle(sq.expanded(side * 0.13f), side * 0.18f); }
        g.setGradientFill({ juce::Colour(0xff47474a), sq.getX(), sq.getY(), juce::Colour(0xff0b0b0c), sq.getRight(), sq.getBottom(), false });
        g.fillRoundedRectangle(sq, 8.0f);
        const auto lens = sq.reduced(side * 0.13f);
        g.setGradientFill({ on ? juce::Colour(0xfffff6d8) : juce::Colour(0xffc9c6be), lens.getCentreX(), lens.getCentreY(),
                            on ? juce::Colour(0xffe89a28) : juce::Colour(0xff77746d), lens.getX(), lens.getY(), true });
        g.fillRoundedRectangle(lens, 6.0f);
        g.setColour(juce::Colours::black.withAlpha(0.5f)); g.drawRoundedRectangle(lens, 6.0f, 2.0f);
    }
    static void stick(juce::Graphics& g, juce::Point<float> c, float h, bool up) {
        const juce::Rectangle<float> slot = juce::Rectangle<float>(h * 0.42f, h).withCentre(c);
        g.setGradientFill({ juce::Colour(0xfff4f3ee), slot.getX(), slot.getY(), juce::Colour(0xff77746d), slot.getRight(), slot.getBottom(), false });
        g.fillRoundedRectangle(slot.expanded(5), slot.getWidth() * 0.6f);
        g.setColour(juce::Colour(0xff121213)); g.fillRoundedRectangle(slot, slot.getWidth() * 0.5f);
        const auto tip = c.translated(0, up ? -h * 0.42f : h * 0.42f);
        g.setColour(juce::Colours::black.withAlpha(0.35f)); g.drawLine({ c.translated(6, 9), tip.translated(8, 12) }, h * 0.23f);
        g.setGradientFill({ juce::Colour(0xfff6f5f1), c.x - h * 0.12f, c.y, juce::Colour(0xff6d6a63), c.x + h * 0.14f, c.y, false });
        g.drawLine({ c, tip }, h * 0.22f);
        g.fillEllipse(juce::Rectangle<float>(h * 0.28f, h * 0.28f).withCentre(tip));
    }
    static void toggle(juce::Graphics& g, juce::Point<float> c, float h, int at) {   // three-way metal toggle
        const juce::Rectangle<float> slot = juce::Rectangle<float>(h * 0.34f, h).withCentre(c);
        g.setGradientFill({ juce::Colour(0xfff4f3ee), slot.getX(), slot.getY(), juce::Colour(0xff77746d), slot.getRight(), slot.getBottom(), false });
        g.fillRoundedRectangle(slot.expanded(4), slot.getWidth() * 0.6f);
        g.setColour(juce::Colour(0xff121213)); g.fillRoundedRectangle(slot, slot.getWidth() * 0.5f);
        const auto tip = c.translated(0, h * 0.40f * (float) (at - 1));
        g.setColour(juce::Colours::black.withAlpha(0.35f)); g.fillEllipse(juce::Rectangle<float>(h * 0.34f, h * 0.34f).withCentre(tip.translated(5, 7)));
        g.setGradientFill({ juce::Colour(0xfff6f5f1), tip.x - h * 0.15f, tip.y - h * 0.15f, juce::Colour(0xff6d6a63), tip.x + h * 0.15f, tip.y + h * 0.15f, false });
        g.fillEllipse(juce::Rectangle<float>(h * 0.34f, h * 0.34f).withCentre(tip));
    }
    // The reference picture: a metal bat toggle on a hex nut, then a three-position slot with lamps.
    void bigToggle(juce::Graphics& g, juce::Point<float> c, int at) {
        g.setColour(juce::Colours::black.withAlpha(0.4f)); g.fillEllipse(juce::Rectangle<float>(82, 82).withCentre(c.translated(4, 8)));
        g.setGradientFill({ juce::Colour(0xffe9e7e0), c.x - 30, c.y - 30, juce::Colour(0xff4d4a45), c.x + 32, c.y + 32, false });
        g.fillEllipse(juce::Rectangle<float>(80, 80).withCentre(c));
        juce::Path nut;
        nut.addPolygon(c, 6, 32.0f, 0.26f);
        g.setGradientFill({ juce::Colour(0xff8f8c85), c.x - 24, c.y - 24, juce::Colour(0xffd9d6ce), c.x + 24, c.y + 24, false });
        g.fillPath(nut);
        g.setColour(juce::Colour(0xff1a1a1b)); g.fillEllipse(juce::Rectangle<float>(34, 34).withCentre(c));
        const auto tip = c.translated(0, 34.0f * (float) (at - 1));
        g.setColour(juce::Colours::black.withAlpha(0.35f)); g.drawLine({ c.translated(6, 9), tip.translated(8, 12) }, 20.0f);
        g.setGradientFill({ juce::Colour(0xfff6f5f1), c.x - 10, c.y, juce::Colour(0xff6d6a63), c.x + 12, c.y, false });
        g.drawLine({ c, tip }, 19.0f);
        g.fillEllipse(juce::Rectangle<float>(27, 27).withCentre(tip));
        const juce::Rectangle<float> slot(c.x + 62, c.y - 34, 18, 68);
        g.setColour(juce::Colour(0xff0f0f10)); g.fillRoundedRectangle(slot, 9);
        g.setColour(juce::Colour(0xff77746d)); g.drawRoundedRectangle(slot, 9, 1.5f);
        g.setColour(juce::Colour(0xffd6d3cb)); g.fillEllipse(juce::Rectangle<float>(16, 16).withCentre({ slot.getCentreX(), c.y + 25.0f * (float) (at - 1) }));
        for (int i = 0; i < count(); ++i) {
            const float y = c.y + 34.0f * (float) (i - 1);
            if (i == value) { g.setColour(gold.withAlpha(0.35f)); g.fillEllipse(juce::Rectangle<float>(20, 20).withCentre({ c.x + 94, y })); }
            g.setColour(i == value ? gold : juce::Colour(0xff55524c));
            g.fillEllipse(juce::Rectangle<float>(10, 10).withCentre({ c.x + 94, y }));
            g.setColour(i == value ? cream : cream.withAlpha(0.7f)); g.setFont(font(23.0f, i == value));
            g.drawText(items[i], juce::Rectangle<float>(c.x + 108, y - 15, 92, 30), juce::Justification::centredLeft);
        }
    }
    void paintFull(juce::Graphics& g) {
        const auto o = getPosition().toFloat();
        const auto& look = static_cast<Look&>(getLookAndFeel());
        const auto c = art.knob - o;
        if (style == lamp) {
            lampBody(g, juce::Rectangle<float>(96, 96).withCentre(c), value > 0);
            if (art.inside.isNotEmpty()) {
                g.setColour(ink); g.setFont(font(21.0f, true));
                g.drawText(value > 0 ? art.inside : juce::String("OFF"), juce::Rectangle<float>(92, 30).withCentre(c), juce::Justification::centred);
            }
            return;
        }
        if (style == toggle3) { bigToggle(g, c, value); return; }
        if (style == lever) {
            stick(g, c, art.silver ? 92.0f : art.knob.x > 2300 ? 44.0f : 56.0f, value == art.upValue);
            for (int v = 0; v < 2; ++v) {
                const auto at = (v == art.upValue ? art.first : art.second) - o;
                g.setColour(art.silver ? ink : cream); g.setFont(font(23.0f, v == value));
                g.drawText(items[v], juce::Rectangle<float>(100, 28).withCentre(at), juce::Justification::centred);
            }
            return;
        }
        look.cap(g, c, art.radius, juce::MathConstants<float>::pi * (0.12f + 0.62f * (float) value / (float) juce::jmax(1, count() - 1)));
        const auto list = art.list - o;
        const float row = list.getHeight() / (float) count();
        for (int i = 0; i < count(); ++i) {
            const auto line = list.withY(list.getY() + row * (float) i).withHeight(row);
            if (i == value) { g.setColour(gold.withAlpha(art.silver ? 0.55f : 0.30f)); g.fillRoundedRectangle(line.reduced(1.0f, 0.5f), 4.0f); }
            g.setColour(art.silver ? ink : i == value ? juce::Colour(0xffffd995) : cream.withAlpha(0.85f));
            g.setFont(font(juce::jmin(24.0f, row * 0.86f), i == value));
            g.drawFittedText(items[i], line.reduced(8, 0).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        }
    }
    void paintCompact(juce::Graphics& g) {
        const auto b = getLocalBounds().toFloat();
        const float h = b.getHeight(), w = b.getWidth();
        if (style == lamp) {
            const float side = juce::jmin(w, h) * 0.60f;
            lampBody(g, juce::Rectangle<float>(side, side).withCentre(b.getCentre().translated(0, -h * 0.1f)), value > 0);
            plate(g, items[value], b.withTrimmedTop(h * 0.76f));
        } else if (style == toggle3) {
            toggle(g, b.getCentre().translated(0, -h * 0.12f), h * 0.42f, value);
            plate(g, items[value], b.withTrimmedTop(h * 0.76f));
        } else if (style == lever) {
            stick(g, b.getCentre().translated(0, -h * 0.12f), h * 0.42f, value == art.upValue);
            plate(g, items[value], b.withTrimmedTop(h * 0.76f));
        } else {
            auto r = b.withSizeKeepingCentre(w - 6, juce::jmin(h * 0.46f, 60.0f));
            g.setColour(juce::Colour(0xff111112)); g.fillRoundedRectangle(r, 7.0f);
            g.setColour(gold.withAlpha(0.8f)); g.drawRoundedRectangle(r, 7.0f, 1.5f);
            g.setColour(cream); g.setFont(font(juce::jmin(25.0f, r.getHeight() * 0.5f), true));
            g.drawFittedText(items[value], r.reduced(8, 2).toNearestInt(), juce::Justification::centred, 2, 0.75f);
        }
    }
    static void plate(juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r) {
        r = r.withSizeKeepingCentre(r.getWidth() * 0.92f, juce::jmin(r.getHeight(), 32.0f));
        g.setColour(juce::Colour(0xcc111112)); g.fillRoundedRectangle(r, 5.0f);
        g.setColour(cream); g.setFont(font(r.getHeight() * 0.7f, true));
        g.drawFittedText(t, r.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
    int count() const { return items.size(); }
    juce::AudioProcessorValueTreeState& state;
    const juce::String id;
    const Style style;
    const juce::StringArray items;
    int value = 0;
    bool compact = false;
    juce::ParameterAttachment att;
};

// Drag to drive varispeed: around a reel, or sideways on the scratch strip.
class Scratch : public juce::Component, private juce::Timer {
public:
    Scratch(EliyaProcessor& p, bool isReel) : proc(p), reel(isReel) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    ~Scratch() override { release(); }
    bool hitTest(int x, int y) override {
        if (!reel) return true;
        return on() && getLocalBounds().toFloat().getCentre().getDistanceFrom({ (float) x, (float) y }) < (float) getWidth() / 2;
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) { hostMenu(*this, proc.state, "varispeedRatio"); return; }
        if (!on()) { auto* q = proc.state.getParameter("reelTouch"); q->beginChangeGesture(); q->setValueNotifyingHost(1.0f); q->endChangeGesture(); }
        held = true; moved = 0; speed = 0; last = position(e);
        ratio()->beginChangeGesture(); set(0.0f); startTimerHz(60);
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (!held) return;
        const float a = position(e);
        moved += reel ? std::remainder(a - last, juce::MathConstants<float>::twoPi) : a - last;
        last = a;
    }
    void mouseUp(const juce::MouseEvent&) override { release(); }
    void paint(juce::Graphics& g) override {
        if (reel) {
            if (!on()) return;
            const auto r = getLocalBounds().toFloat().withSizeKeepingCentre((float) getWidth() * 0.62f, 44.0f);
            g.setColour(juce::Colour(held ? 0x99111112 : 0xcc111112)); g.fillRoundedRectangle(r, 8.0f);
            g.setColour(cream); g.setFont(font(23.0f, true));
            g.drawText("DRAG TO SCRATCH", r, juce::Justification::centred);
            return;
        }
        const auto r = getLocalBounds().toFloat().withSizeKeepingCentre((float) getWidth() - 8, juce::jmin((float) getHeight() * 0.5f, 54.0f));
        g.setColour(juce::Colour(0xff0d0d0e)); g.fillRoundedRectangle(r, r.getHeight() * 0.3f);
        g.setColour(gold.withAlpha(held ? 0.8f : 0.25f)); g.fillRoundedRectangle(r.withSizeKeepingCentre(r.getWidth() * 0.5f, r.getHeight() * 0.35f), 5.0f);
        g.setColour(cream); g.setFont(font(20.0f, true));
        g.drawText("< DRAG >", r, juce::Justification::centred);
    }
private:
    bool on() const;
    juce::RangedAudioParameter* ratio() const;
    float position(const juce::MouseEvent& e) const {
        if (!reel) return e.position.x / (float) juce::jmax(1, getWidth()) * 10.0f;
        const auto d = e.position - getLocalBounds().toFloat().getCentre();
        return std::atan2(d.x, -d.y);
    }
    void set(float v) { ratio()->setValueNotifyingHost(ratio()->convertTo0to1(juce::jlimit(0.0f, 1.0f, v))); }
    void timerCallback() override {                      // mouse events are uneven: smooth the hand speed
        speed += 0.18f * (moved * 60.0f / 3.3f - speed); moved = 0;
        set(speed);
    }
    void release() { if (!held) return; held = false; stopTimer(); set(1.0f); ratio()->endChangeGesture(); repaint(); }
    EliyaProcessor& proc;
    const bool reel;
    bool held = false;
    float last = 0, moved = 0, speed = 0;
};
} // namespace ui

class EliyaEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit EliyaEditor(EliyaProcessor&);
    ~EliyaEditor() override;
    void resized() override;
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff101011)); }
    void setCompactView(bool);
    void setScaleChoice(int);          // 1 = 75 %, 2 = 90 %, 3 = 100 %, 4 = fit to screen

private:
    struct Face : juce::Component {
        explicit Face(EliyaEditor& e) : editor(e) {}
        void paint(juce::Graphics& g) override { editor.paintFace(g); }
        EliyaEditor& editor;
    };
    struct Cell { juce::Component* comp; juce::String id, name; juce::Rectangle<int> full, compact; int group; };

    void timerCallback() override;
    void layout();
    void paintFace(juce::Graphics&);
    void paintFull(juce::Graphics&);
    void paintCompact(juce::Graphics&);
    void paintMeter(juce::Graphics&, juce::Rectangle<float>, float db, const juce::String&);
    void paintEqGraph(juce::Graphics&, juce::Rectangle<float>);
    void paintHighlights(juce::Graphics&);
    void paintStatus(juce::Graphics&, juce::Rectangle<int>);
    void stepPreset(int);
    void switchAB();
    void setPlain(const char* id, float plain);
    void setNormal(const char* id, float v);
    float param(const char* id) const { return proc.state.getRawParameterValue(id)->load(); }

    EliyaProcessor& proc;
    ui::Look look;
    Face face { *this };
    juce::Image plate, reelL, reelR;
    juce::OwnedArray<juce::Component> owned;
    std::vector<Cell> cells;
    ui::Scratch reelPadL, reelPadR, strip;
    juce::TextButton prev { "<" }, next { ">" }, ab { "A/B" }, view { "COMPACT" }, resetCounter { "0" };
    juce::ComboBox scale;
    juce::TooltipWindow tips { this, 600 };
    bool compact = false;
    float angleL = 0, angleR = 0, needleL = -60, needleR = -60;
    juce::String lastLook;
    bool glowing = false;
    double counter = 377;
};
