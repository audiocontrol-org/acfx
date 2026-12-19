#include "a-type-encoder-editor.h"

#include "../plugin-processor.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace acfx::plugin {

namespace {

constexpr int kTimerHz = 30;
constexpr double kMaxTickSeconds = 0.25;  // a stalled message thread does not fling the ballistics
const juce::Identifier kGainLinkProperty{"gainLink"};
const juce::Identifier kAdvancedProperty{"advancedOpen"};
const juce::Identifier kScaleProperty{"scale"};

bool asBool(const juce::var& v) { return v.isVoid() ? false : static_cast<bool>(v); }
double asScale(const juce::var& v) {
    const double s = v.isVoid() ? 1.0 : static_cast<double>(v);
    return std::isfinite(s) ? juce::jlimit(ATypeEncoderEditor::kMinScale, ATypeEncoderEditor::kMaxScale, s) : 1.0;
}

// §13 focus order: every focusable control under the root whose subtree is visible and enabled,
// sorted by its explicit focus order, or its nearest ancestor's (a knob's order is set on the knob,
// its slider takes the focus). Stable; a control with no order at all comes last.
class OrderedFocusTraverser final : public juce::ComponentTraverser {
public:
    explicit OrderedFocusTraverser(juce::Component& root) : root_(root) {}

    juce::Component* getDefaultComponent(juce::Component* parent) override {
        const auto all = getAllComponents(parent);
        return all.empty() ? nullptr : all.front();
    }
    juce::Component* getNextComponent(juce::Component* current) override { return step(current, 1); }
    juce::Component* getPreviousComponent(juce::Component* current) override { return step(current, -1); }

    std::vector<juce::Component*> getAllComponents(juce::Component* parent) override {
        std::vector<juce::Component*> out;
        collect(parent != nullptr ? *parent : root_, out);
        std::stable_sort(out.begin(), out.end(), [this](const juce::Component* a, const juce::Component* b) {
            const int oa = orderOf(*a), ob = orderOf(*b);
            if (oa <= 0 || ob <= 0) return oa > 0 && ob <= 0;
            return oa < ob;
        });
        return out;
    }

private:
    int orderOf(const juce::Component& c) const {
        for (const juce::Component* p = &c; p != nullptr && p != &root_; p = p->getParentComponent())
            if (p->getExplicitFocusOrder() > 0) return p->getExplicitFocusOrder();
        return 0;
    }

    static void collect(juce::Component& c, std::vector<juce::Component*>& out) {
        for (auto* child : c.getChildren()) {
            if (!child->isVisible() || !child->isEnabled()) continue;
            if (child->getWantsKeyboardFocus()) out.push_back(child);
            collect(*child, out);
        }
    }

    juce::Component* step(juce::Component* current, int direction) {
        const auto all = getAllComponents(&root_);
        const auto at = std::find(all.begin(), all.end(), current);
        if (at == all.end()) return all.empty() ? nullptr : (direction > 0 ? all.front() : all.back());
        const auto index = static_cast<long>(at - all.begin()) + direction;
        if (index < 0 || index >= static_cast<long>(all.size())) return nullptr;
        return all[static_cast<std::size_t>(index)];
    }

    juce::Component& root_;
};

}  // namespace

std::unique_ptr<juce::ComponentTraverser> PanelContent::createKeyboardFocusTraverser() {
    return std::make_unique<OrderedFocusTraverser>(*this);
}

// §2: the panel fill, a vertical gradient over the whole window (the drawer paints its own recess).
void PanelContent::paint(juce::Graphics& g) {
    g.setGradientFill(juce::ColourGradient(panel::kPanelTop, 0.0f, 0.0f, panel::kPanelBot, 0.0f,
                                           static_cast<float>(getHeight()), false));
    g.fillAll();
}

ATypeEncoderEditor::ATypeEncoderEditor(PluginProcessor& owner)
    : juce::AudioProcessorEditor(owner),
      processor_(owner),
      parameters_(owner),
      face_(lookAndFeel_, owner, parameters_),
      advanced_(lookAndFeel_, parameters_, owner.getMainBusNumInputChannels() == 1),
      footer_(lookAndFeel_),
      tooltips_(this, 700) {
    setLookAndFeel(&lookAndFeel_);
    setTitle("acfx a-type encoder");

    content_.setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    content_.addAndMakeVisible(face_);
    content_.addChildComponent(advanced_);
    content_.addAndMakeVisible(footer_);
    addAndMakeVisible(content_);
    advanced_.setTopLeftPosition(0, PanelFace::kHeight);
    const int next = face_.setFocusOrderFrom(1);
    footer_.disclosure().setExplicitFocusOrder(next);
    advanced_.setFocusOrderFrom(next + 1);
    footer_.clearFailureButton().setExplicitFocusOrder(next + 8);

    // The link toggle's own click handler: the one place besides the timer that writes the
    // editor state (R6).
    face_.onLinkToggled = [this](bool on) {
        processor_.setEditorProperty(kGainLinkProperty, on);
        seenLink_ = on;
    };
    footer_.onClearFailure = [this] { processor_.effectForEditor().requestClearFailure(); };
    footer_.disclosure().onClick = [this] { setAdvancedOpen(!advancedOpen_); };

    // A reopened panel starts from fresh frames: whatever queued while it was closed is dropped.
    (void)processor_.effectForEditor().meterRing().drain([](const a_type_encoder_effect::MeterFrame&) {});

    setResizable(true, true);
    applyScaleAndSize(1.0);
    syncEditorState();
    lastTickMs_ = juce::Time::getMillisecondCounterHiRes();
    startTimerHz(kTimerHz);
}

