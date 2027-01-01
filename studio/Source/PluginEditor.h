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
    Look() {
        setColour(juce::Slider::textBoxTextColourId, cream);
        setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff222224));
        setColour(juce::ComboBox::textColourId, cream);
        setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff222224));
        setColour(juce::TextButton::buttonColourId, juce::Colour(0xff222224));
        setColour(juce::TextButton::textColourOffId, cream);
    }
    juce::Label* createSliderTextBox(juce::Slider& s) override {
        auto* l = LookAndFeel_V4::createSliderTextBox(s);
        l->setFont(font(juce::jmax(14.0f, (float) s.getTextBoxHeight() * 0.88f)));
        l->setMinimumHorizontalScale(0.8f);
        return l;
    }
    juce::Font getPopupMenuFont() override { return font(17.0f); }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override {
        const auto area = juce::Rectangle<int>(x, y, w, h).toFloat();
        const auto c = area.getCentre();
        const float r = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f - 2.0f;
        g.setColour(cream.withAlpha(0.8f));
        for (int i = 0; i <= 8; ++i) {
            const float t = a0 + (a1 - a0) * (float) i / 8.0f;
            g.drawLine({ c.getPointOnCircumference(r * 0.86f, t), c.getPointOnCircumference(r, t) }, juce::jmax(1.0f, r * 0.04f));
        }
        cap(g, c, r * 0.76f, a0 + pos * (a1 - a0));
    }
    static void cap(juce::Graphics& g, juce::Point<float> c, float r, float angle) {
        auto disc = [&](float rr, float dx, float dy) { return juce::Rectangle<float>(2 * rr, 2 * rr).withCentre(c.translated(dx, dy)); };
        g.setColour(juce::Colours::black.withAlpha(0.4f)); g.fillEllipse(disc(r, r * 0.06f, r * 0.14f));
        g.setGradientFill({ juce::Colour(0xff55555a), c.x - r, c.y - r, juce::Colour(0xff0c0c0d), c.x + r, c.y + r, false });
        g.fillEllipse(disc(r, 0, 0));
        g.setGradientFill({ juce::Colour(0xfffaf9f5), c.x - r * 0.6f, c.y - r * 0.7f, juce::Colour(0xff77746d), c.x + r * 0.6f, c.y + r * 0.7f, false });
        g.fillEllipse(disc(r * 0.72f, 0, 0));
        g.setColour(ink);
        g.drawLine({ c.getPointOnCircumference(r * 0.28f, angle), c.getPointOnCircumference(r * 0.97f, angle) }, juce::jmax(2.0f, r * 0.11f));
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
        textFromValueFunction = [unit](double v) { return juce::String(v, std::abs(v) >= 100 ? 0 : 1) + " " + unit; };
        updateText();
        setTitle(q->getName(64));
    }
    void resized() override {
        setTextBoxStyle(juce::Slider::TextBoxBelow, false, getWidth(), juce::jmax(16, getHeight() / 6));
        juce::Slider::resized();
    }
    void mouseDown(const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) hostMenu(*this, state, id); else juce::Slider::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu()) juce::Slider::mouseDrag(e); }
    juce::AudioProcessorValueTreeState& state;
    const juce::String id;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

