// c++ -std=c++17 -Isrc tests/pencil_test.cc src/pencil.cc -o /tmp/pencil_test && /tmp/pencil_test
#include "../src/pencil.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using namespace fallout;

namespace {

int checks = 0;

#define CHECK(condition)                                                         \
    do {                                                                         \
        ++checks;                                                                \
        if (!(condition)) {                                                      \
            printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

constexpr unsigned int kTick = 17;

unsigned int now = 10000;

// Stands in for the window manager and its rule that a press only counts on a
// button the cursor has already been resting on, see `_GNW_check_buttons`.
struct Button {
    int left;
    int top;
    int right;
    int bottom;
    bool hovered = false;
    bool pressed = false;
    int clicks = 0;

    bool contains(int x, int y) const { return x >= left && x <= right && y >= top && y <= bottom; }
};

struct Screen {
    std::vector<Button> buttons;
    int hovered = -1;
    bool leftDown = false;
    bool rightDown = false;
    int rightClicks = 0;
    int doubleTaps = 0;
    int x = 0;
    int y = 0;

    void apply(const PencilFrame& frame)
    {
        const bool press = frame.leftDown && !leftDown;
        const bool release = !frame.leftDown && leftDown && !frame.cancelled;
        const bool quiet = !frame.leftDown && !leftDown && !frame.rightDown && !rightDown;
        rightClicks += frame.rightDown && !rightDown;
        doubleTaps += frame.doubleTapped;
        leftDown = frame.leftDown;
        rightDown = frame.rightDown;
        x = frame.x;
        y = frame.y;

        // Leaving a button takes an update of its own.
        if (hovered != -1 && !buttons[hovered].contains(x, y)) {
            buttons[hovered].pressed = false;
            hovered = -1;
            return;
        }

        if (hovered == -1) {
            if (quiet) {
                for (size_t index = 0; index < buttons.size(); index++) {
                    if (buttons[index].contains(x, y)) {
                        hovered = static_cast<int>(index);
                    }
                }
            }
            return;
        }

        Button& button = buttons[hovered];
        if (press) {
            button.pressed = true;
        } else if (release && button.pressed) {
            button.pressed = false;
            button.clicks++;
        } else if (!frame.leftDown) {
            button.pressed = false;
        }
    }

    bool update()
    {
        now += kTick;
        PencilFrame frame;
        if (!pencilPoll(&frame, now)) {
            return false;
        }
        apply(frame);
        return true;
    }

    void updates(int count)
    {
        for (int index = 0; index < count; index++) {
            update();
        }
    }
};

void start(float steadiness = 1.0f, float scale = 1.0f)
{
    pencilReset();
    pencilConfigure(scale, steadiness);
    pencilSkip(now);
    pencilTakeSkippedTap();
    now += 5000;
    PencilFrame frame;
    while (pencilPoll(&frame, now)) {
        now += kTick;
    }
}

void hoverFor(Screen& screen, float x, float y, int count, float wobble = 0.0f)
{
    for (int index = 0; index < count; index++) {
        const float angle = index * 2.1f;
        pencilHandleHover(x + std::cos(angle) * wobble, y + std::sin(angle) * wobble, now + kTick - 5);
        screen.update();
    }
}

void tap(Screen& screen, float x, float y, int ticks)
{
    pencilHandleTip(PencilTipPhase::Began, x, y, now + 1);
    screen.updates(ticks);
    pencilHandleTip(PencilTipPhase::Ended, x, y, now + 2);
}

void testNothingHappensWithoutPencil()
{
    PencilFrame frame;
    CHECK(!pencilIsInUse());
    CHECK(!pencilPoll(&frame, now));
    CHECK(!pencilIsNear());
    CHECK(!pencilWasNear(100000, now));
}

void testHoverMovesTheCursor()
{
    start();
    Screen screen;
    hoverFor(screen, 100.7f, 200.2f, 1);
    CHECK(screen.x == 100 && screen.y == 200);
    CHECK(!screen.leftDown);
    CHECK(pencilIsNear());

    // The game keeps getting the position while Pencil rests.
    CHECK(screen.update());
    CHECK(screen.x == 100 && screen.y == 200);

    pencilHandleHoverEnd(now);
    CHECK(!screen.update());
    CHECK(pencilWasNear(600, now));
    CHECK(!pencilWasNear(600, now + 700));
}

// The game shows hit chances only after the cursor has not moved for 250 ms.
void testShakyHoverHoldsTheCursorStill()
{
    start();
    Screen screen;
    hoverFor(screen, 300.5f, 300.5f, 20, 3.0f);
    const int x = screen.x;
    const int y = screen.y;
    for (int index = 0; index < 200; index++) {
        hoverFor(screen, 300.5f, 300.5f, 1, 3.0f);
        CHECK(screen.x == x && screen.y == y);
    }
    CHECK(std::abs(x - 300) <= 6 && std::abs(y - 300) <= 6);
}

void testSteadinessCanBeTurnedOff()
{
    start(0.0f);
    Screen screen;
    for (int index = 0; index < 50; index++) {
        const float x = 50.0f + index * 0.9f;
        pencilHandleHover(x, 80.0f, now + kTick - 5);
        screen.update();
        CHECK(screen.x == static_cast<int>(std::floor(x)));
    }
}

void testFastHoverDoesNotLag()
{
    start();
    Screen screen;
    float x = 100.0f;
    for (int index = 0; index < 40; index++) {
        x += 20.0f;
        pencilHandleHover(x, 100.0f, now + kTick - 5);
        screen.update();
    }
    CHECK(std::abs(screen.x - x) <= 1.0f);
}

void testSlowHoverStaysOnTheLeash()
{
    start();
    Screen screen;
    float x = 100.0f;
    for (int index = 0; index < 400; index++) {
        x += 0.5f;
        pencilHandleHover(x, 100.0f, now + kTick - 5);
        screen.update();
        CHECK(x - screen.x <= 6.5f);
    }
}

void testTapAfterHoverHitsWhatWasShown()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 95, 95, 105, 105 });
    hoverFor(screen, 104.0f, 100.0f, 20);
    CHECK(screen.hovered == 0);

