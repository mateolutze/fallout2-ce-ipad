#include "pencil_options.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdio.h>
#include <string.h>
#include <vector>

#include <SDL.h>

#if __APPLE__
#include <TargetConditionals.h>
#endif

#include "art.h"
#include "color.h"
#include "draw.h"
#include "game.h"
#include "game_sound.h"
#include "input.h"
#include "ipad_screen.h"
#include "kb.h"
#include "mouse.h"
#include "pencil.h"
#include "platform/ios/pencil_bridge.h"
#include "scheduler.h"
#include "settings.h"
#include "svga.h"
#include "text_font.h"
#include "window_manager.h"
#include "word_wrap.h"

namespace fallout {

namespace {

    struct Row {
        const char* label;
        std::vector<const char*> options;
        const char* hint;

        // The option that is currently on, or -1 if the config file has a value
        // that is not among them.
        int (*get)();
        void (*set)(int option);
    };

    const Row kRows[] = {
        {
            "PENCIL HAND",
            { "LEFT", "RIGHT" },
            "Menus and hit chances stay clear of the hand that holds Pencil.",
            []() { return settings.pencil.left_handed ? 0 : 1; },
            [](int option) { settings.pencil.left_handed = option == 0; },
        },
        {
            "IPAD PRO",
            { "AUTO", "11-INCH", "13-INCH" },
            "Makes the picture fit your iPad.",
            []() {
                switch (settings.ipad.screen_size) {
                case kIpadScreenSizeAuto:
                    return 0;
                case kIpadScreenSize11:
                    return 1;
                case kIpadScreenSize13:
                    return 2;
                default:
                    return -1;
                }
            },
            [](int option) {
                constexpr int kSizes[] = { kIpadScreenSizeAuto, kIpadScreenSize11, kIpadScreenSize13 };
                settings.ipad.screen_size = kSizes[option];
            },
        },
        {
            "PICTURE",
            { "LARGE", "SEE MORE" },
            "A large picture is easier to read, a small one shows more of the map.",
            []() { return settings.ipad.picture_scale == 3 ? 0 : (settings.ipad.picture_scale == 2 ? 1 : -1); },
            [](int option) { settings.ipad.picture_scale = option == 0 ? 3 : 2; },
        },
        {
            "CURSOR",
            { "SMART", "CLASSIC" },
            "Smart walks when you tap the ground, and uses or talks to whatever else you tap. Classic lets you choose.",
            []() { return settings.pencil.smart_cursor ? 0 : 1; },
            [](int option) { settings.pencil.smart_cursor = option == 0; },
        },
        {
            "SQUEEZE",
            { "ACTION WHEEL", "NEXT CURSOR" },
            "What squeezing Pencil over the map does.",
            []() { return settings.pencil.action_wheel ? 0 : 1; },
            [](int option) { settings.pencil.action_wheel = option == 0; },
        },
        {
            "STEADY HAND",
            { "OFF", "NORMAL", "STRONG" },
            "Holds the cursor still while Pencil hovers above the screen.",
            []() {
                for (int option = 0; option < 3; ++option) {
                    if (settings.pencil.hover_steadiness == option) {
                        return option;
                    }
                }
                return -1;
            },
            [](int option) { settings.pencil.hover_steadiness = option; },
        },
        {
            "HAPTICS",
            { "OFF", "ON" },
            "Feel a tick in Pencil when it finds something to interact with.",
            []() { return settings.pencil.haptics ? 1 : 0; },
            [](int option) { settings.pencil.haptics = option == 1; },
        },
    };

    constexpr int kRowCount = static_cast<int>(std::size(kRows));
    constexpr int kRowHand = 0;
    constexpr int kRowScreen = 1;

    constexpr int kWindowWidth = 440;
    constexpr int kMargin = 20;
    constexpr int kTitleTop = 15;
    constexpr int kRowsTop = 44;
    constexpr int kRowHeight = 32;
    constexpr int kOptionHeight = 25;
    constexpr int kOptionGap = 4;
    constexpr int kOptionsLeft = 144;
    constexpr int kOptionsWidth = kWindowWidth - kMargin - kOptionsLeft;
    constexpr int kHintTop = kRowsTop + kRowCount * kRowHeight + 9;
    constexpr int kHintHeight = 30;
    constexpr int kDoneTop = kHintTop + kHintHeight + 5;
    constexpr int kDoneWidth = 110;
    constexpr int kDoneHeight = 28;
    constexpr int kWindowHeight = kDoneTop + kDoneHeight + 17;

    constexpr int kTextFont = 101;
    constexpr int kTitleFont = 103;

    // Something that can be tapped: an option of a row, or the button that
    // closes the screen.
    struct Target {
        int row = -1;
        int option = -1;