// Any parameter shown as a switch or a selector.
class Choice : public juce::Component, public juce::SettableTooltipClient {
public:
    enum Style { lamp, lever, selector };
    Choice(juce::AudioProcessorValueTreeState& s, const juce::String& i, Style st, juce::StringArray names = {})
        : state(s), id(i), style(st), items(names.isEmpty() ? s.getParameter(i)->getAllValueStrings() : names),
          att(*s.getParameter(i), [this](float v) { value = juce::roundToInt(v); repaint(); }, nullptr) {
        setTitle(s.getParameter(i)->getName(64));
        setTooltip(getTitle());
        att.sendInitialUpdate();
    }
    void setCompact(bool c) { compact = c; repaint(); }
    int index() const { return value; }
    void choose(int v) { att.setValueAsCompleteGesture((float) juce::jlimit(0, count() - 1, v)); }
    void click() {                                   // what a plain click on the control does
        if (style == selector && (compact || count() > 2)) choose((value + 1) % count());
        else choose(1 - value);
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu()) { hostMenu(*this, state, id); return; }
        if (style != selector) { choose(1 - value); return; }
        if (compact) {
            juce::PopupMenu m;
            for (int i = 0; i < count(); ++i) m.addItem(i + 1, items[i], true, i == value);
            juce::Component::SafePointer<Choice> safe(this);
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
                            [safe](int r) { if (safe != nullptr && r > 0) safe->choose(r - 1); });
        } else if (e.position.x > (float) getWidth() * split)
            choose((int) (e.position.y / ((float) getHeight() / (float) count())));
        else click();
    }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w) override {
        if (style == selector && w.deltaY != 0) choose(value + (w.deltaY > 0 ? -1 : 1));
    }
    void paint(juce::Graphics& g) override {
        const auto b = getLocalBounds().toFloat();
        const float h = b.getHeight(), w = b.getWidth();
        if (style == lamp) {
            const float side = juce::jmin(w, h) * 0.62f;
            auto sq = juce::Rectangle<float>(side, side).withCentre(b.getCentre().translated(0, -h * 0.08f));
            if (value > 0) { g.setColour(gold.withAlpha(0.28f)); g.fillRoundedRectangle(sq.expanded(side * 0.2f), side * 0.2f); }
            g.setColour(juce::Colour(0xff111112)); g.fillRoundedRectangle(sq.expanded(side * 0.07f), 6.0f);
            g.setGradientFill({ value > 0 ? juce::Colour(0xfffff0c4) : juce::Colour(0xffd6d3cc), sq.getX(), sq.getY(),
                                value > 0 ? juce::Colour(0xffe8961f) : juce::Colour(0xff77746d), sq.getRight(), sq.getBottom(), false });
            g.fillRoundedRectangle(sq.reduced(side * 0.07f), 5.0f);
            plate(g, items[value], b.withTrimmedTop(h * 0.76f));
        } else if (style == lever) {
            const auto c = b.getCentre().translated(0, -h * 0.1f);
            const float r = juce::jmin(w, h) * 0.24f;
            juce::Path hex; hex.addPolygon(c, 6, r, 0.0f);
            g.setGradientFill({ juce::Colour(0xffe2ded6), c.x - r, c.y - r, juce::Colour(0xff55524c), c.x + r, c.y + r, false });
            g.fillPath(hex);
            g.setColour(juce::Colour(0xff2c2a27)); g.fillEllipse(juce::Rectangle<float>(r, r).withCentre(c));
            const auto tip = c.translated(0, value > 0 ? -r * 1.15f : r * 1.15f);
            g.setColour(juce::Colour(0xff8a877f)); g.drawLine({ c, tip }, r * 0.45f);
            g.setColour(juce::Colour(0xfff1eee7)); g.fillEllipse(juce::Rectangle<float>(r * 0.9f, r * 0.9f).withCentre(tip));
            if (value > 0) { g.setColour(gold); g.fillEllipse(juce::Rectangle<float>(r * 0.4f, r * 0.4f).withCentre(c.translated(r * 1.7f, -r))); }
            plate(g, items[value], b.withTrimmedTop(h * 0.76f));
        } else if (compact) {
            auto r = b.withSizeKeepingCentre(w - 6, juce::jmin(h * 0.46f, 60.0f));
            g.setColour(juce::Colour(0xff111112)); g.fillRoundedRectangle(r, 7.0f);
            g.setColour(gold.withAlpha(0.8f)); g.drawRoundedRectangle(r, 7.0f, 1.5f);
            g.setColour(cream); g.setFont(font(juce::jmin(25.0f, r.getHeight() * 0.5f), true));
            g.drawFittedText(items[value], r.reduced(8, 2).toNearestInt(), juce::Justification::centred, 2);
        } else {
            const float row = h / (float) count(), left = w * split;
            const float r = juce::jmin(left * 0.42f, h * 0.34f);
            Look::cap(g, { left * 0.5f, h * 0.5f }, r, juce::MathConstants<float>::pi * (0.15f + 0.7f * (float) value / (float) juce::jmax(1, count() - 1)));
            for (int i = 0; i < count(); ++i) {
                const juce::Rectangle<float> line(left, row * (float) i, w - left, juce::jmin(row, 40.0f));
                const auto at = line.withY(row * (float) i + (row - line.getHeight()) * 0.5f);
                if (i == value) { g.setColour(gold.withAlpha(0.25f)); g.fillRoundedRectangle(at.reduced(1), 4.0f); }
                g.setColour(i == value ? juce::Colour(0xffffd27d) : dim);
                g.setFont(font(juce::jmin(23.0f, row * 0.78f), i == value));
                g.drawFittedText(items[i], at.reduced(6, 0).toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
            }
        }
    }
private:
    static void plate(juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r) {
        r = r.withSizeKeepingCentre(r.getWidth() * 0.92f, juce::jmin(r.getHeight(), 32.0f));
        g.setColour(juce::Colour(0xcc111112)); g.fillRoundedRectangle(r, 5.0f);
        g.setColour(cream); g.setFont(font(r.getHeight() * 0.7f, true));
        g.drawFittedText(t, r.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    }
    int count() const { return items.size(); }
    static constexpr float split = 0.40f;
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
        held = true; moved = 0; last = position(e);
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
    void set(float v) { ratio()->setValueNotifyingHost(ratio()->convertTo0to1(juce::jlimit(-1.0f, 2.0f, v))); }
    void timerCallback() override { set(moved * 60.0f / 3.3f); moved = 0; }
    void release() { if (!held) return; held = false; stopTimer(); set(1.0f); ratio()->endChangeGesture(); repaint(); }
    EliyaProcessor& proc;
    const bool reel;
    bool held = false;
    float last = 0, moved = 0;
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
    struct Cell { juce::Component* comp; juce::String name; juce::Rectangle<int> full, compact; int group; };

    void timerCallback() override;
    void layout();
    void paintFace(juce::Graphics&);
    void paintFull(juce::Graphics&);
    void paintCompact(juce::Graphics&);
    void paintMeter(juce::Graphics&, juce::Rectangle<float>, float db, const juce::String&);
    void paintEqGraph(juce::Graphics&, juce::Rectangle<float>);
    void paintStatus(juce::Graphics&, juce::Rectangle<int>);
    void stepPreset(int);
    void switchAB();
    void setPlain(const char* id, float plain);
    void setNormal(const char* id, float v);
    float param(const char* id) const { return proc.state.getRawParameterValue(id)->load(); }

    EliyaProcessor& proc;
    ui::Look look;
    Face face { *this };
    juce::Image wood, reelL, reelR, brushed;
    juce::OwnedArray<juce::Component> owned;
    std::vector<Cell> cells;
    std::vector<std::pair<juce::String, juce::Component*>> byId;
    ui::Scratch reelPadL, reelPadR, strip;
    juce::TextButton prev { "<" }, next { ">" }, ab { "A/B" }, view { "COMPACT" }, resetCounter { "0" };
    juce::ComboBox scale;
    juce::TooltipWindow tips { this, 600 };
    bool compact = false;
    float angleL = 0, angleR = 0;
    double counter = 377;
};
