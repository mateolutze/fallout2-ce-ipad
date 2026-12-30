#include "pencil_wheel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdio.h>
#include <string.h>

#include <SDL.h>

#include "color.h"
#include "combat.h"
#include "game.h"
#include "game_mouse.h"
#include "game_sound.h"
#include "input.h"
#include "interface.h"
#include "item.h"
#include "kb.h"
#include "map.h"
#include "mouse.h"
#include "object.h"
#include "pencil.h"
#include "scheduler.h"
#include "settings.h"
#include "svga.h"
#include "text_font.h"
#include "window_manager.h"

namespace fallout {

namespace {

    constexpr double kPi = 3.14159265358979323846;

    constexpr int kDiameter = kPencilWheelRadius * 2 + 1;
    constexpr int kLabelRadius = 57;

    // The hand holding Pencil covers what is below the tip, so the description
    // of the current action goes above the wheel.
    constexpr int kCaptionHeight = 15;
    constexpr int kCaptionGap = 3;

    constexpr int kWindowWidth = kDiameter;
    constexpr int kWindowHeight = kCaptionHeight + kCaptionGap + kDiameter;
    constexpr int kCenterX = kPencilWheelRadius;
    constexpr int kCenterY = kCaptionHeight + kCaptionGap + kPencilWheelRadius;

    constexpr int kFont = 101;

    // Letting go of a squeeze sooner than this leaves the wheel open.
    constexpr unsigned int kHoldMs = 250;

    // How far Pencil has to move while squeezed before letting go counts as a
    // choice. Squeezing alone shifts the tip a little.
    constexpr int kHoldDistance = 12;

    enum class WheelAction {
        Move,
        Attack,
        AttackMode,
        SwapHands,
        PipBoy,
        EndTurn,
        Inventory,
        Skills,
        Use,
    };

    struct WheelItem {
        WheelAction action;
        const char* label;
        char caption[48];
        bool enabled;
        bool current;
    };

    using WheelItems = std::array<WheelItem, kPencilWheelItemCount>;

    WheelItem makeItem(WheelAction action, const char* label, const char* caption, bool enabled = true, bool current = false)
    {
        WheelItem item { action, label, {}, enabled, current };
        snprintf(item.caption, sizeof(item.caption), "%s", caption);
        return item;
    }

    WheelItem makeAttackItem(bool enabled, bool current)
    {
        Object* weapon = nullptr;
        interfaceGetActiveItem(&weapon);

        if (weapon != nullptr && itemGetType(weapon) != ITEM_TYPE_WEAPON) {
            WheelItem item = makeItem(WheelAction::Attack, "ITEM", "", enabled, current);
            snprintf(item.caption, sizeof(item.caption), "Use %s", objectGetName(weapon));
            return item;
        }

        WheelItem item = makeItem(WheelAction::Attack, "ATTACK", "Attack", enabled, current);
        const char* name = weapon != nullptr ? objectGetName(weapon) : "unarmed";

        HitMode hitMode;
        bool aiming;
        if (gDude != nullptr && interfaceGetCurrentHitMode(&hitMode, &aiming) == 0) {
            snprintf(item.caption, sizeof(item.caption), "%s, %d AP", name, itemGetActionPointCost(gDude, hitMode, aiming));
        } else {
            // The weapon is set to reload.
            snprintf(item.caption, sizeof(item.caption), "%s, reload", name);
        }
        return item;
    }

