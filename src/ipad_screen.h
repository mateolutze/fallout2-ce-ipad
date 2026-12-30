#ifndef FALLOUT_IPAD_SCREEN_H_
#define FALLOUT_IPAD_SCREEN_H_

namespace fallout {

// Picks a game resolution for iPad.
//
// The game draws at one resolution, which is then stretched over the screen.
// Pixel art only stays sharp when every game pixel covers a whole number of
// screen pixels, so the resolution is worked out from the screen itself.

// Special values of `IpadSettings::screen_size`. Everything else is the size of
// an iPad Pro in inches.
constexpr int kIpadScreenSizeCustom = -1;
constexpr int kIpadScreenSizeAuto = 0;
constexpr int kIpadScreenSize11 = 11;
constexpr int kIpadScreenSize13 = 13;

constexpr int kIpadPictureScaleMin = 2;
constexpr int kIpadPictureScaleMax = 4;

struct IpadScreen {
    int width = 0;
    int height = 0;

    bool isValid() const { return width > 0 && height > 0; }
};

// The screen of an M4 or M5 iPad Pro of the given size, in screen pixels.
// Invalid if there is no such iPad Pro.
IpadScreen ipadScreenOfSize(int screenSize);

// Which iPad Pro has this screen, or `kIpadScreenSizeAuto` if none does. It
// does not matter which way the iPad is held.
int ipadScreenGetSize(const IpadScreen& screen);

// The game resolution for a screen when every game pixel is `scale` screen
// pixels wide. The game does not run below 640x480, so the scale goes down as
// far as it takes. Invalid if the screen is too small altogether.
IpadScreen ipadScreenGetResolution(const IpadScreen& screen, int scale);

} // namespace fallout

#endif /* FALLOUT_IPAD_SCREEN_H_ */
