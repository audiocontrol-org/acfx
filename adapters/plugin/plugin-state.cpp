#include "plugin-state.h"

#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace acfx::plugin {

namespace {

const juce::Identifier kRoot{"ACFX_PLUGIN_STATE"};
const juce::Identifier kParameter{"PARAMETER"};
const juce::Identifier kVersion{"version"};
const juce::Identifier kProgram{"program"};
const juce::Identifier kId{"id"};
const juce::Identifier kValue{"value"};
const juce::Identifier kEditorState{kEditorStateTag};

} // namespace

void writePluginState(const PluginParameters& parameters, int program, const juce::ValueTree& editorState,
                      juce::MemoryBlock& dest) {
    juce::XmlElement root(kRoot);
    root.setAttribute(kVersion, kPluginStateVersion);
    root.setAttribute(kProgram, program);
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        auto* p = root.createNewChildElement(kParameter);
        p->setAttribute(kId, juce::String(std::string(parameters.descriptor(i).name)));
        p->setAttribute(kValue, static_cast<double>(parameters.plainValue(i)));
    }
    // A tree of another type (an editor that assigned a new tree to editorState() rather than
    // setting its properties) would be written under a tag no reader looks for: lost silently.
    if (!editorState.hasType(kEditorState))
        throw std::logic_error("writePluginState: the editor state is not an EDITOR_STATE tree "
                               "(set properties on PluginProcessor::editorState(), never assign it)");
    root.addChildElement(editorState.createXml().release());
    juce::AudioProcessor::copyXmlToBinary(root, dest);
}

bool readPluginState(PluginParameters& parameters, juce::ValueTree& editorState, const void* data, int sizeInBytes,
                     int& program) {
    if (data == nullptr || sizeInBytes <= 0) return false;
    const std::unique_ptr<juce::XmlElement> root = juce::AudioProcessor::getXmlFromBinary(data, sizeInBytes);
    if (root == nullptr || !root->hasTagName(kRoot.toString())) return false;
    if (!root->hasAttribute(kVersion.toString())) return false;
    const int version = root->getIntAttribute(kVersion);
    if (version < 1 || version > kPluginStateVersion) return false;

    // Every value first (defaults for the missing), then all of them as one transaction.
    std::vector<float> values(parameters.size());
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        const ParameterDescriptor& d = parameters.descriptor(i);
        values[i] = d.defaultValue;
        const juce::String name(std::string(d.name));
        for (const auto* child : root->getChildWithTagNameIterator(kParameter.toString())) {
            if (child->getStringAttribute(kId) != name || !child->hasAttribute(kValue.toString())) continue;
            const juce::String text = child->getStringAttribute(kValue).trim();
            const double v = text.getDoubleValue();
            if (text.containsOnly("0123456789+-.eE") && text.isNotEmpty() && std::isfinite(v))
                values[i] = static_cast<float>(v);
        }
    }
    program = root->getIntAttribute(kProgram, -1);

    // The editor state: the blob's, or none (a session saved before editor state).
    juce::ValueTree restored(kEditorState);
    if (const auto* saved = root->getChildByName(kEditorState)) {
        const juce::ValueTree read = juce::ValueTree::fromXml(*saved);
        if (read.isValid()) restored = read;
    }
    editorState.copyPropertiesAndChildrenFrom(restored, nullptr);

    parameters.beginTransaction();
    for (std::size_t i = 0; i < parameters.size(); ++i) parameters.setPlainValue(i, values[i]);
    parameters.endTransaction();
    return true;
}

} // namespace acfx::plugin