    // The tip lands just outside the button that was highlighted.
    tap(screen, 107.0f, 100.0f, 1);
    screen.updates(3);
    CHECK(screen.buttons[0].clicks == 1);
    CHECK(screen.x == 104);
}

void testTapFarFromHoverHitsTheTip()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 95, 95, 105, 105 });
    screen.buttons.push_back({ 295, 295, 305, 305 });
    hoverFor(screen, 100.0f, 100.0f, 20);

    tap(screen, 300.0f, 300.0f, 1);
    screen.updates(5);
    CHECK(screen.buttons[0].clicks == 0);
    CHECK(screen.buttons[1].clicks == 1);
}

// A tap can be shorter than one update.
void testInstantTapsAreNotLost()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 0, 0, 50, 50 });
    screen.buttons.push_back({ 100, 0, 150, 50 });
    screen.buttons.push_back({ 200, 0, 250, 50 });
    for (int round = 0; round < 30; round++) {
        const int target = round % 3;
        tap(screen, target * 100.0f + 25.0f, 25.0f, 0);
        screen.updates(6);
    }
    for (const Button& button : screen.buttons) {
        CHECK(button.clicks == 10);
    }
}

void testTwoTapsInOneUpdate()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 0, 0, 50, 50 });
    tap(screen, 25.0f, 25.0f, 0);
    tap(screen, 25.0f, 25.0f, 0);
    screen.updates(12);
    CHECK(screen.buttons[0].clicks == 2);
}

void testPressIsImmediateWhenTheCursorRests()
{
    start();
    Screen screen;
    hoverFor(screen, 40.0f, 40.0f, 10);
    pencilHandleTip(PencilTipPhase::Began, 40.0f, 40.0f, now + 1);
    screen.update();
    CHECK(screen.leftDown);
    pencilHandleTip(PencilTipPhase::Ended, 40.0f, 40.0f, now + 1);
    screen.update();
    CHECK(!screen.leftDown);
}

