#include "launcher.h"

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <atomic>
#include <stdlib.h>
#include <string>
#include <unistd.h>

#include <SDL.h>

#include "../../game_import.h"

using namespace fallout;

@interface FalloutLauncher : UIViewController <UIDocumentPickerDelegate>

- (instancetype)initWithFolder:(NSString*)folder;

// The folder of the game that the player wants to play, once there is one.
@property (nonatomic, readonly) NSString* chosenFolder;

// Presses one of these keys whenever the timer fires. For automated tests.
- (void)pressKeys:(NSString*)keys interval:(NSTimeInterval)interval;

@end

@implementation FalloutLauncher {
    NSString* _folder;

    UILabel* _message;
    UIButton* _falloutButton;
    UIButton* _fallout2Button;
    UIButton* _importButton;
    UIProgressView* _progressView;
    UILabel* _progressLabel;
    UIButton* _stopButton;
    NSTimer* _progressTimer;

    // Shared with the thread that copies files.
    std::atomic<bool> _stopped;
    std::atomic<unsigned long long> _copiedSize;
    std::atomic<unsigned long long> _totalSize;
}

- (instancetype)initWithFolder:(NSString*)folder
{
    self = [super initWithNibName:nil bundle:nil];
    if (self != nil) {
        _folder = [folder copy];
    }
    return self;
}

// MARK: - Appearance

+ (UIColor*)amber
{
    return [UIColor colorWithRed:1.0 green:0.78 blue:0.29 alpha:1.0];
}

- (UILabel*)labelWithSize:(CGFloat)size weight:(UIFontWeight)weight alpha:(CGFloat)alpha
{
    UILabel* label = [[UILabel alloc] init];
    label.font = [UIFont monospacedSystemFontOfSize:size weight:weight];
    label.textColor = [FalloutLauncher.amber colorWithAlphaComponent:alpha];
    label.textAlignment = NSTextAlignmentCenter;
    label.numberOfLines = 0;
    return label;
}

- (UIButton*)buttonWithTitle:(NSString*)title action:(SEL)action
{
    UIButtonConfiguration* configuration = [UIButtonConfiguration filledButtonConfiguration];
    configuration.baseBackgroundColor = [UIColor colorWithRed:0.20 green:0.16 blue:0.09 alpha:1.0];
    configuration.baseForegroundColor = FalloutLauncher.amber;
    configuration.background.strokeColor = [FalloutLauncher.amber colorWithAlphaComponent:0.6];
    configuration.background.strokeWidth = 1.0;
    configuration.cornerStyle = UIButtonConfigurationCornerStyleSmall;
    configuration.contentInsets = NSDirectionalEdgeInsetsMake(16.0, 28.0, 16.0, 28.0);
    configuration.titleTextAttributesTransformer = ^NSDictionary<NSAttributedStringKey, id>*(NSDictionary<NSAttributedStringKey, id>* attributes)
    {
        NSMutableDictionary<NSAttributedStringKey, id>* result = [attributes mutableCopy];
        result[NSFontAttributeName] = [UIFont monospacedSystemFontOfSize:20.0 weight:UIFontWeightSemibold];
        return result;
    };

    UIButton* button = [UIButton buttonWithConfiguration:configuration primaryAction:nil];
    [button setTitle:title forState:UIControlStateNormal];
    [button addTarget:self action:action forControlEvents:UIControlEventTouchUpInside];
    [button.widthAnchor constraintGreaterThanOrEqualToConstant:380.0].active = YES;
    return button;
}

