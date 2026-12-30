#ifndef FALLOUT_PENCIL_OPTIONS_H_
#define FALLOUT_PENCIL_OPTIONS_H_

namespace fallout {

// The screen with Pencil and iPad settings, so that nobody has to edit a config
// file. It can be reached from the main menu and from the options of a running
// game.

// Tells if there is any use for it: on iPad, and when a mouse stands in for
// Pencil.
bool pencilOptionsAreAvailable();

// Shows the screen until the player is done, and saves the settings.
void pencilOptionsOpen();

// Shows the screen unless it has been shown before.
void pencilOptionsWelcome();

constexpr int kPencilOptionsButtonWidth = 68;
constexpr int kPencilOptionsButtonHeight = 24;

// Adds a button for the screen to a window. Returns the button, or -1.
int pencilOptionsCreateButton(int win, int x, int y, int mouseDownEventCode, int mouseUpEventCode);

} // namespace fallout

#endif /* FALLOUT_PENCIL_OPTIONS_H_ */
