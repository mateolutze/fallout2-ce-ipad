#ifndef FALLOUT_PENCIL_H_
#define FALLOUT_PENCIL_H_

namespace fallout {

// Apple Pencil support.
//
// Fallout was designed around a mouse. Resting the cursor on something is how
// the game shows a hit chance, the cost of a move, or what can be done with an
// object. A finger cannot rest above the screen, but Pencil can, so Pencil
// drives the game cursor directly:
//
// - hovering moves the cursor;
// - the tip is the left mouse button, exactly where it touches;
// - a squeeze is the right mouse button, or the action wheel over the map;
// - a double tap on the barrel swaps the active hand.
//
// The platform layer reports what Pencil does as it happens (`pencilHandle*`).
// The game collects the result once per input update (`pencilPoll`). None of
// this is thread-safe: both sides run on the main thread.
//
// Coordinates are game pixels, times are milliseconds from `SDL_GetTicks`.

enum class PencilTipPhase {
    Began,
    Moved,
    Ended,

    // The system took the touch away, for example for a system gesture.
    Cancelled,
};

// What the mouse should look like during one input update.
struct PencilFrame {
    int x = 0;
    int y = 0;
    bool leftDown = false;
    bool rightDown = false;

    // The barrel was double-tapped.
    bool doubleTapped = false;

    // The left button was released by the system rather than by the player, so
    // it must not count as a click.
    bool cancelled = false;
};

// Sets how many game pixels make one screen point, which keeps distances the
// same physical size at every resolution, and how firmly a hovering Pencil is
// held still (0 follows the tip exactly, 1 is the default).
void pencilConfigure(float pixelsPerPoint, float steadiness);

// Forgets everything about the current touch and hover.
void pencilReset();

// Platform side.
void pencilHandleHover(float x, float y, unsigned int now);
void pencilHandleHoverEnd(unsigned int now);
void pencilHandleTip(PencilTipPhase phase, float x, float y, unsigned int now);
void pencilHandleSqueeze(bool pressed, unsigned int now);
void pencilHandleDoubleTap(unsigned int now);
void pencilSetHapticHandler(void (*handler)());

// Game side.

// Queues a complete click at the given point. Used for finger taps, which get
// the same treatment as Pencil taps once Pencil is in use.
void pencilQueueClick(float x, float y, unsigned int now);

// Produces the next frame. Returns `false` when Pencil has nothing to say and
// the cursor belongs to whatever else is connected.
bool pencilPoll(PencilFrame* frame, unsigned int now);

// Drops everything that happened since the last update. Called instead of
// `pencilPoll` while the game does not accept mouse input.
void pencilSkip(unsigned int now);

// Drops the clicks the game has not seen yet. A button that is held stays held.
void pencilFlush();

// Returns `true` once if a tap was dropped by `pencilSkip`. Lets movies be
// skipped with a tap.
bool pencilTakeSkippedTap();

// Pencil has been used since the game started.
bool pencilIsInUse();

// Pencil is touching the screen or hovering above it.
bool pencilIsNear();

// Same as `pencilIsNear`, but also `true` for a while after it has left.
bool pencilWasNear(unsigned int withinMs, unsigned int now);

// The tip is physically touching the screen.
bool pencilTipIsDown();

// The barrel is being squeezed right now.
bool pencilSqueezeIsHeld();

// The most recent cursor position, which can be newer than the last frame.
// Returns `false` when Pencil is not near.
bool pencilGetCursor(int* x, int* y);

// Tells where the cursor is while something else controls it, so that a squeeze
// away from the screen happens there. Does nothing while Pencil is near.
void pencilSyncCursor(int x, int y);

// Taps the player's fingers through the barrel of Pencil Pro.
void pencilPlayHaptic(unsigned int now);

} // namespace fallout

#endif /* FALLOUT_PENCIL_H_ */
