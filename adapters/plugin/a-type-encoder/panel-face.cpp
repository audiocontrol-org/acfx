// SPDX-License-Identifier: GPL-3.0-or-later
// panel-face.cpp: the A-type panel's main face (panel-face.h). Coordinates are the design's (§6).

#include "panel-face.h"

#include "gain-link.h"

#include "effects/a-type-encoder/a-type-encoder-effect.h"
#include "effects/a-type-encoder/a-type-encoder-presets.h"

#include <cmath>

namespace acfx::plugin {

using namespace panel;
using Align = PanelLookAndFeel::Align;

namespace {

constexpr std::array<int, 4> kBandX{304, 380, 456, 532};  // band bezels' left edges
// §6 band edges, checked against the model (docs/a-type-encoder/research/filters.md): band 1 is a
// low-pass at 80.8 Hz, band 3 a high-pass at 2977 Hz, band 4 a high-pass at 9582 Hz (Estimated
// through R482), band 2 the rest (the input less bands 1 and 3).
const std::array<const char*, 4> kBandEdges{"below 80 Hz", "80 Hz to 3 kHz", "above 3 kHz", "above 9.6 kHz"};
constexpr double kRailEpsilonDb = 1.0e-3;

// A rate in kHz as the design writes it: "32", "22.05", "44.1", "176.4".
juce::String kHzText(double hz) {
    juce::String s(hz / 1000.0, 2);
    if (s.containsChar('.')) s = s.trimCharactersAtEnd("0").trimCharactersAtEnd(".");
    return s;
}

}  // namespace

// §9.5 (ruling R8): at a rate the effect does not support, the design's sentence, built from the
// host's rate and the effect's supported rates. Any other refusal of prepareToPlay (the layout
// allows only mono and stereo, so today only a throwing reset) shows the effect's own message.
juce::String noticeFor(const std::string& prepareError, double sampleRate) {
    if (prepareError.empty()) return {};
    const auto& rates = ATypeEncoderEffect::kSupportedRatesHz;
    bool supported = false;
    for (double r : rates) supported = supported || std::fabs(r - sampleRate) < 0.5;
    if (supported) return "Silent: " + juce::String(prepareError);
    juce::String list;
    for (std::size_t i = 0; i < rates.size(); ++i) {
        if (i > 0) list += i + 1 == rates.size() ? " and " : ", ";
        list += kHzText(rates[i]);
    }
    return "Silent at " + kHzText(sampleRate) + " kHz. The encoder runs at " + list + " kHz.";
}

namespace {

PanelKnob::Style mainStyle(const juce::String& name) { return PanelKnob::Style{30.0f, true, 52, 68, name, std::nullopt}; }

juce::String referenceCaption(float referenceDb) {
    const bool whole = std::fabs(referenceDb - std::round(referenceDb)) < 0.05f;
    const float shown = whole ? std::round(referenceDb) : referenceDb;
    juce::String number = juce::String(std::fabs(shown), whole ? 0 : 1);
    if (shown < 0.0f) number = kMinus + number;
    return "0 = " + number + " dBFS RMS";
}

}  // namespace

LinkToggle::LinkToggle(PanelLookAndFeel& lookAndFeel) : juce::Button("link"), lookAndFeel_(lookAndFeel) {
    setTitle("gain link");
    setDescription("Link input and output: turning one moves the other the opposite way, so the level out stays matched.");
    setTooltip(getDescription());
    setToggleable(true);  // accessibility reports on / off (setLinkState keeps the state)
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(false);
    setBounds(368 - 6, 394 - 6, 64 + 12, 22 + 12);
}

void LinkToggle::setLinkState(LinkState s) {
    if (s == state_) return;
    state_ = s;
    setToggleState(s != LinkState::off, juce::dontSendNotification);
    repaint();
}

bool LinkToggle::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::spaceKey || key == juce::KeyPress::returnKey) {
        if (onClick) onClick();
        return true;
    }
    return false;
}