void testWobbleWhilePressingIsNotADrag()
{
    start();
    Screen screen;
    hoverFor(screen, 40.5f, 40.5f, 10);
    pencilHandleTip(PencilTipPhase::Began, 40.5f, 40.5f, now + 1);
    screen.updates(3);
    for (int index = 0; index < 20; index++) {
        pencilHandleTip(PencilTipPhase::Moved, 40.5f + index % 3, 40.5f - index % 2, now + 1);
        screen.update();
        CHECK(screen.x == 40 && screen.y == 40 && screen.leftDown);
    }

    // A real drag follows the tip exactly.
    for (int index = 0; index < 50; index++) {
        pencilHandleTip(PencilTipPhase::Moved, 50.5f + index, 40.5f, now + 1);
        screen.update();
        CHECK(screen.x == 50 + index && screen.leftDown);
    }
    pencilHandleTip(PencilTipPhase::Ended, 99.5f, 40.5f, now + 1);
    screen.update();
    CHECK(screen.x == 99 && !screen.leftDown);
}

void testDistancesScaleWithResolution()
{
    // Half as many game pixels per point: the same wobble covers half as many.
    start(1.0f, 0.5f);
    Screen screen;
    hoverFor(screen, 40.5f, 40.5f, 10);
    pencilHandleTip(PencilTipPhase::Began, 40.5f, 40.5f, now + 1);
    screen.updates(3);
    pencilHandleTip(PencilTipPhase::Moved, 42.0f, 40.5f, now + 1);
    screen.update();
    CHECK(screen.x == 40);
    pencilHandleTip(PencilTipPhase::Moved, 43.0f, 40.5f, now + 1);
    screen.update();
    CHECK(screen.x == 43);
    pencilHandleTip(PencilTipPhase::Ended, 43.0f, 40.5f, now + 1);
    screen.updates(2);
}

void testCancelledTouchDoesNotClick()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 0, 0, 50, 50 });
    hoverFor(screen, 25.0f, 25.0f, 5);
    pencilHandleTip(PencilTipPhase::Began, 25.0f, 25.0f, now + 1);
    screen.updates(3);
    CHECK(screen.leftDown);
    pencilHandleTip(PencilTipPhase::Cancelled, 25.0f, 25.0f, now + 1);
    screen.updates(3);
    CHECK(!screen.leftDown);
    CHECK(screen.buttons[0].clicks == 0);
}

void testLosingFocusReleasesTheButton()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 0, 0, 50, 50 });
    hoverFor(screen, 25.0f, 25.0f, 5);
    pencilHandleTip(PencilTipPhase::Began, 25.0f, 25.0f, now + 1);
    screen.updates(3);
    pencilReset();
    screen.updates(3);
    CHECK(!screen.leftDown);
    CHECK(screen.buttons[0].clicks == 0);

    // The end of that touch arrives after all.
    pencilHandleTip(PencilTipPhase::Ended, 25.0f, 25.0f, now + 1);
    screen.updates(3);
    CHECK(screen.buttons[0].clicks == 0);
}

void testLostTouchEndDoesNotStickOrClick()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 0, 0, 50, 50 });
    screen.buttons.push_back({ 100, 0, 150, 50 });
    hoverFor(screen, 25.0f, 25.0f, 5);
    pencilHandleTip(PencilTipPhase::Began, 25.0f, 25.0f, now + 1);
    screen.updates(3);
    tap(screen, 125.0f, 25.0f, 2);
    screen.updates(6);
    CHECK(!screen.leftDown);
    CHECK(screen.buttons[0].clicks == 0);
    CHECK(screen.buttons[1].clicks == 1);
}

void testSqueezeIsOneRightClick()
{
    start();
    Screen screen;
    hoverFor(screen, 60.0f, 60.0f, 5);
    CHECK(!pencilSqueezeIsHeld());
    pencilHandleSqueeze(true, now + 1);
    CHECK(pencilSqueezeIsHeld());
    for (int index = 0; index < 40; index++) {
        hoverFor(screen, 60.0f, 60.0f, 1);
    }
    CHECK(screen.rightClicks == 1);
    CHECK(!screen.rightDown);
    CHECK(!screen.leftDown);
    pencilHandleSqueeze(false, now + 1);
    CHECK(!pencilSqueezeIsHeld());
    screen.updates(3);
    CHECK(screen.rightClicks == 1);
}

