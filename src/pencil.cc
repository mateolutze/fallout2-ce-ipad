#include "pencil.h"

#include <algorithm>
#include <cmath>
#include <deque>

namespace fallout {

namespace {

    // Distances are in screen points. One point is about 0.19 mm on an iPad.

    // A hand holding Pencil above the screen is never still, but the game only
    // shows hover information once the cursor has stopped. The cursor therefore
    // trails the tip on a short leash, and stays put until the leash is taut.
    constexpr float kHoverLeash = 5.0f;

    // A tap this close to where the cursor was hovering hits what the cursor
    // was showing, rather than whatever is right next to it.
    constexpr float kHoverTapMargin = 3.0f;

    // Pressing the tip down wobbles it. Anything shorter than this is not a drag.
    constexpr float kTipSlop = 4.0f;

    // Hover speeds, in points per millisecond, between which the leash gets
    // shorter. Quick movement follows the tip exactly.
    constexpr float kSlowHover = 0.15f;
    constexpr float kFastHover = 0.6f;
    constexpr float kHoverSpeedSmoothingMs = 40.0f;

    // Hover samples further apart than this are not the same movement.
    constexpr unsigned int kHoverGapMs = 250;

    // The game stopped listening for this long (loading, a long animation), so
    // taps made in the meantime were aimed at something that is gone.
    constexpr unsigned int kStallMs = 500;

    // The window manager only accepts a press on a button it has already seen
    // under a resting cursor. It takes one update to leave the old button and
    // another one to enter the new one.
    constexpr int kSettleFrames = 2;

    // A Pencil in a hand always moves a little. When it has not for this long,
    // it is gone and the system forgot to mention it.
    constexpr unsigned int kHoverTimeoutMs = 3000;

    constexpr unsigned int kHapticIntervalMs = 60;

    struct Point {
        float x = 0.0f;
        float y = 0.0f;
    };

    float distanceBetween(Point a, Point b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }

    enum class EventType {
        Move,
        Press,
        Release,
        Cancel,
        Squeeze,
        DoubleTap,
    };

    struct Event {
        EventType type;
        Point position;
    };

    // Settings.
    float pixelsPerPoint = 1.0f;
    float steadiness = 1.0f;
    void (*hapticHandler)() = nullptr;

    // What Pencil is doing.
    bool inUse = false;
    bool hovering = false;
    bool tipDown = false;
    bool squeezeHeld = false;
    unsigned int lastNearTime = 0;
    unsigned int lastHapticTime = 0;

    // The current touch.
    bool dragging = false;
    Point touchStart;

    // The game does not know about the current touch, or no longer cares.
    bool touchIgnored = false;

    // The current touch began while the game was not listening.
    bool touchUnheard = false;

    // Where the cursor should be, and how it got there.
    Point cursor;
    Point lastTip;
    float hoverSpeed = 0.0f;
    unsigned int lastHoverTime = 0;
    bool hoverIsFresh = false;

    // What has not been seen by the game yet.
    std::deque<Event> events;

    // What the game has seen.
    bool frameIsValid = false;
    int frameX = 0;
    int frameY = 0;
    bool frameLeftDown = false;
    bool frameRightDown = false;
    int restingFrames = 0;
    unsigned int lastPollTime = 0;
    bool tapSkipped = false;

    float leashLength()
    {
        return kHoverLeash * steadiness * pixelsPerPoint;
    }

    int toPixel(float value)
    {
        return static_cast<int>(std::floor(value));
    }

    void pushEvent(EventType type, Point position)
    {
        cursor = position;

        // Only the latest position matters between two button changes.
        if (type == EventType::Move && !events.empty() && events.back().type == EventType::Move) {
            events.back().position = position;
            return;
        }

        events.push_back({ type, position });
    }

    void followHover(Point tip, unsigned int now)
    {
        const unsigned int elapsed = now - lastHoverTime;
        lastHoverTime = now;

        if (!hoverIsFresh || elapsed > kHoverGapMs) {
            hoverIsFresh = true;
            hoverSpeed = 0.0f;
            lastTip = tip;
            pushEvent(EventType::Move, tip);
            return;
        }

        const float elapsedMs = static_cast<float>(std::max(elapsed, 1u));
        const float speed = distanceBetween(tip, lastTip) / pixelsPerPoint / elapsedMs;
        hoverSpeed += (speed - hoverSpeed) * (1.0f - std::exp(-elapsedMs / kHoverSpeedSmoothingMs));
        lastTip = tip;

        const float haste = std::clamp((hoverSpeed - kSlowHover) / (kFastHover - kSlowHover), 0.0f, 1.0f);
        const float leash = leashLength() * (1.0f - haste);
        const float distance = distanceBetween(tip, cursor);
        if (distance <= leash || distance == 0.0f) {
            return;
        }

        const float step = (distance - leash) / distance;
        pushEvent(EventType::Move, { cursor.x + (tip.x - cursor.x) * step, cursor.y + (tip.y - cursor.y) * step });
    }