void LinkToggle::paintButton(juce::Graphics& g, bool, bool) {
    lookAndFeel_.paintLinkPill(g, getLocalBounds().toFloat().reduced(6.0f), state_, hasKeyboardFocus(false));
}

ReferenceLamp::ReferenceLamp() {
    setTitle("reference indicator");
    setTooltip("Lit when the settings are a hardware reference configuration.");
    setInterceptsMouseClicks(true, false);
    setBounds(714, 14, 44, 20);
}

void ReferenceLamp::setLit(bool lit) {
    if (lit == lit_) return;
    lit_ = lit;
    if (auto* handler = getAccessibilityHandler()) handler->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
}

std::unique_ptr<juce::AccessibilityHandler> ReferenceLamp::createAccessibilityHandler() {
    class Value final : public juce::AccessibilityTextValueInterface {
    public:
        explicit Value(const ReferenceLamp& l) : lamp_(l) {}
        bool isReadOnly() const override { return true; }
        juce::String getCurrentValueAsString() const override { return lamp_.lit() ? "lit" : "unlit"; }
        void setValueAsString(const juce::String&) override {}

    private:
        const ReferenceLamp& lamp_;
    };
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::image, juce::AccessibilityActions(),
                                                        juce::AccessibilityHandler::Interfaces{std::make_unique<Value>(*this)});
}

PanelFace::PanelFace(PanelLookAndFeel& lookAndFeel, juce::AudioProcessor& processor, const PanelParameters& parameters)
    : lookAndFeel_(lookAndFeel),
      processor_(processor),
      parameters_(parameters),
      inputMeter_(lookAndFeel, true, "in", "input level"),
      outputMeter_(lookAndFeel, false, "out", "output level"),
      refMeter_(lookAndFeel),
      levelMatchReadout_(lookAndFeel),
      link_(lookAndFeel) {
    // Header: the preset selector (§10), the host's programs by name.
    for (int i = 0; i < processor_.getNumPrograms(); ++i) preset_.addItem(processor_.getProgramName(i), i + 1);
    preset_.setSelectedId(processor_.getCurrentProgram() + 1, juce::dontSendNotification);
    preset_.setTitle("preset");
    preset_.setDescription("Choose a preset: sets every control at once. A dot marks changes since.");
    preset_.setTooltip("Preset");
    preset_.setMouseClickGrabsKeyboardFocus(false);
    preset_.setBounds(260 - 4, 10 - 4, 280 + 8, 28 + 8);
    preset_.onChange = [this] {
        if (!syncingPreset_) choosePreset(preset_.getSelectedId() - 1);
    };
    addAndMakeVisible(preset_);
    addAndMakeVisible(lamp_);

    inputMeter_.placeBarAt(91);
    outputMeter_.placeBarAt(699);
    inputMeter_.onClicked = outputMeter_.onClicked = [this] {
        inputMeter_.resetHolds();
        outputMeter_.resetHolds();
    };
    addAndMakeVisible(inputMeter_);
    addAndMakeVisible(outputMeter_);
    addAndMakeVisible(refMeter_);

    buttons_[0] = std::make_unique<LitButton>(lookAndFeel, parameters_[kATypeBypass], kNrLens, true, false, "NR in-out",
                                              "lit: encoder in");
    buttons_[0]->placeBezelAt({208, 176});
    for (std::size_t b = 0; b < 4; ++b) {
        const juce::String n(static_cast<int>(b + 1));
        buttons_[b + 1] = std::make_unique<LitButton>(lookAndFeel, parameters_[kATypeBand1 + b], b + 1, false, true,
                                                      "band " + n, "lit: band " + n + " in");
        buttons_[b + 1]->placeBezelAt({kBandX[b], 176});
    }
    for (auto& button : buttons_) addAndMakeVisible(*button);
    levelMatch_ = std::make_unique<LevelMatchToggle>(lookAndFeel, parameters_[kATypeLevelMatch]);
    addAndMakeVisible(*levelMatch_);
    addAndMakeVisible(levelMatchReadout_);

    input_ = std::make_unique<PanelKnob>(lookAndFeel, parameters_[kATypeInput], PanelParameters::descriptor(kATypeInput),
                                         kATypeReferencePositions[kATypeInput], mainStyle("input"), formatDecibels, "input");
    amount_ = std::make_unique<PanelKnob>(lookAndFeel, parameters_[kATypeAmount], PanelParameters::descriptor(kATypeAmount),
                                          kATypeReferencePositions[kATypeAmount], mainStyle("amount"), formatPercent,
                                          "amount");
    output_ = std::make_unique<PanelKnob>(lookAndFeel, parameters_[kATypeOutput], PanelParameters::descriptor(kATypeOutput),
                                          kATypeReferencePositions[kATypeOutput], mainStyle("output"), formatDecibels,
                                          "output");
    input_->placeAt({96, 308});
    amount_->placeAt({400, 308});
    output_->placeAt({704, 308});
    input_->onUserChange = [this] { linkFollow(GainLinkLeader::input); };
    output_->onUserChange = [this] { linkFollow(GainLinkLeader::output); };
    input_->onUserGestureEnd = output_->onUserGestureEnd = [this] { endFollowerGesture(); };
    addAndMakeVisible(*input_);
    addAndMakeVisible(*amount_);
    addAndMakeVisible(*output_);

    link_.onClick = [this] {
        setGainLinkOn(!linkOn_);
        if (onLinkToggled) onLinkToggled(linkOn_);
    };
    addAndMakeVisible(link_);
    setSize(800, kHeight);
}

