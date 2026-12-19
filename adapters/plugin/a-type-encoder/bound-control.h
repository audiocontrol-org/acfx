// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// bound-control.h: what every A-type panel control bound to a host parameter reports: the
// parameter's ID (the effect's parameter name). The panel's test walks the editor's children for
// these to check every parameter has a control.

#include <juce_core/juce_core.h>

namespace acfx::plugin {

class BoundControl {
public:
    virtual juce::String parameterId() const = 0;

protected:
    BoundControl() = default;
    ~BoundControl() = default;
    BoundControl(const BoundControl&) = default;
    BoundControl& operator=(const BoundControl&) = default;
};

}  // namespace acfx::plugin
