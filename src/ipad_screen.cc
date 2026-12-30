#include "ipad_screen.h"

#include <algorithm>

namespace fallout {

IpadScreen ipadScreenOfSize(int screenSize)
{
    switch (screenSize) {
    case kIpadScreenSize11:
        return { 2420, 1668 };
    case kIpadScreenSize13:
        return { 2752, 2064 };
    default:
        return {};
    }
}

int ipadScreenGetSize(const IpadScreen& screen)
{
    for (const int size : { kIpadScreenSize11, kIpadScreenSize13 }) {
        const IpadScreen known = ipadScreenOfSize(size);
        if (std::max(screen.width, screen.height) == known.width && std::min(screen.width, screen.height) == known.height) {
            return size;
        }
    }

    return kIpadScreenSizeAuto;
}

IpadScreen ipadScreenGetResolution(const IpadScreen& screen, int scale)
{
    // The game is always played in landscape.
    const int screenWidth = std::max(screen.width, screen.height);
    const int screenHeight = std::min(screen.width, screen.height);

    for (int divisor = std::clamp(scale, 1, kIpadPictureScaleMax); divisor >= 1; --divisor) {
        // Whatever does not divide evenly becomes a black border of a pixel or
        // two. The game is happier with even numbers.
        const int width = screenWidth / divisor / 2 * 2;
        const int height = screenHeight / divisor / 2 * 2;
        if (width >= 640 && height >= 480) {
            return { width, height };
        }
    }

    return {};
}

} // namespace fallout