ATypeEncoderEditor::~ATypeEncoderEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void ATypeEncoderEditor::timerCallback() {
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double dt = juce::jlimit(0.0, kMaxTickSeconds, (now - lastTickMs_) * 0.001);
    lastTickMs_ = now;
    tick(dt);
}

void ATypeEncoderEditor::tick(double dtSeconds) {
    std::size_t n = 0;
    (void)processor_.effectForEditor().meterRing().drain([this, &n](const a_type_encoder_effect::MeterFrame& f) {
        if (n < frames_.size()) frames_[n++] = f;
    });
    reading_ = combineFrames(span<const a_type_encoder_effect::MeterFrame>(frames_.data(), n));
    face_.update(reading_, dtSeconds, processor_.prepareError(), processor_.currentSampleRate());
    footer_.update(reading_);
    // The host may change the layout between mono and stereo with the panel open.
    advanced_.setMono(processor_.getMainBusNumInputChannels() == 1);
    syncEditorState();
}

// The editor state, both ways: a value that changed in the processor since last seen (a restored
// session) is adopted; otherwise a local change (the drawer, the scale) is written. Restored values
// come back as text ("1"), so they are read through var's conversions.
void ATypeEncoderEditor::syncEditorState() {
    const bool link = asBool(processor_.editorProperty(kGainLinkProperty));
    if (!seenLink_ || *seenLink_ != link) {
        seenLink_ = link;
        face_.setGainLinkOn(link);
    }
    const bool advanced = asBool(processor_.editorProperty(kAdvancedProperty));
    if (!seenAdvanced_ || *seenAdvanced_ != advanced) {
        seenAdvanced_ = advanced;
        setAdvancedOpen(advanced);
    } else if (advanced != advancedOpen_) {
        processor_.setEditorProperty(kAdvancedProperty, advancedOpen_);
        seenAdvanced_ = advancedOpen_;
    }
    const double scale = asScale(processor_.editorProperty(kScaleProperty));
    if (!seenScale_ || std::fabs(*seenScale_ - scale) > 1.0e-6) {
        seenScale_ = scale;
        applyScaleAndSize(scale);
    } else if (std::fabs(scale - scale_) > 1.0e-6) {
        processor_.setEditorProperty(kScaleProperty, scale_);
        seenScale_ = scale_;
    }
}

void ATypeEncoderEditor::setAdvancedOpen(bool open) {
    if (open == advancedOpen_ && advanced_.isVisible() == open) return;
    advancedOpen_ = open;
    advanced_.setVisible(open);
    footer_.disclosure().setOpen(open);
    applyScaleAndSize(scale_);
}

void ATypeEncoderEditor::applyScaleAndSize(double scale) {
    scale_ = juce::jlimit(kMinScale, kMaxScale, scale);
    const int h = contentHeight();
    content_.setBounds(0, 0, kWidth, h);
    footer_.setTopLeftPosition(0, h - PanelFooter::kHeight);
    const juce::ScopedValueSetter<bool> guard(applyingSize_, true);
    if (auto* c = getConstrainer()) {
        c->setFixedAspectRatio(static_cast<double>(kWidth) / static_cast<double>(h));
        c->setSizeLimits(juce::roundToInt(kWidth * kMinScale), juce::roundToInt(h * kMinScale),
                         juce::roundToInt(kWidth * kMaxScale), juce::roundToInt(h * kMaxScale));
    }
    setSize(juce::roundToInt(kWidth * scale_), juce::roundToInt(h * scale_));
    content_.setTransform(juce::AffineTransform::scale(static_cast<float>(scale_)));
}

void ATypeEncoderEditor::resized() {
    AudioProcessorEditor::resized();
    if (applyingSize_) return;
    // A resize from the corner or the host: the scale follows the width (the aspect is fixed).
    scale_ = juce::jlimit(kMinScale, kMaxScale, static_cast<double>(getWidth()) / static_cast<double>(kWidth));
    content_.setTransform(juce::AffineTransform::scale(static_cast<float>(scale_)));
}

} // namespace acfx::plugin