- (void)viewDidLoad
{
    [super viewDidLoad];

    self.view.backgroundColor = [UIColor colorWithRed:0.05 green:0.05 blue:0.04 alpha:1.0];
    self.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;

    UILabel* title = [self labelWithSize:44.0 weight:UIFontWeightHeavy alpha:1.0];
    title.text = @"FALLOUT PENCIL";

    _message = [self labelWithSize:17.0 weight:UIFontWeightRegular alpha:0.9];

    _falloutButton = [self buttonWithTitle:@"Play Fallout" action:@selector(playFallout)];
    _fallout2Button = [self buttonWithTitle:@"Play Fallout 2" action:@selector(playFallout2)];
    _importButton = [self buttonWithTitle:@"Choose Fallout 2 folder" action:@selector(chooseFolder)];

    _progressView = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
    _progressView.progressTintColor = FalloutLauncher.amber;
    [_progressView.widthAnchor constraintEqualToConstant:380.0].active = YES;
    _progressLabel = [self labelWithSize:15.0 weight:UIFontWeightRegular alpha:0.9];
    _stopButton = [self buttonWithTitle:@"Stop" action:@selector(stop)];

    UILabel* notice = [self labelWithSize:12.0 weight:UIFontWeightRegular alpha:0.55];
    notice.text = @"A free fan project. This is a modified version of Fallout 2 Community Edition for Apple Pencil Pro.\n"
                  @"It does not come with the games, and has nothing to do with the companies that own them.";

    UIStackView* stack = [[UIStackView alloc] initWithArrangedSubviews:@[ title, _message, _falloutButton, _fallout2Button, _importButton, _progressView, _progressLabel, _stopButton ]];
    stack.axis = UILayoutConstraintAxisVertical;
    stack.alignment = UIStackViewAlignmentCenter;
    stack.spacing = 18.0;
    [stack setCustomSpacing:28.0 afterView:_message];

    UILayoutGuide* safeArea = self.view.safeAreaLayoutGuide;
    for (UIView* view in @[ stack, notice ]) {
        view.translatesAutoresizingMaskIntoConstraints = NO;
        [self.view addSubview:view];
    }
    [NSLayoutConstraint activateConstraints:@[
        [stack.centerXAnchor constraintEqualToAnchor:safeArea.centerXAnchor],
        [stack.centerYAnchor constraintEqualToAnchor:safeArea.centerYAnchor
                                            constant:-16.0],
        [stack.widthAnchor constraintLessThanOrEqualToConstant:720.0],
        [stack.widthAnchor constraintLessThanOrEqualToAnchor:safeArea.widthAnchor
                                                    constant:-40.0],
        [notice.centerXAnchor constraintEqualToAnchor:safeArea.centerXAnchor],
        [notice.bottomAnchor constraintEqualToAnchor:safeArea.bottomAnchor
                                            constant:-18.0],
        [notice.widthAnchor constraintLessThanOrEqualToAnchor:safeArea.widthAnchor
                                                     constant:-40.0],
    ]];

    [self refreshWithMessage:nil];
}

- (BOOL)prefersStatusBarHidden
{
    return YES;
}

- (UIInterfaceOrientationMask)supportedInterfaceOrientations
{
    return UIInterfaceOrientationMaskLandscape;
}

// Shows what there is to play. `message` explains what went wrong, if anything.
- (void)refreshWithMessage:(NSString*)message
{
    const GameFolder installed = gameImportCheckInstalled(_folder.fileSystemRepresentation);

    _falloutButton.hidden = !installed.hasFallout;
    _fallout2Button.hidden = !installed.hasFallout2;
    [_importButton setTitle:installed.hasFallout2 ? @"Add or update game files" : @"Choose Fallout 2 folder" forState:UIControlStateNormal];

    if (message != nil) {
        _message.text = message;
    } else if (!installed.hasFallout2) {
        _message.text = @"You need your own copy of Fallout 2.\n\n"
                        @"Copy its folder from your computer to a USB-C drive or to iCloud Drive, then choose the folder here.";
    } else if (!installed.hasFallout) {
        _message.text = @"To play the first Fallout as well, set up the mod Fallout Et Tu on your computer, then choose the Fallout 2 folder again.";
    } else {
        _message.text = @"";
    }
    _message.hidden = _message.text.length == 0;

    [self showProgress:NO];
}

- (void)showProgress:(BOOL)visible
{
    _importButton.hidden = visible;
    if (visible) {
        _message.hidden = YES;
        _falloutButton.hidden = YES;
        _fallout2Button.hidden = YES;
    }
    _progressView.hidden = !visible;
    _progressLabel.hidden = !visible;
    _stopButton.hidden = !visible;
}

// MARK: - Playing