    // Forgets events the game did not get to see in time. A button the game
    // already considers pressed still gets its release if `keepPressed` is set.
    void dropStaleEvents(bool keepPressed)
    {
        std::deque<Event> kept;
        bool pressed = keepPressed && frameLeftDown;
        bool droppedPress = false;

        for (const Event& event : events) {
            switch (event.type) {
            case EventType::Move:
                if (pressed) {
                    kept.push_back(event);
                }
                break;
            case EventType::Press:
                droppedPress = true;
                break;
            case EventType::Release:
            case EventType::Cancel:
                if (pressed) {
                    kept.push_back(event);
                    pressed = false;
                } else if (droppedPress) {
                    droppedPress = false;
                    tapSkipped |= event.type == EventType::Release;
                }
                break;
            case EventType::Squeeze:
            case EventType::DoubleTap:
                break;
            }
        }

        // The tip is still down, but the game never heard of it. It should not
        // hear of it being lifted either.
        if (droppedPress && tipDown) {
            touchIgnored = true;
            touchUnheard = true;
        }

        events.swap(kept);
    }

    bool moveFrameTo(Point position)
    {
        const int x = toPixel(position.x);
        const int y = toPixel(position.y);
        if (frameIsValid && x == frameX && y == frameY) {
            return false;
        }

        frameIsValid = true;
        frameX = x;
        frameY = y;
        restingFrames = 0;
        return true;
    }

