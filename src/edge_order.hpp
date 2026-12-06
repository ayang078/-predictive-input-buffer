#pragma once

namespace basu {
// Queued opposite wave edges must straddle a physics update.
constexpr int orderedWaveEdge(int requested, bool down, int previous, bool previousDown) {
    int minimum = previous + (down != previousDown);
    return requested < minimum ? minimum : requested;
}

// A speculative hold crossing a known native wall cannot become evidence for
// moving the real input just because a second, unrequested turn would help.
constexpr bool waveLeavesCorridor(float bottom, float top, float floor, float ceiling) {
    return bottom <= floor || top >= ceiling;
}
}