PanelFace::~PanelFace() { endFollowerGesture(); }

int PanelFace::setFocusOrderFrom(int first) {
    int order = first;
    preset_.setExplicitFocusOrder(order++);
    buttons_[0]->setExplicitFocusOrder(order++);
    levelMatch_->setExplicitFocusOrder(order++);
    levelMatchReadout_.setExplicitFocusOrder(order++);
    for (std::size_t b = 1; b < buttons_.size(); ++b) buttons_[b]->setExplicitFocusOrder(order++);
    input_->setExplicitFocusOrder(order++);
    amount_->setExplicitFocusOrder(order++);
    output_->setExplicitFocusOrder(order++);
    link_.setExplicitFocusOrder(order++);
    return order;
}

void PanelFace::setGainLinkOn(bool on) {
    if (on == linkOn_) return;
    endFollowerGesture();
    linkOn_ = on;
    pinned_ = Pinned::none;
    refreshLink();
}

void PanelFace::linkFollow(GainLinkLeader leader) {
    if (!linkOn_) return;
    PanelKnob& lead = leader == GainLinkLeader::input ? *input_ : *output_;
    PanelKnob& follow = leader == GainLinkLeader::input ? *output_ : *input_;
    const double inOld = leader == GainLinkLeader::input ? input_->previousPlainValue() : input_->plainValue();
    const double outOld = leader == GainLinkLeader::output ? output_->previousPlainValue() : output_->plainValue();
    const GainLinkResult r = applyGainLink(inOld, outOld, leader, static_cast<double>(lead.plainValue()));
    const double followerDb = leader == GainLinkLeader::input ? r.outputDb : r.inputDb;
    juce::RangedAudioParameter& param = follow.parameter();
    if (followerInGesture_ != &param) {
        endFollowerGesture();
        param.beginChangeGesture();
        followerInGesture_ = &param;
    }
    param.setValueNotifyingHost(normalize(follow.descriptor(), static_cast<float>(followerDb)));
    if (r.clamped) pinned_ = leader == GainLinkLeader::input ? Pinned::output : Pinned::input;
    checkMismatch();
    refreshLink();
}

void PanelFace::endFollowerGesture() {
    if (followerInGesture_ == nullptr) return;
    followerInGesture_->endChangeGesture();
    followerInGesture_ = nullptr;
}