- (void)playFallout
{
    // The mod can be in any case when it was copied by hand.
    for (NSString* name in [NSFileManager.defaultManager contentsOfDirectoryAtPath:_folder error:nil]) {
        if ([name caseInsensitiveCompare:@(kEtTuFolderName)] == NSOrderedSame) {
            _chosenFolder = [_folder stringByAppendingPathComponent:name];
        }
    }
}

- (void)playFallout2
{
    _chosenFolder = _folder;
}

// MARK: - Importing

- (void)chooseFolder
{
    UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeFolder ]];
    picker.delegate = self;
    [self presentViewController:picker animated:YES completion:nil];
}

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    if (urls.firstObject != nil) {
        [self importFolder:urls.firstObject];
    }
}

- (void)stop
{
    _stopped = true;
    _progressLabel.text = @"Stopping…";
}

- (void)updateProgress
{
    if (_stopped) {
        return;
    }

    const unsigned long long total = _totalSize;
    if (total == 0) {
        _progressView.progress = 0.0f;
        _progressLabel.text = @"Looking for game files…";
        return;
    }

    const unsigned long long copied = _copiedSize;
    _progressView.progress = static_cast<float>(static_cast<double>(copied) / static_cast<double>(total));
    _progressLabel.text = [NSString stringWithFormat:@"Copying the game… %@ of %@",
                                    [NSByteCountFormatter stringFromByteCount:static_cast<long long>(copied)
                                                                   countStyle:NSByteCountFormatterCountStyleFile],
                                    [NSByteCountFormatter stringFromByteCount:static_cast<long long>(total)
                                                                   countStyle:NSByteCountFormatterCountStyleFile]];
}

- (void)importFolder:(NSURL*)url
{
    _stopped = false;
    _copiedSize = 0;
    _totalSize = 0;
    [self showProgress:YES];
    [self updateProgress];
    _progressTimer = [NSTimer scheduledTimerWithTimeInterval:0.1 target:self selector:@selector(updateProgress) userInfo:nil repeats:YES];
    UIApplication.sharedApplication.idleTimerDisabled = YES;

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        const BOOL scoped = [url startAccessingSecurityScopedResource];
        NSString* message = [self copyGameFrom:url];
        if (scoped) {
            [url stopAccessingSecurityScopedResource];
        }

        dispatch_async(dispatch_get_main_queue(), ^{
            [self->_progressTimer invalidate];
            self->_progressTimer = nil;
            UIApplication.sharedApplication.idleTimerDisabled = NO;
            [self refreshWithMessage:message];
        });
    });
}

// Runs in the background. Returns what to tell the player, if anything.
- (NSString*)copyGameFrom:(NSURL*)url
{
    const std::string destination = _folder.fileSystemRepresentation;

    __block GameImportPlan plan;
    plan.problem = GameImportProblem::NotFallout2;
    NSFileCoordinator* coordinator = [[NSFileCoordinator alloc] init];
    [coordinator coordinateReadingItemAtURL:url
                                    options:NSFileCoordinatorReadingWithoutChanges
                                      error:nil
                                 byAccessor:^(NSURL* readingURL) {
                                     plan = gameImportMakePlan(readingURL.fileSystemRepresentation, destination);
                                 }];

    if (plan.problem == GameImportProblem::NotFallout2) {
        return @"This folder does not have Fallout 2 in it. Choose the one with the files master.dat and critter.dat.";
    }
    if (plan.problem == GameImportProblem::EtTuOnly) {
        return @"This is the folder of Fallout Et Tu. Choose the Fallout 2 folder that it is in.";
    }

    NSNumber* available = nil;
    [[NSURL fileURLWithPath:_folder] getResourceValue:&available forKey:NSURLVolumeAvailableCapacityForImportantUsageKey error:nil];
    if (available != nil && available.unsignedLongLongValue < plan.totalSize) {
        NSString* missing = [NSByteCountFormatter stringFromByteCount:static_cast<long long>(plan.totalSize - available.unsignedLongLongValue)
                                                           countStyle:NSByteCountFormatterCountStyleFile];
        return [NSString stringWithFormat:@"There is not enough space on this iPad. The game needs %@ more.", missing];
    }

    _totalSize = plan.totalSize;
    for (const GameImportFile& file : plan.files) {
        if (_stopped) {
            break;
        }

        const unsigned long long copiedBefore = _copiedSize;
        const auto progress = [self](std::uintmax_t count) {
            self->_copiedSize += count;
            return !self->_stopped;
        };

        if (gameImportCopyFile(file, progress) || _stopped) {
            continue;
        }

        // Files in iCloud and the like might have to be downloaded first.
        __block bool copied = false;
        const GameImportFile* filePtr = &file;
        [coordinator coordinateReadingItemAtURL:[NSURL fileURLWithPath:@(file.source.c_str())]
                                        options:NSFileCoordinatorReadingWithoutChanges
                                          error:nil
                                     byAccessor:^(NSURL* readingURL) {
                                         self->_copiedSize = copiedBefore;
                                         GameImportFile downloaded = *filePtr;
                                         downloaded.source = readingURL.fileSystemRepresentation;
                                         copied = gameImportCopyFile(downloaded, progress);
                                     }];
        if (!copied && !_stopped) {
            return [NSString stringWithFormat:@"Could not copy %@. Check that the drive is connected, then try again. It continues where it stopped.",
                             @(file.source.c_str()).lastPathComponent];
        }
    }

    if (_stopped) {
        return @"Stopped. Choose the folder again to continue.";
    }
    if (plan.problem == GameImportProblem::EtTuNotUnpacked) {
        return @"Fallout 2 is ready.\n\n"
               @"Fallout Et Tu needs one more step on your computer: start UNDAT.EXE, which unpacks the files of the first Fallout. Then choose the folder again.";
    }
    return nil;
}

