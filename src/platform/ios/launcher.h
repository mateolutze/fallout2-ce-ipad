#ifndef FALLOUT_PLATFORM_IOS_LAUNCHER_H_
#define FALLOUT_PLATFORM_IOS_LAUNCHER_H_

namespace fallout {

// The first screen of the app. It lets the player choose between Fallout and
// Fallout 2, and brings the game files over from a folder of their choice.
//
// Returns once there is something to play, with its folder as the current one.
void launcherRun(const char* documentsPath);

} // namespace fallout

#endif /* FALLOUT_PLATFORM_IOS_LAUNCHER_H_ */