    WheelItems makeItems()
    {
        const GameMouseMode mode = gameMouseGetMode();
        const bool barEnabled = interfaceBarEnabled();

        // Clockwise from the top. The right hand covers what is to the right and
        // below, so that is where the things go that are needed the least, or
        // that Pencil has another way to do.
        WheelItems items = {
            makeItem(WheelAction::Move, "MOVE", "Walk or run", true, mode == GAME_MOUSE_MODE_MOVE),
            makeAttackItem(barEnabled, mode == GAME_MOUSE_MODE_CROSSHAIR || mode == GAME_MOUSE_MODE_USE_CROSSHAIR),
            makeItem(WheelAction::AttackMode, "MODE", "Change attack mode", barEnabled),
            makeItem(WheelAction::SwapHands, "SWAP", "Switch to other hand", barEnabled),
            makeItem(WheelAction::Skills, "SKILLS", "Use a skill", barEnabled),
            makeItem(WheelAction::Inventory, "ITEMS", "Open inventory", barEnabled),
            isInCombat()
                ? makeItem(WheelAction::EndTurn, "END", "End turn")
                : makeItem(WheelAction::PipBoy, "PIP", "Open Pip-Boy", barEnabled),
            makeItem(WheelAction::Use, "USE", "Use, talk, take, look", true, mode == GAME_MOUSE_MODE_ARROW),
        };

        if (settings.pencil.left_handed) {
            // The first one stays at the top, the rest trades sides.
            std::reverse(items.begin() + 1, items.end());
        }

        return items;
    }

    void performAction(WheelAction action)
    {
        // Everything except changing the cursor goes through the same events as
        // the buttons of the interface bar, so it follows the same rules.
        switch (action) {
        case WheelAction::Move:
            gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
            break;
        case WheelAction::Use:
            gameMouseSetMode(GAME_MOUSE_MODE_ARROW);
            break;
        case WheelAction::Attack:
            enqueueInputEvent(-20);
            break;
        case WheelAction::AttackMode:
            enqueueInputEvent(KEY_LOWERCASE_N);
            break;
        case WheelAction::SwapHands:
            enqueueInputEvent(KEY_LOWERCASE_B);
            break;
        case WheelAction::PipBoy:
            enqueueInputEvent(KEY_LOWERCASE_P);
            break;
        case WheelAction::EndTurn:
            enqueueInputEvent(KEY_SPACE);
            break;
        case WheelAction::Inventory:
            enqueueInputEvent(KEY_LOWERCASE_I);
            break;
        case WheelAction::Skills:
            enqueueInputEvent(KEY_LOWERCASE_S);
            break;
        }
    }

    // The window is transparent wherever it contains color 0.
    Color opaque(Color color)
    {
        return color != COLOR_FIRST ? color : COLOR_DARK_GREY_3;
    }

    Color shade(Color color, int intensity)
    {
        return opaque(intensityColorTable[color][intensity]);
    }

    enum : signed char {
        kPixelClear = -1,
        kPixelHub = -2,
        kPixelHubEdge = -3,
    };

    struct WheelPixel {
        signed char item = kPixelClear;
        bool edge = false;
    };

    // Which item every pixel belongs to. Does not change, so it is only worked
    // out once.
    const std::array<WheelPixel, kDiameter * kDiameter>& wheelShape()
    {
        static const auto shape = []() {
            std::array<WheelPixel, kDiameter * kDiameter> pixels;
            for (int y = 0; y < kDiameter; ++y) {
                for (int x = 0; x < kDiameter; ++x) {
                    const int dx = x - kPencilWheelRadius;
                    const int dy = y - kPencilWheelRadius;
                    const double radius = std::hypot(dx, dy);
                    WheelPixel& pixel = pixels[y * kDiameter + x];

                    if (radius < kPencilWheelHubRadius - 3) {
                        pixel.item = radius >= kPencilWheelHubRadius - 4.2 ? kPixelHubEdge : kPixelHub;
                        continue;
                    }

                    const int item = pencilWheelItemAt(dx, dy);
                    if (item == -1) {
                        continue;
                    }

                    // Distance to the straight sides of the item.
                    const double span = 2.0 * kPi / kPencilWheelItemCount;
                    double angle = std::atan2(dx, -dy) - item * span;
                    if (angle < -kPi) {
                        angle += 2.0 * kPi;
                    }
                    const double side = radius * std::sin(span / 2.0 - std::abs(angle));
                    if (side < 1.0) {
                        continue;
                    }

                    pixel.item = static_cast<signed char>(item);
                    pixel.edge = side < 2.0 || radius < kPencilWheelHubRadius + 1.0 || radius > kPencilWheelRadius - 1.0;
                }
            }
            return pixels;
        }();
        return shape;
    }