// MARK: - Testing

- (void)pressKeys:(NSString*)keys interval:(NSTimeInterval)interval
{
    NSMutableArray<NSString*>* names = [[keys componentsSeparatedByString:@","] mutableCopy];
    [NSTimer scheduledTimerWithTimeInterval:interval
                                    repeats:YES
                                      block:^(NSTimer* timer) {
                                          if (names.count == 0) {
                                              [timer invalidate];
                                              return;
                                          }

                                          SDL_Event event;
                                          SDL_zero(event);
                                          event.key.keysym.sym = SDL_GetKeyFromName(names.firstObject.UTF8String);
                                          event.key.keysym.scancode = SDL_GetScancodeFromKey(event.key.keysym.sym);
                                          event.type = SDL_KEYDOWN;
                                          event.key.state = SDL_PRESSED;
                                          SDL_PushEvent(&event);
                                          event.type = SDL_KEYUP;
                                          event.key.state = SDL_RELEASED;
                                          SDL_PushEvent(&event);
                                          [names removeObjectAtIndex:0];
                                      }];
}

@end

namespace fallout {

void launcherRun(const char* documentsPath)
{
    @autoreleasepool {
        FalloutLauncher* launcher = [[FalloutLauncher alloc] initWithFolder:@(documentsPath)];

        UIWindow* window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
        window.rootViewController = launcher;
        [window makeKeyAndVisible];

        // For automated tests, which cannot use the file picker.
        NSDictionary<NSString*, NSString*>* environment = NSProcessInfo.processInfo.environment;
        if (NSString* path = environment[@"FALLOUT_IMPORT"]) {
            [launcher importFolder:[NSURL fileURLWithPath:path isDirectory:YES]];
        }
        if (NSString* game = environment[@"FALLOUT_PLAY"]) {
            [launcher performSelector:[game isEqualToString:@"1"] ? @selector(playFallout) : @selector(playFallout2) withObject:nil afterDelay:1.0];
        }

        while (launcher.chosenFolder == nil) {
            @autoreleasepool {
                [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
            }
        }

        chdir(launcher.chosenFolder.fileSystemRepresentation);

        // The settings of Fallout Et Tu leave it to this if there is a debug.log.
        setenv("DEBUGACTIVE", "log", 0);

        if (NSString* keys = environment[@"FALLOUT_KEYS"]) {
            [launcher pressKeys:keys interval:environment[@"FALLOUT_KEY_INTERVAL"].doubleValue ?: 15.0];
        }

        window.hidden = YES;
        window.rootViewController = nil;
    }
}

} // namespace fallout
