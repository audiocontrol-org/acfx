# SPDX-License-Identifier: GPL-3.0-or-later
# The build identity probe: one case in a directory of its own, whose flags variable
# (ACFX_PROBE_FLAGS_VARIABLE, e.g. CMAKE_CXX_FLAGS or CMAKE_CXX_FLAGS_RELEASE) gains
# ACFX_PROBE_FLAGS; the case ACFX_PROBE_FLAGS_CASE expects ACFX_PROBE_FLAGS_EXPECTED.
string(APPEND ${ACFX_PROBE_FLAGS_VARIABLE} " ${ACFX_PROBE_FLAGS}")
probe(${ACFX_PROBE_FLAGS_CASE} "${ACFX_PROBE_FLAGS_EXPECTED}")
acfx_use_a_type_encoder_measured_flags(${ACFX_PROBE_FLAGS_CASE})