    void drawCentered(unsigned char* buffer, int x, int y, int maxWidth, const char* text, Color color)
    {
        const int width = std::min(fontGetStringWidth(text), maxWidth);
        const int left = std::clamp(x - width / 2, 0, kWindowWidth - width);
        const int top = std::clamp(y - fontGetLineHeight() / 2, 0, kWindowHeight - fontGetLineHeight());
        fontDrawText(buffer + top * kWindowWidth + left, text, width, kWindowWidth, color);
    }

    void paintWheel(int win, const WheelItems& items, int highlighted)
    {
        unsigned char* buffer = windowGetBuffer(win);
        if (buffer == nullptr) {
            return;
        }

        memset(buffer, COLOR_FIRST, kWindowWidth * kWindowHeight);

        const Color panel = shade(COLOR_WHITE, 14);
        const Color panelEdge = shade(COLOR_WHITE, 48);
        const Color highlight = shade(COLOR_LIGHT_YELLOW, 40);
        const Color highlightEdge = shade(COLOR_LIGHT_YELLOW, 112);

        const auto& shape = wheelShape();
        unsigned char* wheel = buffer + (kWindowHeight - kDiameter) * kWindowWidth;
        for (int index = 0; index < kDiameter * kDiameter; ++index) {
            const WheelPixel& pixel = shape[index];
            switch (pixel.item) {
            case kPixelClear:
                break;
            case kPixelHub:
                wheel[index] = panel;
                break;
            case kPixelHubEdge:
                wheel[index] = panelEdge;
                break;
            default:
                if (pixel.item == highlighted) {
                    wheel[index] = pixel.edge ? highlightEdge : highlight;
                } else {
                    wheel[index] = pixel.edge ? panelEdge : panel;
                }
                break;
            }
        }

        const ScopedFont font(kFont);

        for (int index = 0; index < kPencilWheelItemCount; ++index) {
            const WheelItem& item = items[index];
            const double angle = index * 2.0 * kPi / kPencilWheelItemCount;
            const int x = kCenterX + static_cast<int>(std::lround(std::sin(angle) * kLabelRadius));
            const int y = kCenterY - static_cast<int>(std::lround(std::cos(angle) * kLabelRadius));

            Color color;
            if (!item.enabled) {
                color = shade(COLOR_WHITE, 56);
            } else if (index == highlighted) {
                color = opaque(COLOR_WHITE);
            } else if (item.current) {
                color = opaque(COLOR_LIGHT_GREEN_3);
            } else {
                color = shade(COLOR_LIGHT_YELLOW, 104);
            }
            drawCentered(buffer, x, y, kWindowWidth, item.label, color);
        }

        // Two short lines make a cross that says "close".
        const Color cross = highlighted == -1 ? shade(COLOR_LIGHT_YELLOW, 104) : panelEdge;
        for (int offset = -4; offset <= 4; ++offset) {
            for (int thickness = 0; thickness < 2; ++thickness) {
                buffer[(kCenterY + offset) * kWindowWidth + kCenterX + offset + thickness] = cross;
                buffer[(kCenterY - offset) * kWindowWidth + kCenterX + offset + thickness] = cross;
            }
        }

        if (highlighted != -1) {
            const char* caption = items[highlighted].caption;
            const int width = std::min(fontGetStringWidth(caption) + 8, kWindowWidth);
            const int left = (kWindowWidth - width) / 2;
            for (int y = 0; y < kCaptionHeight; ++y) {
                memset(buffer + y * kWindowWidth + left, y == 0 || y == kCaptionHeight - 1 ? panelEdge : panel, width);
                buffer[y * kWindowWidth + left] = panelEdge;
                buffer[y * kWindowWidth + left + width - 1] = panelEdge;
            }
            drawCentered(buffer, kWindowWidth / 2, kCaptionHeight / 2 + 1, kWindowWidth - 6, caption,
                items[highlighted].enabled ? shade(COLOR_LIGHT_YELLOW, 104) : shade(COLOR_WHITE, 56));
        }
    }