// R7: the mark ends when the follower leaves its rail.
void PanelFace::checkMismatch() {
    if (pinned_ == Pinned::none) return;
    const double v = static_cast<double>(pinned_ == Pinned::input ? input_->plainValue() : output_->plainValue());
    if (std::fabs(v) < kGainLimitDb - kRailEpsilonDb) {
        pinned_ = Pinned::none;
        refreshLink();
    }
}

void PanelFace::refreshLink() {
    link_.setLinkState(!linkOn_ ? LinkState::off : pinned_ != Pinned::none ? LinkState::mismatch : LinkState::on);
    repaint();
    if (auto* parent = getParentComponent()) parent->repaint(0, 380, 800, 60);
}

void PanelFace::choosePreset(int index) {
    if (index < 0 || index >= processor_.getNumPrograms()) return;
    processor_.setCurrentProgram(index);
    // The choice came from the panel, not the host (message thread): tell the host the program
    // changed. A program the host sets needs no such note, so it lives here, not in the processor.
    processor_.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withProgramChanged(true));
    const juce::ScopedValueSetter<bool> guard(syncingPreset_, true);
    preset_.setSelectedId(processor_.getCurrentProgram() + 1, juce::dontSendNotification);
}

juce::String PanelFace::noticeText() const { return notice_; }

void PanelFace::update(const MeterReading& r, double dt, const std::string& prepareError, double sampleRate) {
    inputMeter_.step(r.inputDbfs, r.inputPeakDbfs, dt);
    outputMeter_.step(r.outputDbfs, r.outputPeakDbfs, dt);
    const float reference = parameters_.plain(kATypeReference);
    refMeter_.step(r.cardDbfs, static_cast<double>(reference), dt);
    // §7.5 / §16: NR out (Bypass on) holds the bands at rest and brightens the Level match readout.
    const bool nrOut = parameters_.plain(kATypeBypass) >= 0.5f;
    for (std::size_t b = 0; b < 4; ++b) buttons_[b + 1]->stepActivity(static_cast<float>(r.bandCompression[b]), dt, nrOut);
    levelMatchReadout_.update(r, nrOut);

    bool changed = false;
    if (r.frames > 0 && r.reference != refLit_) {
        refLit_ = r.reference;
        lamp_.setLit(refLit_);
        changed = true;
    }
    const int program = processor_.getCurrentProgram();
    if (preset_.getSelectedId() != program + 1) {
        const juce::ScopedValueSetter<bool> guard(syncingPreset_, true);
        preset_.setSelectedId(program + 1, juce::dontSendNotification);
    }
    const bool modified = !a_type_encoder_effect::matchesPreset(parameters_.plainValues(), static_cast<std::size_t>(program));
    if (modified != modified_) {
        modified_ = modified;
        preset_.getProperties().set(kPresetModified, modified_);
        preset_.repaint();
        changed = true;
    }
    // The notice is rebuilt only when the refusal or the rate changes (not every tick).
    if (prepareError != noticeError_ || std::fabs(sampleRate - noticeRate_) > 0.5) {
        noticeError_ = prepareError;
        noticeRate_ = sampleRate;
        notice_ = noticeFor(prepareError, sampleRate);
        changed = true;
    }
    if (std::fabs(reference - referenceDb_) > 1.0e-4f) {
        referenceDb_ = reference;
        changed = true;
    }
    checkMismatch();
    if (changed) repaint();
}