        bool operator==(const Target& other) const { return row == other.row && option == other.option; }
        bool operator!=(const Target& other) const { return !(*this == other); }
        explicit operator bool() const { return row != -1; }
    };

    constexpr Target kDone { kRowCount, 0 };

    Rect targetRect(const Target& target)
    {
        Rect rect;
        if (target == kDone) {
            rect.left = (kWindowWidth - kDoneWidth) / 2;
            rect.top = kDoneTop;
            rect.right = rect.left + kDoneWidth - 1;
            rect.bottom = rect.top + kDoneHeight - 1;
            return rect;
        }

        const int count = static_cast<int>(kRows[target.row].options.size());
        rect.left = kOptionsLeft + (kOptionsWidth + kOptionGap) * target.option / count;
        rect.right = kOptionsLeft + (kOptionsWidth + kOptionGap) * (target.option + 1) / count - kOptionGap - 1;
        rect.top = kRowsTop + target.row * kRowHeight + (kRowHeight - kOptionHeight) / 2;
        rect.bottom = rect.top + kOptionHeight - 1;
        return rect;
    }

    Target targetAt(int x, int y)
    {
        const auto contains = [&](const Target& target) {
            const Rect rect = targetRect(target);
            return x >= rect.left && x <= rect.right && y >= rect.top && y <= rect.bottom;
        };

        if (contains(kDone)) {
            return kDone;
        }

        for (int row = 0; row < kRowCount; ++row) {
            for (int option = 0; option < static_cast<int>(kRows[row].options.size()); ++option) {
                if (contains({ row, option })) {
                    return { row, option };
                }
            }
        }

        return {};
    }

    Color shade(Color color, int intensity)
    {
        return intensityColorTable[color][intensity];
    }

    // Where a pixel of a plate comes from. The corners have screws in them, and
    // everything in between is repeated back and forth so that it has no seams.
    int plateSource(int position, int size, int sourceSize)
    {
        constexpr int kCorner = 24;
        if (position < kCorner) {
            return position;
        }
        if (position >= size - kCorner) {
            return sourceSize - (size - position);
        }

        const int middle = sourceSize - kCorner * 2;
        const int offset = (position - kCorner) % (middle * 2);
        return kCorner + (offset < middle ? offset : middle * 2 - 1 - offset);
    }

    // Makes the same rusty plate the options menu is made of, only larger.
    void paintPlate(const Buffer2D& dest)
    {
        FrmImage plate;
        if (!plate.lock(FrmId(OBJ_TYPE_INTERFACE, "opbase_help.png")) && !plate.lock(InterfaceFrameId::OptionsBase)) {
            bufferFill2D(dest, shade(COLOR_WHITE, 20));
            bufferDrawRect(dest.data, dest.width, 0, 0, dest.width - 1, dest.height - 1, shade(COLOR_WHITE, 64));
            return;
        }

        const ConstBuffer2D source = plate.getBuffer();
        for (int y = 0; y < dest.height; ++y) {
            const unsigned char* line = source.data + plateSource(y, dest.height, source.height) * source.width;
            for (int x = 0; x < dest.width; ++x) {
                dest.data[y * dest.width + x] = line[plateSource(x, dest.width, source.width)];
            }
        }
    }

    void fillRect(const Buffer2D& dest, const Rect& rect, Color color)
    {
        for (int y = rect.top; y <= rect.bottom; ++y) {
            memset(dest.data + y * dest.width + rect.left, color, rect.right - rect.left + 1);
        }
    }

    // Draws text centered around a point, without leaving the given width.
    void drawCentered(const Buffer2D& dest, int centerX, int centerY, int maxWidth, const char* text, Color color)
    {
        const int width = std::min(fontGetStringWidth(text), maxWidth);
        const int height = fontGetLineHeight();
        const int left = std::clamp(centerX - width / 2, 0, dest.width - width);
        const int top = std::clamp(centerY - height / 2, 0, dest.height - height);
        fontDrawText(dest.data + top * dest.width + left, text, width, dest.width, color);
    }

    // A dark key set into the plate.
    void drawKey(const Buffer2D& dest, const Rect& rect, bool lit, bool hovered)
    {
        fillRect(dest, rect, lit ? shade(COLOR_LIGHT_YELLOW, 40) : shade(COLOR_WHITE, hovered ? 28 : 12));

        const Color shadow = shade(COLOR_WHITE, 4);
        const Color edge = lit ? shade(COLOR_LIGHT_YELLOW, 104) : shade(COLOR_WHITE, hovered ? 88 : 48);
        bufferDrawRectShadowed(dest.data, dest.width, rect.left, rect.top, rect.right, rect.bottom,
            lit || hovered ? edge : shadow, edge);
    }

