#include "pencil_bridge.h"

#import <UIKit/UIGestureRecognizerSubclass.h>
#import <UIKit/UIKit.h>

#include <SDL.h>
#include <SDL_syswm.h>

#include "../../debug.h"
#include "../../pencil.h"
#include "../../settings.h"
#include "../../svga.h"

using namespace fallout;

// Leaves a note in debug.log when something works for the first time. It is the
// only way to find out what Pencil does on the iPad of somebody else.
#define NOTE_ONCE(...)               \
    do {                             \
        static bool noted = false;   \
        if (!noted) {                \
            noted = true;            \
            debugPrint(__VA_ARGS__); \
        }                            \
    } while (false)

// Reports the tip of Pencil. It claims the touch right away, so SDL never gets
// to see it and does not mistake it for a finger.
@interface FalloutPencilTipRecognizer : UIGestureRecognizer
@end

@implementation FalloutPencilTipRecognizer {
    UITouch* _tip;
}

- (void)report:(PencilTipPhase)phase
{
    const CGPoint point = [_tip preciseLocationInView:self.view];
    float x;
    float y;
    if (screenWindowToLogical(static_cast<float>(point.x), static_cast<float>(point.y), &x, &y)) {
        NOTE_ONCE("Pencil: first touch, at %.1f, %.1f in the window and %.1f, %.1f in the game.\n", point.x, point.y, x, y);
        pencilHandleTip(phase, x, y, SDL_GetTicks());
    }
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    if (_tip != nil) {
        // There is only one Pencil, but better safe than sorry.
        for (UITouch* touch in touches) {
            [self ignoreTouch:touch forEvent:event];
        }
        return;
    }

    _tip = touches.anyObject;
    [self report:PencilTipPhase::Began];
    self.state = UIGestureRecognizerStateBegan;
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    if (_tip != nil && [touches containsObject:_tip]) {
        [self report:PencilTipPhase::Moved];
        self.state = UIGestureRecognizerStateChanged;
    }
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    if (_tip != nil && [touches containsObject:_tip]) {
        [self report:PencilTipPhase::Ended];
        _tip = nil;
        self.state = UIGestureRecognizerStateEnded;
    }
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    if (_tip != nil && [touches containsObject:_tip]) {
        [self report:PencilTipPhase::Cancelled];
        _tip = nil;
        self.state = UIGestureRecognizerStateCancelled;
    }
}

- (void)reset
{
    [super reset];

    if (_tip != nil) {
        [self report:PencilTipPhase::Cancelled];
        _tip = nil;
    }
}

// Hovering is recognized separately and should not get in the way, and no
// other gesture should take the tip away.
- (BOOL)canPreventGestureRecognizer:(UIGestureRecognizer*)preventedGestureRecognizer
{
    return NO;
}

- (BOOL)canBePreventedByGestureRecognizer:(UIGestureRecognizer*)preventingGestureRecognizer
{
    return NO;
}

@end

@interface FalloutPencilBridge : NSObject <UIPencilInteractionDelegate>
@end

@implementation FalloutPencilBridge {
    __weak UIView* _view;
    CGSize _viewSize;
    double _steadiness;

    FalloutPencilTipRecognizer* _tipRecognizer;
    UIHoverGestureRecognizer* _hoverRecognizer;
    UIPencilInteraction* _interaction;
    UICanvasFeedbackGenerator* _feedback;

    CGPoint _lastPoint;
    BOOL _squeezing;
}

+ (FalloutPencilBridge*)shared
{
    static FalloutPencilBridge* bridge = [[FalloutPencilBridge alloc] init];
    return bridge;
}

- (void)attachToView:(UIView*)view
{
    if (view == _view) {
        return;
    }

    [self detach];

    if (view == nil) {
        return;
    }

    NSArray<NSNumber*>* pencilOnly = @[ @(UITouchTypePencil) ];

    _tipRecognizer = [[FalloutPencilTipRecognizer alloc] initWithTarget:nil action:nil];
    _tipRecognizer.allowedTouchTypes = pencilOnly;
    _tipRecognizer.cancelsTouchesInView = YES;
    _tipRecognizer.delaysTouchesBegan = YES;
    [view addGestureRecognizer:_tipRecognizer];

    _hoverRecognizer = [[UIHoverGestureRecognizer alloc] initWithTarget:self action:@selector(hover:)];
    _hoverRecognizer.allowedTouchTypes = pencilOnly;
    [view addGestureRecognizer:_hoverRecognizer];

    _interaction = [[UIPencilInteraction alloc] initWithDelegate:self];
    [view addInteraction:_interaction];

    _feedback = [UICanvasFeedbackGenerator feedbackGeneratorForView:view];

    _view = view;
    _viewSize = CGSizeZero;
}