    // Returns the chosen item, or -1.
    int chooseItem(int win, int centerX, int centerY, const WheelItems& items)
    {
        int startX;
        int startY;
        mouseGetPosition(&startX, &startY);

        const unsigned int openedAt = getTicks();
        bool squeezeHeld = pencilSqueezeIsHeld();
        bool pressed = false;
        int highlighted = -1;

        while (_game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE) {
            if (inputGetInput() == KEY_ESCAPE) {
                return -1;
            }

            int mouseX;
            int mouseY;
            mouseGetPosition(&mouseX, &mouseY);

            const int item = pencilWheelItemAt(mouseX - centerX, mouseY - centerY);
            if (item != highlighted) {
                highlighted = item;
                paintWheel(win, items, highlighted);
                windowRefresh(win);
                if (highlighted != -1 && items[highlighted].enabled) {
                    pencilPlayHaptic(SDL_GetTicks());
                }
            }

            const int choice = highlighted != -1 && items[highlighted].enabled ? highlighted : -1;
            const MouseButtonEvent event = mouseGetEvent();

            if ((event & MouseButtonEvent::LeftButtonDownRepeat) == MouseButtonEvent::LeftButtonDown) {
                pressed = true;
            } else if ((event & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None && pressed) {
                // Tapping something that is not available right now is not a
                // reason to close the wheel.
                if (choice != -1 || highlighted == -1) {
                    return choice;
                }
                pressed = false;
            } else if ((event & MouseButtonEvent::RightButtonDownRepeat) == MouseButtonEvent::RightButtonDown) {
                return -1;
            }

            const bool stillHeld = pencilSqueezeIsHeld();
            if (squeezeHeld && !stillHeld
                && choice != -1
                && getTicksSince(openedAt) >= kHoldMs
                && std::hypot(mouseX - startX, mouseY - startY) >= kHoldDistance) {
                return choice;
            }
            squeezeHeld = stillHeld;

            scheduler.finishUpdate();
        }

        return -1;
    }

} // namespace

int pencilWheelItemAt(int dx, int dy)
{
    const int distanceSquared = dx * dx + dy * dy;
    if (distanceSquared < kPencilWheelHubRadius * kPencilWheelHubRadius
        || distanceSquared > kPencilWheelRadius * kPencilWheelRadius) {
        return -1;
    }

    const double turn = std::atan2(dx, -dy) / (2.0 * kPi);
    return static_cast<int>(std::floor(turn * kPencilWheelItemCount + 0.5) + kPencilWheelItemCount) % kPencilWheelItemCount;
}

void pencilWheelOpen(int x, int y)
{
    const int left = std::clamp(x - kCenterX, _scr_size.left, std::max(_scr_size.left, _scr_size.right - kWindowWidth + 1));
    const int top = std::clamp(y - kCenterY, _scr_size.top, std::max(_scr_size.top, _scr_size.bottom - kWindowHeight + 1));

    const int win = windowCreate(left, top, kWindowWidth, kWindowHeight, COLOR_FIRST, WINDOW_MODAL | WINDOW_MOVE_ON_TOP | WINDOW_TRANSPARENT | WINDOW_HIDDEN);
    if (win == -1) {
        // The same thing the right mouse button does.
        gameMouseCycleMode();
        return;
    }

    gameMouseObjectsHide();
    gameMouseSetCursor(MOUSE_CURSOR_ARROW);
    const bool isoWasEnabled = isoDisable();
    soundPlayFile("ib1p1xx1");

    const WheelItems items = makeItems();
    paintWheel(win, items, -1);
    windowShow(win);

    const int choice = chooseItem(win, left + kCenterX, top + kCenterY, items);

    windowDestroy(win);
    if (isoWasEnabled) {
        isoEnable();
    }
    gameMouseSetCursor(MOUSE_CURSOR_ARROW);

    if (choice != -1) {
        performAction(items[choice].action);
    }
}

} // namespace fallout