    // The lamp makes it obvious which option is on, whatever the colors are.
    void drawLamp(const Buffer2D& dest, int centerX, int centerY, bool lit)
    {
        for (int y = -3; y <= 3; ++y) {
            for (int x = -3; x <= 3; ++x) {
                const int distance = x * x + y * y;
                if (distance > 10) {
                    continue;
                }

                Color color;
                if (distance > 5) {
                    color = shade(COLOR_WHITE, lit ? 24 : 40);
                } else if (lit) {
                    color = distance <= 1 ? shade(COLOR_GREEN, 176) : COLOR_LIGHT_GREEN_3;
                } else {
                    color = shade(COLOR_WHITE, 8);
                }
                dest.data[(centerY + y) * dest.width + centerX + x] = color;
            }
        }
    }

    bool needsRestart()
    {
        const IpadScreen resolution = screenGetIpadResolution();
        return resolution.isValid() && (resolution.width != screenGetWidth() || resolution.height != screenGetHeight());
    }

    // What to say at the bottom of the screen.
    void describe(char* text, size_t size, int row, bool welcome)
    {
        if (needsRestart()) {
            snprintf(text, size, "Close the game and open it again to see the new picture.");
            return;
        }

        if (row == kRowScreen) {
            const int screenSize = ipadScreenGetSize(pencilBridgeGetScreen());
            if (screenSize != kIpadScreenSizeAuto) {
                snprintf(text, size, "%s This one is a %d-inch iPad Pro.", kRows[row].hint, screenSize);
                return;
            }
        }

        if (row >= 0 && row < kRowCount) {
            snprintf(text, size, "%s", kRows[row].hint);
        } else if (welcome) {
            snprintf(text, size, "Which hand do you hold Pencil in? You can change this later in the main menu and in the options.");
        } else {
            text[0] = '\0';
        }
    }

    void drawHint(const Buffer2D& dest, const char* text, Color color)
    {
        short breakpoints[WORD_WRAP_MAX_COUNT];
        short count;
        if (*text == '\0' || wordWrap(text, kWindowWidth - kMargin * 2, breakpoints, &count) != 0) {
            return;
        }

        const int lines = std::min(count - 1, kHintHeight / std::max(fontGetLineHeight(), 1));
        const int top = kHintTop + (kHintHeight - lines * fontGetLineHeight()) / 2;
        for (int line = 0; line < lines; ++line) {
            char buffer[160];
            const int length = std::min<int>(breakpoints[line + 1] - breakpoints[line], sizeof(buffer) - 1);
            memcpy(buffer, text + breakpoints[line], length);
            buffer[length] = '\0';
            drawCentered(dest, kWindowWidth / 2, top + line * fontGetLineHeight() + fontGetLineHeight() / 2,
                kWindowWidth - kMargin * 2, buffer, color);
        }
    }

    void paint(const Buffer2D& dest, const Buffer2D& plate, const Target& hovered, const Target& pressed, int describedRow, bool welcome)
    {
        blitBuffer2D(plate, dest);

        const Color bright = shade(COLOR_LIGHT_YELLOW, 120);
        const Color dim = shade(COLOR_LIGHT_YELLOW, 92);

        {
            const ScopedFont font(kTitleFont);
            drawCentered(dest, kWindowWidth / 2, kTitleTop + fontGetLineHeight() / 2, kWindowWidth - kMargin * 2,
                welcome ? "WELCOME" : "PENCIL AND IPAD", bright);
            drawKey(dest, targetRect(kDone), false, hovered == kDone);
            drawCentered(dest, kWindowWidth / 2, kDoneTop + kDoneHeight / 2 + 1, kDoneWidth - 8, "DONE",
                hovered == kDone ? bright : dim);
        }

        const ScopedFont font(kTextFont);
        for (int row = 0; row < kRowCount; ++row) {
            const int centerY = kRowsTop + row * kRowHeight + kRowHeight / 2;
            const int labelTop = centerY - fontGetLineHeight() / 2;
            fontDrawText(dest.data + labelTop * dest.width + kMargin, kRows[row].label, kOptionsLeft - kMargin - 4, dest.width, bright);

            const int current = kRows[row].get();
            for (int option = 0; option < static_cast<int>(kRows[row].options.size()); ++option) {
                const Target target { row, option };
                const bool lit = option == current;
                const Rect rect = targetRect(target);
                drawKey(dest, rect, lit, hovered == target || pressed == target);
                drawLamp(dest, rect.left + 9, centerY, lit);
                drawCentered(dest, (rect.left + rect.right) / 2 + 6, centerY, rect.right - rect.left - 20,
                    kRows[row].options[option], lit ? bright : dim);
            }
        }

        char hint[160];
        describe(hint, sizeof(hint), describedRow, welcome);
        drawHint(dest, hint, needsRestart() ? COLOR_AMBER : shade(COLOR_LIGHT_YELLOW, 108));
    }