void testSqueezeWhilePressingIsIgnored()
{
    start();
    Screen screen;
    hoverFor(screen, 60.0f, 60.0f, 5);
    pencilHandleTip(PencilTipPhase::Began, 60.0f, 60.0f, now + 1);
    screen.updates(2);
    pencilHandleSqueeze(true, now + 1);
    pencilHandleSqueeze(false, now + 1);
    screen.updates(2);
    CHECK(screen.rightClicks == 0);
    CHECK(screen.leftDown);
    pencilHandleTip(PencilTipPhase::Ended, 60.0f, 60.0f, now + 1);
    screen.updates(2);
}

void testSqueezeAwayFromTheScreenUsesTheCursor()
{
    start();
    Screen screen;
    PencilFrame frame;
    now += kTick;
    CHECK(!pencilPoll(&frame, now));
    pencilSyncCursor(320, 240);
    pencilHandleSqueeze(true, now + 1);
    screen.updates(5);
    CHECK(screen.rightClicks == 1);
    CHECK(screen.x == 320 && screen.y == 240);
    pencilHandleSqueeze(false, now + 1);
}

void testDoubleTapIsReportedOnce()
{
    start();
    Screen screen;
    hoverFor(screen, 60.0f, 60.0f, 5);
    pencilHandleDoubleTap(now + 1);
    screen.updates(10);
    CHECK(screen.doubleTaps == 1);
    CHECK(screen.rightClicks == 0);
}

// The hover that is reported right when the tip is lifted can be from before
// the touch.
void testStaleHoverIsIgnored()
{
    start();
    Screen screen;
    hoverFor(screen, 10.0f, 10.0f, 5);
    pencilHandleTip(PencilTipPhase::Began, 200.0f, 200.0f, now + 1);
    screen.updates(4);
    pencilHandleHover(10.0f, 10.0f, now + 1);
    pencilHandleTip(PencilTipPhase::Ended, 200.0f, 200.0f, now + 1);
    screen.updates(4);
    CHECK(screen.x == 200 && screen.y == 200);
}

void testTapsMadeWhileLoadingAreDropped()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 0, 0, 50, 50 });
    hoverFor(screen, 25.0f, 25.0f, 5);
    tap(screen, 25.0f, 25.0f, 0);
    now += 2000;
    screen.updates(6);
    CHECK(screen.buttons[0].clicks == 0);
    CHECK(!screen.leftDown);

    // A touch that is still down when loading ends must not click either.
    pencilHandleTip(PencilTipPhase::Began, 25.0f, 25.0f, now + 1);
    now += 2000;
    screen.updates(3);
    CHECK(!screen.leftDown);
    pencilHandleTip(PencilTipPhase::Ended, 25.0f, 25.0f, now + 1);
    screen.updates(3);
    CHECK(screen.buttons[0].clicks == 0);

    // The next one does.
    tap(screen, 25.0f, 25.0f, 1);
    screen.updates(4);
    CHECK(screen.buttons[0].clicks == 1);
}

void testLoadingDoesNotBreakADrag()
{
    start();
    Screen screen;
    hoverFor(screen, 25.0f, 25.0f, 5);
    pencilHandleTip(PencilTipPhase::Began, 25.0f, 25.0f, now + 1);
    screen.updates(3);
    CHECK(screen.leftDown);
    pencilHandleTip(PencilTipPhase::Moved, 80.0f, 25.0f, now + 1);
    now += 2000;
    screen.update();
    CHECK(screen.leftDown);
    CHECK(screen.x == 80);
    pencilHandleTip(PencilTipPhase::Ended, 90.0f, 25.0f, now + 1);
    now += 2000;
    screen.updates(2);
    CHECK(!screen.leftDown);
    CHECK(screen.x == 90);
}

void testCursorCatchesUpAfterLoading()
{
    start();
    Screen screen;
    hoverFor(screen, 25.0f, 25.0f, 5);
    pencilHandleHover(400.0f, 300.0f, now + 1900);
    now += 2000;
    screen.update();
    CHECK(screen.x == 400 && screen.y == 300);
}

