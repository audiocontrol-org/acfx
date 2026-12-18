# The build identity probe: a directory whose CMAKE_CXX_FLAGS holds -ffast-math.
string(APPEND CMAKE_CXX_FLAGS " -ffast-math")
probe(directory_fast_math none)
acfx_use_a_type_encoder_measured_flags(directory_fast_math)
