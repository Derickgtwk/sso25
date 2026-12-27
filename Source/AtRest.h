// SSO-25
// Copyright (C) 2026 derickgtwk
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// A filter left ringing never reaches zero: its state shrinks to denormals, numbers so small that the processor takes
// tens of times longer over each, and stays there. The plugin's audio thread has flush-to-zero on, which ends them for
// free; WebAssembly has no such thing, and there the whole organ cost up to eight times more CPU once the keys were let
// go (2026-12-27). So where there is none, each state goes through atRest, which ends it at 1e-20, far below anything
// heard. Everywhere else atRest is the value itself, and the sound is the same bit for bit.
#ifndef LOWREY_NO_FLUSH_TO_ZERO
 #ifdef __EMSCRIPTEN__
  #define LOWREY_NO_FLUSH_TO_ZERO 1
 #else
  #define LOWREY_NO_FLUSH_TO_ZERO 0
 #endif
#endif

namespace lowrey
{
template <typename T> inline T atRest (T x) noexcept
{
   #if LOWREY_NO_FLUSH_TO_ZERO
    return x < T (1.0e-20) && x > T (-1.0e-20) ? T (0) : x;
   #else
    return x;
   #endif
}

// The two states of a second-order filter end together: with one of them cut alone, the other can bring it back for ever.
template <typename T> inline void atRest (T& a, T& b) noexcept
{
   #if LOWREY_NO_FLUSH_TO_ZERO
    if (atRest (a) == T (0) && atRest (b) == T (0)) a = b = T (0);
   #else
    (void) a; (void) b;
   #endif
}
} // namespace lowrey