void testTapsSkipMovies()
{
    start();
    CHECK(!pencilTakeSkippedTap());

    // Quicker than an update.
    pencilHandleTip(PencilTipPhase::Began, 25.0f, 25.0f, now + 1);
    pencilHandleTip(PencilTipPhase::Ended, 25.0f, 25.0f, now + 2);
    pencilSkip(now += kTick);
    CHECK(pencilTakeSkippedTap());
    CHECK(!pencilTakeSkippedTap());

    // Slower than an update.
    pencilHandleTip(PencilTipPhase::Began, 25.0f, 25.0f, now + 1);
    for (int index = 0; index < 8; index++) {
        pencilSkip(now += kTick);
        CHECK(!pencilTakeSkippedTap());
    }
    pencilHandleTip(PencilTipPhase::Ended, 25.0f, 25.0f, now + 2);
    pencilSkip(now += kTick);
    CHECK(pencilTakeSkippedTap());

    // The end of the tap that started the movie does not skip it.
    Screen screen;
    hoverFor(screen, 25.0f, 25.0f, 5);
    pencilHandleTip(PencilTipPhase::Began, 25.0f, 25.0f, now + 1);
    screen.updates(3);
    CHECK(screen.leftDown);
    pencilSkip(now += kTick);
    pencilHandleTip(PencilTipPhase::Ended, 25.0f, 25.0f, now + 2);
    pencilSkip(now += kTick);
    CHECK(!pencilTakeSkippedTap());
}

void testMissingHoverEndTimesOut()
{
    start();
    Screen screen;
    hoverFor(screen, 25.0f, 25.0f, 5);
    CHECK(pencilIsNear());
    screen.updates(400);
    CHECK(!pencilIsNear());
}

void testFingerClick()
{
    start();
    Screen screen;
    screen.buttons.push_back({ 0, 0, 50, 50 });
    screen.buttons.push_back({ 100, 0, 150, 50 });
    pencilQueueClick(25, 25, now);
    screen.updates(6);
    pencilQueueClick(125, 25, now);
    screen.updates(6);
    CHECK(screen.buttons[0].clicks == 1);
    CHECK(screen.buttons[1].clicks == 1);
    CHECK(!pencilIsNear());

    // The cursor belongs to nobody afterwards.
    PencilFrame frame;
    now += kTick;
    CHECK(!pencilPoll(&frame, now));
}

int haptics = 0;

void testHapticsAreRateLimited()
{
    start();
    Screen screen;
    pencilSetHapticHandler([]() { haptics++; });
    pencilPlayHaptic(now);
    CHECK(haptics == 0);
    hoverFor(screen, 25.0f, 25.0f, 2);
    pencilPlayHaptic(now);
    pencilPlayHaptic(now + 1);
    CHECK(haptics == 1);
    pencilPlayHaptic(now + 200);
    CHECK(haptics == 2);
    pencilSetHapticHandler(nullptr);
    pencilPlayHaptic(now + 900);
    CHECK(haptics == 2);
}

// Throws random but physically possible input at random update timings.
void testRandomInput()
{
    std::mt19937 random(20261230);
    auto pick = [&random](int low, int high) { return std::uniform_int_distribution<int>(low, high)(random); };

    for (int round = 0; round < 3000; round++) {
        start(pick(0, 20) / 10.0f, pick(3, 20) / 10.0f);
        Screen screen;
        bool tip = false;
        int presses = 0;
        int releases = 0;
        bool wasDown = false;

        auto observe = [&]() {
            now += pick(1, 40);
            PencilFrame frame;
            if (pencilPoll(&frame, now)) {
                CHECK(!(frame.leftDown && frame.rightDown));
                presses += frame.leftDown && !wasDown;
                releases += !frame.leftDown && wasDown;
                CHECK(!(frame.cancelled && frame.leftDown));
                wasDown = frame.leftDown;
                screen.apply(frame);
            } else {
                // Giving up the cursor with the button down would stick it.
                CHECK(!wasDown);
            }
        };

        int taps = 0;
        for (int step = 0; step < 60; step++) {
            const float x = pick(0, 6400) / 10.0f;
            const float y = pick(0, 4800) / 10.0f;
            switch (pick(0, 7)) {
            case 0:
            case 1:
                pencilHandleHover(x, y, now);
                break;
            case 2:
                pencilHandleHoverEnd(now);
                break;
            case 3:
                if (!tip) {
                    pencilHandleTip(PencilTipPhase::Began, x, y, now);
                    tip = true;
                    taps++;
                }
                break;
            case 4:
                pencilHandleTip(PencilTipPhase::Moved, x, y, now);
                break;
            case 5:
                if (tip) {
                    pencilHandleTip(pick(0, 5) == 0 ? PencilTipPhase::Cancelled : PencilTipPhase::Ended, x, y, now);
                    tip = false;
                }
                break;
            case 6:
                pencilHandleSqueeze(pick(0, 1) == 1, now);
                break;
            case 7:
                pencilHandleDoubleTap(now);
                break;
            }

            for (int updates = pick(0, 3); updates > 0; updates--) {
                observe();
            }
        }

        if (tip) {
            pencilHandleTip(PencilTipPhase::Ended, 1.0f, 1.0f, now);
        }
        pencilHandleSqueeze(false, now);
        pencilHandleHoverEnd(now);
        for (int index = 0; index < 400; index++) {
            observe();
        }

        // Every touch was seen exactly once, and nothing is left pressed.
        CHECK(presses == taps);
        CHECK(releases == taps);
        CHECK(!wasDown);
        CHECK(!pencilIsNear());
    }
}