    void fillFrame(PencilFrame* frame)
    {
        *frame = {};
        frame->x = frameX;
        frame->y = frameY;
        frame->leftDown = frameLeftDown;
        frame->rightDown = frameRightDown;

        if (frameLeftDown || frameRightDown) {
            restingFrames = 0;
        } else {
            ++restingFrames;
        }
    }

} // namespace

void pencilConfigure(float newPixelsPerPoint, float newSteadiness)
{
    if (newPixelsPerPoint > 0.0f) {
        pixelsPerPoint = newPixelsPerPoint;
    }

    steadiness = std::max(newSteadiness, 0.0f);
}

void pencilReset()
{
    if (tipDown && !touchIgnored) {
        pushEvent(EventType::Cancel, cursor);
    }

    hovering = false;
    tipDown = false;
    squeezeHeld = false;
    dragging = false;
    touchIgnored = false;
    touchUnheard = false;
    hoverIsFresh = false;
}

void pencilHandleHover(float x, float y, unsigned int now)
{
    inUse = true;

    // While the tip is down, and at the very moment it is lifted, hover can
    // still report where Pencil was before it touched the screen.
    if (tipDown) {
        return;
    }

    hovering = true;
    lastNearTime = now;
    followHover({ x, y }, now);
}

void pencilHandleHoverEnd(unsigned int now)
{
    if (hovering) {
        hovering = false;
        lastNearTime = now;
    }

    if (!tipDown) {
        // Touching the screen also ends hovering, and the touch wants to know
        // where that was. `lastHoverTime` tells how long ago it was.
        hoverSpeed = 0.0f;
    }
}

void pencilHandleTip(PencilTipPhase phase, float x, float y, unsigned int now)
{
    const Point tip = { x, y };

    inUse = true;
    lastNearTime = now;

    switch (phase) {
    case PencilTipPhase::Began: {
        const bool wasHovering = hoverIsFresh && now - lastHoverTime <= kHoverGapMs;
        const bool sameSpot = wasHovering
            && distanceBetween(tip, cursor) <= leashLength() + kHoverTapMargin * pixelsPerPoint;

        // There is only one tip, so the end of the previous touch got lost.
        if (tipDown && !touchIgnored) {
            pushEvent(EventType::Cancel, cursor);
        }

        tipDown = true;
        dragging = false;
        touchIgnored = false;
        touchUnheard = false;
        touchStart = tip;
        lastTip = tip;
        pushEvent(EventType::Press, sameSpot ? cursor : tip);
        break;
    }
    case PencilTipPhase::Moved:
        if (!tipDown || touchIgnored) {
            break;
        }

        lastTip = tip;
        if (!dragging && distanceBetween(tip, touchStart) > kTipSlop * pixelsPerPoint) {
            dragging = true;
        }

        if (dragging) {
            pushEvent(EventType::Move, tip);
        }
        break;
    case PencilTipPhase::Ended:
    case PencilTipPhase::Cancelled:
        if (!tipDown) {
            break;
        }

        if (!touchIgnored) {
            pushEvent(phase == PencilTipPhase::Ended ? EventType::Release : EventType::Cancel, dragging ? tip : cursor);
        } else if (touchUnheard) {
            tapSkipped |= phase == PencilTipPhase::Ended;
        }

        tipDown = false;
        dragging = false;
        touchIgnored = false;
        touchUnheard = false;

        // Hovering continues from here.
        lastTip = tip;
        lastHoverTime = now;
        hoverSpeed = 0.0f;
        hoverIsFresh = true;
        break;
    }
}

void pencilHandleSqueeze(bool pressed, unsigned int now)
{
    if (!pressed) {
        squeezeHeld = false;
        return;
    }

    inUse = true;
    squeezeHeld = true;

    // Squeezing while drawing a line across the screen is an accident.
    if (!tipDown) {
        lastNearTime = now;
        pushEvent(EventType::Squeeze, cursor);
    }
}

void pencilHandleDoubleTap(unsigned int now)
{
    inUse = true;

    if (!tipDown) {
        lastNearTime = now;
        pushEvent(EventType::DoubleTap, cursor);
    }
}

void pencilSetHapticHandler(void (*handler)())
{
    hapticHandler = handler;
}

void pencilQueueClick(float x, float y, unsigned int now)
{
    if (tipDown) {
        return;
    }

    const Point position = { x, y };
    pushEvent(EventType::Press, position);
    pushEvent(EventType::Release, position);

    lastTip = position;
    lastHoverTime = now;
    hoverIsFresh = false;
}

bool pencilPoll(PencilFrame* frame, unsigned int now)
{
    if (now - lastPollTime > kStallMs) {
        pencilFlush();
    }
    lastPollTime = now;

    if (hovering && now - lastNearTime > kHoverTimeoutMs) {
        hovering = false;
    }

    // A squeeze is a click of the right button, so it is released right away.
    if (frameRightDown) {
        frameRightDown = false;
        fillFrame(frame);

        // The release is still a mouse event, the cursor is not resting yet.
        restingFrames = 0;
        return true;
    }

    bool moved = false;
    while (!events.empty()) {
        const Event event = events.front();

        if (event.type == EventType::Move) {
            events.pop_front();
            moved |= moveFrameTo(event.position);
            continue;
        }

        if (event.type == EventType::Press || event.type == EventType::Squeeze) {
            moveFrameTo(event.position);
            if (restingFrames < kSettleFrames) {
                fillFrame(frame);
                return true;
            }
        }

        events.pop_front();

        switch (event.type) {
        case EventType::Press:
            frameLeftDown = true;
            fillFrame(frame);
            break;
        case EventType::Release:
        case EventType::Cancel:
            moveFrameTo(event.position);
            frameLeftDown = false;
            fillFrame(frame);
            frame->cancelled = event.type == EventType::Cancel;
            restingFrames = 0;
            break;
        case EventType::Squeeze:
            frameRightDown = true;
            fillFrame(frame);
            break;
        case EventType::DoubleTap:
            if (!frameIsValid) {
                moveFrameTo(event.position);
            }
            fillFrame(frame);
            frame->doubleTapped = true;
            break;
        case EventType::Move:
            break;
        }

        return true;
    }

    if (!moved && !frameLeftDown && !pencilIsNear()) {
        // Something else may move the cursor from now on.
        frameIsValid = false;
        restingFrames = 0;
        return false;
    }

    if (!frameIsValid) {
        moveFrameTo(cursor);
    }

    fillFrame(frame);
    return true;
}

void pencilSkip(unsigned int now)
{
    lastPollTime = now;

    if (frameLeftDown && tipDown) {
        touchIgnored = true;
    }

    dropStaleEvents(false);
    frameLeftDown = false;
    frameRightDown = false;
    frameIsValid = false;
    restingFrames = 0;
}

void pencilFlush()
{
    dropStaleEvents(true);

    // Only the clicks are stale. Pencil is still where it is.
    if (frameIsValid && !frameLeftDown) {
        moveFrameTo(cursor);
    }
}

bool pencilTakeSkippedTap()
{
    const bool skipped = tapSkipped;
    tapSkipped = false;
    return skipped;
}

bool pencilIsInUse()
{
    return inUse;
}

bool pencilIsNear()
{
    return hovering || tipDown;
}

bool pencilWasNear(unsigned int withinMs, unsigned int now)
{
    return pencilIsNear() || (inUse && now - lastNearTime <= withinMs);
}

bool pencilTipIsDown()
{
    return tipDown;
}

bool pencilSqueezeIsHeld()
{
    return squeezeHeld;
}

void pencilSyncCursor(int x, int y)
{
    if (pencilIsNear() || !events.empty()) {
        return;
    }

    // Keep the fraction if this is where Pencil has left the cursor.
    if (toPixel(cursor.x) != x || toPixel(cursor.y) != y) {
        cursor = { x + 0.5f, y + 0.5f };
    }
}

bool pencilGetCursor(int* x, int* y)
{
    if (!pencilIsNear() || touchIgnored) {
        return false;
    }

    *x = toPixel(cursor.x);
    *y = toPixel(cursor.y);
    return true;
}

void pencilPlayHaptic(unsigned int now)
{
    if (hapticHandler == nullptr || !pencilIsNear() || now - lastHapticTime < kHapticIntervalMs) {
        return;
    }

    lastHapticTime = now;
    hapticHandler();
}

} // namespace fallout
