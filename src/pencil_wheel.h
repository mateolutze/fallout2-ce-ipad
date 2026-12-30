#ifndef FALLOUT_PENCIL_WHEEL_H_
#define FALLOUT_PENCIL_WHEEL_H_

namespace fallout {

// The action wheel: eight things to do around the tip of Pencil.
//
// It replaces the right mouse button over the map, which only cycles through
// cursor modes one at a time. There are two ways to use it:
//
// - squeeze, then tap an action;
// - squeeze and hold, move over an action, and let go.
//
// Tapping the middle or outside of the wheel, or squeezing again, closes it.

constexpr int kPencilWheelItemCount = 8;

constexpr int kPencilWheelRadius = 84;
constexpr int kPencilWheelHubRadius = 24;

// Returns the item at the given offset from the center of the wheel, or -1.
// Items go clockwise, the first one points up.
int pencilWheelItemAt(int dx, int dy);

// Opens the wheel around the given point and waits for a choice.
void pencilWheelOpen(int x, int y);

} // namespace fallout

#endif /* FALLOUT_PENCIL_WHEEL_H_ */