// Same, but the game keeps going away and coming back.
void testRandomInputWithInterruptions()
{
    std::mt19937 random(4966);
    auto pick = [&random](int low, int high) { return std::uniform_int_distribution<int>(low, high)(random); };

    for (int round = 0; round < 3000; round++) {
        start();
        bool tip = false;
        bool wasDown = false;
        for (int step = 0; step < 80; step++) {
            const float x = pick(0, 640);
            const float y = pick(0, 480);
            switch (pick(0, 8)) {
            case 0:
                pencilHandleHover(x, y, now);
                break;
            case 1:
                pencilHandleTip(PencilTipPhase::Began, x, y, now);
                tip = true;
                break;
            case 2:
                pencilHandleTip(PencilTipPhase::Ended, x, y, now);
                tip = false;
                break;
            case 3:
                now += 900;
                break;
            case 4:
                pencilReset();
                tip = false;
                break;
            case 5:
                pencilSkip(now += kTick);
                wasDown = false;
                break;
            case 6:
                pencilQueueClick(x, y, now);
                break;
            case 7:
                pencilHandleSqueeze(true, now);
                pencilHandleSqueeze(false, now);
                break;
            default:
                break;
            }

            PencilFrame frame;
            now += kTick;
            if (pencilPoll(&frame, now)) {
                wasDown = frame.leftDown;
            } else {
                CHECK(!wasDown);
            }
        }

        (void)tip;
        pencilHandleTip(PencilTipPhase::Ended, 1.0f, 1.0f, now);
        pencilHandleHoverEnd(now);
        PencilFrame frame;
        bool active = true;
        for (int index = 0; index < 1000 && active; index++) {
            now += kTick;
            active = pencilPoll(&frame, now);
        }
        CHECK(!active);
        CHECK(!frame.leftDown && !frame.rightDown);
    }
}

} // namespace

int main()
{
    testNothingHappensWithoutPencil();
    testHoverMovesTheCursor();
    testShakyHoverHoldsTheCursorStill();
    testSteadinessCanBeTurnedOff();
    testFastHoverDoesNotLag();
    testSlowHoverStaysOnTheLeash();
    testTapAfterHoverHitsWhatWasShown();
    testTapFarFromHoverHitsTheTip();
    testInstantTapsAreNotLost();
    testTwoTapsInOneUpdate();
    testPressIsImmediateWhenTheCursorRests();
    testWobbleWhilePressingIsNotADrag();
    testDistancesScaleWithResolution();
    testCancelledTouchDoesNotClick();
    testLosingFocusReleasesTheButton();
    testLostTouchEndDoesNotStickOrClick();
    testSqueezeIsOneRightClick();
    testSqueezeWhilePressingIsIgnored();
    testSqueezeAwayFromTheScreenUsesTheCursor();
    testDoubleTapIsReportedOnce();
    testStaleHoverIsIgnored();
    testTapsMadeWhileLoadingAreDropped();
    testLoadingDoesNotBreakADrag();
    testCursorCatchesUpAfterLoading();
    testTapsSkipMovies();
    testMissingHoverEndTimesOut();
    testFingerClick();
    testHapticsAreRateLimited();
    testRandomInput();
    testRandomInputWithInterruptions();
    printf("pencil_test: %d checks passed\n", checks);
    return 0;
}
