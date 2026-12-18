# SPDX-License-Identifier: GPL-3.0-or-later
# check-no-checkout-path.cmake (core effect plan Task 9 review): run as
#   cmake -DCHECKOUT=<source dir> -DBINARIES=<file>;<file>... -P check-no-checkout-path.cmake
# Fails when a shipped binary (a plugin's VST3 or CLAP module, the atype CLI) holds the checkout's
# absolute path (cmake/acfx-checkout-paths.cmake maps it away), or does not exist.

foreach(_binary IN LISTS BINARIES)
  if(NOT EXISTS "${_binary}")
    message(FATAL_ERROR "${_binary} does not exist (build it first)")
  endif()
  file(STRINGS "${_binary}" _hits REGEX "${CHECKOUT}" LIMIT_COUNT 5)
  if(_hits)
    list(JOIN _hits "\n  " _text)
    message(FATAL_ERROR "${_binary} holds the checkout path ${CHECKOUT}:\n  ${_text}")
  endif()
  message(STATUS "${_binary}: no checkout path")
endforeach()
