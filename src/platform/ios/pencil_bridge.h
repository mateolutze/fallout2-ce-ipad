#ifndef FALLOUT_PLATFORM_IOS_PENCIL_BRIDGE_H_
#define FALLOUT_PLATFORM_IOS_PENCIL_BRIDGE_H_

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "../../ipad_screen.h"

namespace fallout {

#if defined(__APPLE__) && TARGET_OS_IOS

// Reports Apple Pencil to `pencil.h`. SDL 2 treats Pencil as one more finger
// and knows nothing about hovering or squeezing, so this listens to UIKit.
//
// Called on every input update. SDL replaces its view whenever it recreates
// the renderer, and this follows it.
void pencilBridgeUpdate();

// The screen of this iPad. Not affected by the display zoom from Settings.
IpadScreen pencilBridgeGetScreen();

#else

inline void pencilBridgeUpdate() { }
inline IpadScreen pencilBridgeGetScreen() { return {}; }

#endif

} // namespace fallout

#endif /* FALLOUT_PLATFORM_IOS_PENCIL_BRIDGE_H_ */
