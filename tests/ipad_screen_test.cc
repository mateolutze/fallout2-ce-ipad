// c++ -std=c++17 -Isrc tests/ipad_screen_test.cc src/ipad_screen.cc -o /tmp/ipad_screen_test && /tmp/ipad_screen_test
#include "../src/ipad_screen.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

using namespace fallout;

namespace {

int checks = 0;

void check(bool condition, const char* text, int line)
{
    ++checks;
    if (!condition) {
        printf("%s:%d: check failed: %s\n", __FILE__, line, text);
        exit(1);
    }
}

#define CHECK(condition) check(condition, #condition, __LINE__)

bool is(const IpadScreen& screen, int width, int height)
{
    return screen.width == width && screen.height == height;
}

} // namespace

int main()
{
    // The two iPad Pro models at every picture size.
    const IpadScreen ipad11 = ipadScreenOfSize(kIpadScreenSize11);
    const IpadScreen ipad13 = ipadScreenOfSize(kIpadScreenSize13);
    CHECK(is(ipadScreenGetResolution(ipad11, 3), 806, 556));
    CHECK(is(ipadScreenGetResolution(ipad11, 2), 1210, 834));
    CHECK(is(ipadScreenGetResolution(ipad13, 4), 688, 516));
    CHECK(is(ipadScreenGetResolution(ipad13, 3), 916, 688));
    CHECK(is(ipadScreenGetResolution(ipad13, 2), 1376, 1032));

    // The largest picture does not fit the smaller iPad.
    CHECK(is(ipadScreenGetResolution(ipad11, 4), 806, 556));

    // The system reports the screen in portrait.
    CHECK(ipadScreenGetSize({ 1668, 2420 }) == kIpadScreenSize11);
    CHECK(ipadScreenGetSize({ 2420, 1668 }) == kIpadScreenSize11);
    CHECK(ipadScreenGetSize({ 2064, 2752 }) == kIpadScreenSize13);
    CHECK(ipadScreenGetSize({ 2752, 2064 }) == kIpadScreenSize13);
    CHECK(is(ipadScreenGetResolution({ 1668, 2420 }, 3), 806, 556));

    // iPad Air and iPad mini work with Pencil Pro too.
    CHECK(ipadScreenGetSize({ 1640, 2360 }) == kIpadScreenSizeAuto);
    CHECK(is(ipadScreenGetResolution({ 1640, 2360 }, 3), 786, 546));
    CHECK(is(ipadScreenGetResolution({ 2048, 2732 }, 3), 910, 682));
    CHECK(is(ipadScreenGetResolution({ 1488, 2266 }, 3), 754, 496));

    CHECK(!ipadScreenOfSize(kIpadScreenSizeAuto).isValid());
    CHECK(!ipadScreenOfSize(kIpadScreenSizeCustom).isValid());
    CHECK(!ipadScreenOfSize(12).isValid());
    CHECK(!ipadScreenGetResolution({}, 3).isValid());
    CHECK(!ipadScreenGetResolution({ 600, 400 }, 1).isValid());

    // Whatever the screen is, the picture fits it, wastes next to nothing, and
    // is never too small for the game.
    for (int width = 0; width <= 3000; width += 7) {
        for (int height = 0; height <= 2400; height += 11) {
            for (int scale = -1; scale <= 6; ++scale) {
                const IpadScreen resolution = ipadScreenGetResolution({ width, height }, scale);
                const int screenWidth = std::max(width, height);
                const int screenHeight = std::min(width, height);
                if (!resolution.isValid()) {
                    CHECK(screenWidth < 640 || screenHeight < 480);
                    continue;
                }

                CHECK(resolution.width >= 640 && resolution.height >= 480);
                CHECK(resolution.width % 2 == 0 && resolution.height % 2 == 0);

                bool fits = false;
                for (int divisor = 1; divisor <= std::clamp(scale, 1, 4); ++divisor) {
                    const int borderX = screenWidth - resolution.width * divisor;
                    const int borderY = screenHeight - resolution.height * divisor;
                    fits |= borderX >= 0 && borderX < divisor * 2 && borderY >= 0 && borderY < divisor * 2;
                }
                CHECK(fits);
            }
        }
    }

    printf("ipad_screen_test: %d checks passed\n", checks);
    return 0;
}
