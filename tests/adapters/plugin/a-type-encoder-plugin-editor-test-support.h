// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// a-type-encoder-plugin-editor-test-support.h: shared helpers of the A-type panel's editor tests
// (a-type-encoder-plugin-editor-test.cpp, a-type-encoder-plugin-editor-interaction-test.cpp): open
// the editor as a host does, find a control by its parameter, deliver mouse events, read a
// parameter's plain value, count a processor's gestures and program changes.

#include "a-type-encoder-plugin-test-support.h"

#include ACFX_EDITOR_HEADER
#include "a-type-encoder/bound-control.h"

#include <map>
#include <memory>
#include <stdexcept>
#include <vector>

namespace plugin_test {

using acfx::plugin::ATypeEncoderEditor;

inline constexpr double kTick = 1.0 / 30.0;

inline std::unique_ptr<ATypeEncoderEditor> openEditor(PluginProcessor& proc) {
    std::unique_ptr<juce::AudioProcessorEditor> base(proc.createEditor());
    auto* raw = dynamic_cast<ATypeEncoderEditor*>(base.get());
    REQUIRE(raw != nullptr);
    base.release();
    return std::unique_ptr<ATypeEncoderEditor>(raw);
}

inline void collectBound(juce::Component& c, std::vector<acfx::plugin::BoundControl*>& out) {
    if (auto* b = dynamic_cast<acfx::plugin::BoundControl*>(&c)) out.push_back(b);
    for (auto* child : c.getChildren()) collectBound(*child, out);
}

template <typename T>
T& boundNamed(juce::Component& root, const char* parameterId) {
    std::vector<acfx::plugin::BoundControl*> all;
    collectBound(root, all);
    for (auto* b : all) {
        if (b->parameterId() != juce::String(parameterId)) continue;
        if (auto* t = dynamic_cast<T*>(b)) return *t;
    }
    FAIL("no control bound to " << parameterId);
    throw std::logic_error("unreachable");
}

// A mouse event on a component at `at` (its local coordinates), as a host's window would deliver it.
inline juce::MouseEvent mouseEventAt(juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods) {
    const juce::Time now = juce::Time::getCurrentTime();
    return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, mods,
                            juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                            juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                            juce::MouseInputSource::defaultTiltY, &c, &c, now, at, now, 1, false);
}

// A mouse click on a component (down, then up, inside it).
inline void click(juce::Component& c) {
    const juce::Point<float> at = c.getLocalBounds().getCentre().toFloat();
    const juce::MouseEvent e = mouseEventAt(c, at, juce::ModifierKeys::leftButtonModifier);
    c.mouseDown(e);
    c.mouseUp(e.withNewPosition(at));
}

inline float plainOf(PluginProcessor& proc, const char* name) {
    auto& p = parameterNamed(proc, name);
    if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(&p)) return r->getText(p.getValue(), 0).getFloatValue();
    FAIL("not a ranged parameter: " << name);
    return 0.0f;
}

// Counts the gestures a processor reports to its host, per parameter index, and its program changes.
class HostListener final : public juce::AudioProcessorListener {
public:
    explicit HostListener(juce::AudioProcessor& proc) : proc_(proc) { proc_.addListener(this); }
    ~HostListener() override { proc_.removeListener(this); }
    HostListener(const HostListener&) = delete;
    HostListener& operator=(const HostListener&) = delete;

    void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& details) override {
        if (details.programChanged) ++programChanges;
    }
    void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int index) override { ++begins[index]; }
    void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int index) override { ++ends[index]; }

    int beginsOf(juce::AudioProcessorParameter& p) const { return countOf(begins, p); }
    int endsOf(juce::AudioProcessorParameter& p) const { return countOf(ends, p); }

    std::map<int, int> begins, ends;
    int programChanges = 0;

private:
    static int countOf(const std::map<int, int>& m, juce::AudioProcessorParameter& p) {
        const auto at = m.find(p.getParameterIndex());
        return at == m.end() ? 0 : at->second;
    }
    juce::AudioProcessor& proc_;
};

}  // namespace plugin_test