    void run(bool welcome)
    {
        const int left = (screenGetWidth() - kWindowWidth) / 2;
        const int top = (screenGetHeight() - kWindowHeight) / 2;
        const int win = windowCreate(left, top, kWindowWidth, kWindowHeight, COLOR_BLACK, WINDOW_MODAL | WINDOW_MOVE_ON_TOP | WINDOW_HIDDEN);
        if (win == -1) {
            return;
        }

        std::vector<unsigned char> plateData(kWindowWidth * kWindowHeight);
        const Buffer2D plate(plateData.data(), kWindowWidth, kWindowHeight);
        paintPlate(plate);

        const Buffer2D dest(windowGetBuffer(win), kWindowWidth, kWindowHeight);
        Target hovered;
        Target pressed;
        int describedRow = welcome ? -1 : kRowHand;
        paint(dest, plate, hovered, pressed, describedRow, welcome);
        windowShow(win);

        // The cursor is in the middle of the screen when the game starts. Nobody
        // is pointing at anything until it moves.
        int startX;
        int startY;
        mouseGetPosition(&startX, &startY);
        bool pointing = false;

        while (_game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE) {
            const int keyCode = inputGetInput();
            if (keyCode == KEY_ESCAPE || keyCode == KEY_RETURN || keyCode == KEY_UPPERCASE_D || keyCode == KEY_LOWERCASE_D) {
                break;
            }

            int mouseX;
            int mouseY;
            mouseGetPosition(&mouseX, &mouseY);

            const MouseButtonEvent event = mouseGetEvent();
            pointing |= mouseX != startX || mouseY != startY || event != MouseButtonEvent::None;
            const Target target = pointing ? targetAt(mouseX - left, mouseY - top) : Target {};
            const Target oldPressed = pressed;
            bool changed = false;
            bool done = false;

            if ((event & MouseButtonEvent::LeftButtonDownRepeat) == MouseButtonEvent::LeftButtonDown) {
                pressed = target;
                if (target) {
                    soundPlayFile("ib1p1xx1");
                }
            } else if ((event & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
                // Sliding off before letting go is a way to change one's mind.
                if (pressed && pressed == target) {
                    if (target == kDone) {
                        done = true;
                    } else {
                        kRows[target.row].set(target.option);
                    }
                    changed = true;
                }
                pressed = {};
            }

            if (done) {
                break;
            }

            if (target != hovered || pressed != oldPressed || changed) {
                if (target != hovered && target) {
                    pencilPlayHaptic(SDL_GetTicks());
                }
                hovered = target;
                if (target && target != kDone) {
                    describedRow = target.row;
                }
                paint(dest, plate, hovered, pressed, describedRow, welcome);
                windowRefresh(win);
            }

            scheduler.finishUpdate();
        }

        windowDestroy(win);
    }

} // namespace

bool pencilOptionsAreAvailable()
{
#if __APPLE__ && TARGET_OS_IOS
    return true;
#else
    return settings.pencil.simulate_with_mouse;
#endif
}

void pencilOptionsOpen()
{
    run(false);
    settingsSave();
}

void pencilOptionsWelcome()
{
    if (settings.ipad.setup_done || !pencilOptionsAreAvailable()) {
        return;
    }

    run(true);
    settings.ipad.setup_done = true;
    settingsSave();
}

int pencilOptionsCreateButton(int win, int x, int y, int mouseDownEventCode, int mouseUpEventCode)
{
    // The window keeps pointers to these for as long as the button exists.
    static unsigned char normal[kPencilOptionsButtonWidth * kPencilOptionsButtonHeight];
    static unsigned char pressed[kPencilOptionsButtonWidth * kPencilOptionsButtonHeight];

    const ScopedFont font(kTextFont);
    for (const bool down : { false, true }) {
        const Buffer2D image(down ? pressed : normal, kPencilOptionsButtonWidth, kPencilOptionsButtonHeight);
        drawKey(image, { 0, 0, image.width - 1, image.height - 1 }, down, false);
        drawCentered(image, image.width / 2, image.height / 2, image.width - 8, "PENCIL",
            shade(COLOR_LIGHT_YELLOW, down ? 120 : 88));
    }

    return buttonCreate(win, x, y, kPencilOptionsButtonWidth, kPencilOptionsButtonHeight,
        -1, -1, mouseDownEventCode, mouseUpEventCode, normal, pressed, nullptr, BUTTON_FLAG_NONE);
}

} // namespace fallout