void PanelFace::paint(juce::Graphics& g) {
    const auto& lf = lookAndFeel_;
    // Header (§6).
    lf.text(g, "acfx", 16.0f, 30.0f, Weight::semiBold, 18.0f, kLegend2);
    lf.text(g, "a-type encoder", 56.0f, 30.0f, Weight::semiBold, 18.0f, kLegend);
    lf.text(g, "preset", 250.0f, 29.0f, Weight::medium, 12.0f, kLegend2, Align::right);
    if (modified_) lf.text(g, "modified", 550.0f, 29.0f, Weight::medium, 12.0f, kAmber);
    lf.paintLamp(g, {722.0f, 24.0f}, refLit_);
    lf.paintHorizontalRule(g, 48.0f, 0.0f, 800.0f);
    lf.paintVerticalRule(g, 176.0f, 62.0f, 372.0f);
    lf.paintVerticalRule(g, 624.0f, 62.0f, 372.0f);
    // Ref meter captions (§6, §9.1).
    lf.text(g, "ref level", 278.0f, 94.0f, Weight::medium, 12.0f, kLegend2, Align::right);
    lf.text(g, referenceCaption(referenceDb_), 522.0f, 94.0f, Weight::regular, 11.0f, kLegend2);
    // Buttons' legends and the bands' group rule.
    lf.text(g, "NR in-out", 238.0f, 168.0f, Weight::medium, 13.0f, kLegend, Align::centre);
    lf.paintGroupRule(g, 148.5f, 304.0f, 592.0f, 430.0f, 466.0f, "bands", 152.0f);
    lf.paintVerticalRule(g, 286.0f, 170.0f, 244.0f);
    for (std::size_t b = 0; b < 4; ++b) {
        const float cx = static_cast<float>(kBandX[b] + 30);
        lf.text(g, juce::String(static_cast<int>(b + 1)), cx, 168.0f, Weight::semiBold, 14.0f, kLegend, Align::centre);
        lf.text(g, kBandEdges[b], cx, 254.0f, Weight::regular, 11.0f, kLegend2, Align::centre);
    }
    // The link bus (§6, §11): stubs from under the outer knobs, joined under the pill.
    const juce::Colour bus = !linkOn_ ? kRule : pinned_ != Pinned::none ? kAmber : kLegend2;
    const float left = pinned_ == Pinned::input ? 104.0f : 96.0f;
    const float right = pinned_ == Pinned::output ? 696.0f : 704.0f;
    // §11 mismatch caption: on the bus, on the pinned knob's side of the pill, 12 px from it; the
    // bus breaks 4 px around the caption.
    float gap0 = 0.0f, gap1 = 0.0f;
    juce::String caption;
    if (pinned_ != Pinned::none) {
        caption = pinned_ == Pinned::output ? "output at limit" : "input at limit";
        const float w = juce::GlyphArrangement::getStringWidth(lf.font(Weight::regular, 11.0f), caption);
        const float x0 = pinned_ == Pinned::output ? 444.0f : 356.0f - w;
        gap0 = x0 - 4.0f;
        gap1 = x0 + w + 4.0f;
        lf.text(g, caption, x0, 408.5f, Weight::regular, 11.0f, kAmber);
    }
    juce::Path p;
    p.startNewSubPath(96.0f, 386.0f);
    p.lineTo(96.0f, 404.5f);
    p.startNewSubPath(704.0f, 386.0f);
    p.lineTo(704.0f, 404.5f);
    p.startNewSubPath(left, 404.5f);
    if (caption.isNotEmpty()) {
        p.lineTo(gap0, 404.5f);
        p.startNewSubPath(gap1, 404.5f);
    }
    p.lineTo(right, 404.5f);
    g.setColour(bus);
    g.strokePath(p, juce::PathStrokeType(1.5f));
}

void PanelFace::paintOverChildren(juce::Graphics& g) {
    if (notice_.isEmpty()) return;
    // §9.5 the notice strip under the header.
    g.setColour(kNoticeFill);
    g.fillRect(0.0f, 49.0f, 800.0f, 28.0f);
    g.setColour(kRule);
    g.fillRect(0.0f, 77.0f, 800.0f, 1.0f);
    lookAndFeel_.text(g, notice_, 16.0f, 67.0f, Weight::medium, 12.0f, kLegend);
}

}  // namespace acfx::plugin