- (void)detach
{
    UIView* view = _view;
    if (view != nil) {
        [view removeGestureRecognizer:_tipRecognizer];
        [view removeGestureRecognizer:_hoverRecognizer];
        [view removeInteraction:_interaction];
    }

    _view = nil;
    _tipRecognizer = nil;
    _hoverRecognizer = nil;
    _interaction = nil;
    _feedback = nil;
    _squeezing = NO;

    pencilReset();
}

- (void)configure
{
    UIView* view = _view;
    const double steadiness = settings.pencil.hover_steadiness;
    if (view == nil || (CGSizeEqualToSize(view.bounds.size, _viewSize) && steadiness == _steadiness)) {
        return;
    }

    _viewSize = view.bounds.size;
    _steadiness = steadiness;
    pencilConfigure(screenGetPixelsPerPoint(), static_cast<float>(steadiness));

    const IpadScreen screen = pencilBridgeGetScreen();
    debugPrint("Pencil: ready. The screen has %d x %d pixels, the window %.1f x %.1f points, the game %d x %d pixels.\n",
        screen.width, screen.height, _viewSize.width, _viewSize.height, screenGetWidth(), screenGetHeight());
}

- (void)hover:(UIHoverGestureRecognizer*)recognizer
{
    switch (recognizer.state) {
    case UIGestureRecognizerStateBegan:
    case UIGestureRecognizerStateChanged: {
        _lastPoint = [recognizer locationInView:recognizer.view];
        float x;
        float y;
        if (screenWindowToLogical(static_cast<float>(_lastPoint.x), static_cast<float>(_lastPoint.y), &x, &y)) {
            NOTE_ONCE("Pencil: first hover, at %.1f, %.1f in the window and %.1f, %.1f in the game.\n", _lastPoint.x, _lastPoint.y, x, y);
            pencilHandleHover(x, y, SDL_GetTicks());
        }
        break;
    }
    default:
        pencilHandleHoverEnd(SDL_GetTicks());
        break;
    }
}

- (void)pencilInteraction:(UIPencilInteraction*)interaction didReceiveSqueeze:(UIPencilInteractionSqueeze*)squeeze
{
    NOTE_ONCE("Pencil: first squeeze, phase %d, preferred action %d.\n", static_cast<int>(squeeze.phase), static_cast<int>(UIPencilInteraction.preferredSqueezeAction));

    // The player has turned squeezing off in Settings.
    if (UIPencilInteraction.preferredSqueezeAction == UIPencilPreferredActionIgnore) {
        return;
    }

    switch (squeeze.phase) {
    case UIPencilInteractionPhaseBegan:
        _squeezing = YES;
        pencilHandleSqueeze(true, SDL_GetTicks());
        break;
    case UIPencilInteractionPhaseChanged:
        break;
    case UIPencilInteractionPhaseEnded:
        // A squeeze can also be reported all at once when it is over.
        if (!_squeezing) {
            pencilHandleSqueeze(true, SDL_GetTicks());
        }
        _squeezing = NO;
        pencilHandleSqueeze(false, SDL_GetTicks());
        break;
    case UIPencilInteractionPhaseCancelled:
        _squeezing = NO;
        pencilHandleSqueeze(false, SDL_GetTicks());
        break;
    }
}

- (void)pencilInteraction:(UIPencilInteraction*)interaction didReceiveTap:(UIPencilInteractionTap*)tap
{
    NOTE_ONCE("Pencil: first double tap, preferred action %d.\n", static_cast<int>(UIPencilInteraction.preferredTapAction));

    if (UIPencilInteraction.preferredTapAction != UIPencilPreferredActionIgnore) {
        pencilHandleDoubleTap(SDL_GetTicks());
    }
}

- (void)playHaptic
{
    if (settings.pencil.haptics) {
        [_feedback alignmentOccurredAtLocation:_lastPoint];
    }
}

@end

namespace fallout {

static UIView* pencilBridgeGetView()
{
    if (gSdlWindow == nullptr) {
        return nil;
    }

    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(gSdlWindow, &info) || info.subsystem != SDL_SYSWM_UIKIT) {
        return nil;
    }

    return info.info.uikit.window.rootViewController.view;
}

void pencilBridgeUpdate()
{
    @autoreleasepool {
        FalloutPencilBridge* bridge = [FalloutPencilBridge shared];
        if (!settings.pencil.enabled) {
            [bridge attachToView:nil];
            return;
        }

        static bool hapticsAreSet = false;
        if (!hapticsAreSet) {
            hapticsAreSet = true;
            pencilSetHapticHandler([]() { [[FalloutPencilBridge shared] playHaptic]; });
        }

        [bridge attachToView:pencilBridgeGetView()];
        [bridge configure];
    }
}

IpadScreen pencilBridgeGetScreen()
{
    @autoreleasepool {
        const CGSize size = UIScreen.mainScreen.nativeBounds.size;
        return { static_cast<int>(size.width), static_cast<int>(size.height) };
    }
}

} // namespace fallout
