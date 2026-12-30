#include "launcher.h"

#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include <atomic>
#include <memory>
#include <stdlib.h>
#include <string>
#include <unistd.h>
#include <vector>

#include <SDL.h>

#include "../../../tools/dat_archive.h"
#include "../../et_tu_setup.h"
#include "../../game_import.h"

using namespace fallout;

// What is going on, for the progress bar.
enum class LauncherStage {
    Looking,
    Copying,
    Downloading,
    SettingUp,
};

@interface FalloutLauncher : UIViewController <UIDocumentPickerDelegate>

- (instancetype)initWithFolder:(NSString*)folder;

// The folder of the game that the player wants to play, once there is one.
@property (nonatomic, readonly) NSString* chosenFolder;

- (void)importFolder:(NSURL*)url;
- (void)addFalloutFrom:(NSURL*)url;

// Presses one of these keys whenever the timer fires. For automated tests.
- (void)pressKeys:(NSString*)keys interval:(NSTimeInterval)interval;

@end

@implementation FalloutLauncher {
    NSString* _folder;

    UILabel* _message;
    UIButton* _falloutButton;
    UIButton* _fallout2Button;
    UIButton* _addFalloutButton;
    UIButton* _importButton;
    UIProgressView* _progressView;
    UILabel* _progressLabel;
    UIButton* _stopButton;
    NSTimer* _progressTimer;

    // What the file picker is there for.
    BOOL _addingFallout;

    // Shared with the thread that does the work.
    std::atomic<LauncherStage> _stage;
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
    _addFalloutButton = [self buttonWithTitle:@"Add the first Fallout" action:@selector(addFallout)];
    _importButton = [self buttonWithTitle:@"Choose Fallout 2 folder" action:@selector(chooseFolder)];

    _progressView = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
    _progressView.progressTintColor = FalloutLauncher.amber;
    [_progressView.widthAnchor constraintEqualToConstant:380.0].active = YES;
    _progressLabel = [self labelWithSize:15.0 weight:UIFontWeightRegular alpha:0.9];
    _stopButton = [self buttonWithTitle:@"Stop" action:@selector(stop)];

    UILabel* notice = [self labelWithSize:12.0 weight:UIFontWeightRegular alpha:0.55];
    notice.text = @"A free fan project. This is a modified version of Fallout 2 Community Edition for Apple Pencil Pro.\n"
                  @"It does not come with the games, and has nothing to do with the companies that own them.";

    UIStackView* stack = [[UIStackView alloc] initWithArrangedSubviews:@[ title, _message, _falloutButton, _fallout2Button, _addFalloutButton, _importButton, _progressView, _progressLabel, _stopButton ]];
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
    _addFalloutButton.hidden = installed.hasFallout || !installed.hasFallout2;
    [_importButton setTitle:installed.hasFallout2 ? @"Update game files" : @"Choose Fallout 2 folder" forState:UIControlStateNormal];

    if (message != nil) {
        _message.text = message;
    } else if (gameImportIsUnfinished(_folder.fileSystemRepresentation)) {
        _message.text = @"The game has not been copied completely. Choose the Fallout 2 folder again to continue.";
    } else if (!installed.hasFallout2) {
        _message.text = @"You need your own copy of Fallout 2.\n\n"
                        @"Copy its folder from your computer to a USB-C drive or to iCloud Drive, then choose the folder here.";
    } else if (!installed.hasFallout) {
        _message.text = @"Fallout 2 is ready. You can also add the first Fallout.";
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
        _addFalloutButton.hidden = YES;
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
    _addingFallout = NO;
    [self showFilePicker];
}

- (void)addFallout
{
    UIAlertController* alert = [UIAlertController
        alertControllerWithTitle:@"Add the first Fallout"
                         message:@"Choose the folder of your own copy of the first Fallout. It has a file called MASTER.DAT in it.\n\n"
                                 @"The app then downloads Fallout Et Tu from github.com/rotators, a free mod that runs the first Fallout with the engine of the second. "
                                 @"The download has about 410 MB, and you need 1.5 GB of free space."
                  preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [alert addAction:[UIAlertAction actionWithTitle:@"Choose folder"
                                              style:UIAlertActionStyleDefault
                                            handler:^(UIAlertAction* action) {
                                                self->_addingFallout = YES;
                                                [self showFilePicker];
                                            }]];
    [self presentViewController:alert animated:YES completion:nil];
}

- (void)showFilePicker
{
    UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeFolder ]];
    picker.delegate = self;
    [self presentViewController:picker animated:YES completion:nil];
}

- (void)documentPicker:(UIDocumentPickerViewController*)controller didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    if (urls.firstObject == nil) {
        return;
    }

    if (_addingFallout) {
        [self addFalloutFrom:urls.firstObject];
    } else {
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
    const unsigned long long copied = _copiedSize;
    const LauncherStage stage = _stage;
    _progressView.progress = total != 0 ? static_cast<float>(static_cast<double>(copied) / static_cast<double>(total)) : 0.0f;

    if (stage == LauncherStage::Looking) {
        _progressLabel.text = @"Looking for game files…";
        return;
    }
    if (stage == LauncherStage::SettingUp) {
        _progressLabel.text = [NSString stringWithFormat:@"Setting up the first Fallout… %d%%", static_cast<int>(_progressView.progress * 100)];
        return;
    }
    if (total == 0) {
        _progressLabel.text = @"Waiting for the download…";
        return;
    }

    _progressLabel.text = [NSString stringWithFormat:@"%@ %@ of %@",
                                    stage == LauncherStage::Copying ? @"Copying the game…" : @"Downloading Fallout Et Tu…",
                                    [NSByteCountFormatter stringFromByteCount:static_cast<long long>(copied)
                                                                   countStyle:NSByteCountFormatterCountStyleFile],
                                    [NSByteCountFormatter stringFromByteCount:static_cast<long long>(total)
                                                                   countStyle:NSByteCountFormatterCountStyleFile]];
}

- (void)importFolder:(NSURL*)url
{
    [self workWith:url
              task:^{
                  return [self copyGameFrom:url];
              }];
}

- (void)addFalloutFrom:(NSURL*)url
{
    [self workWith:url
              task:^{
                  return [self setUpFalloutFrom:url];
              }];
}

// Does something with a folder in the background. `task` returns what to tell
// the player when it is over, if anything.
- (void)workWith:(NSURL*)url task:(NSString* (^)(void))task
{
    _stage = LauncherStage::Looking;
    _stopped = false;
    _copiedSize = 0;
    _totalSize = 0;
    [self showProgress:YES];
    [self updateProgress];
    _progressTimer = [NSTimer scheduledTimerWithTimeInterval:0.1 target:self selector:@selector(updateProgress) userInfo:nil repeats:YES];
    UIApplication.sharedApplication.idleTimerDisabled = YES;

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        const BOOL scoped = [url startAccessingSecurityScopedResource];
        NSString* message = task();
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

// Returns what to tell the player if there is not enough space.
- (NSString*)checkSpace:(unsigned long long)size
{
    NSNumber* available = nil;
    [[NSURL fileURLWithPath:_folder] getResourceValue:&available forKey:NSURLVolumeAvailableCapacityForImportantUsageKey error:nil];
    if (available == nil || available.unsignedLongLongValue >= size) {
        return nil;
    }

    NSString* missing = [NSByteCountFormatter stringFromByteCount:static_cast<long long>(size - available.unsignedLongLongValue)
                                                       countStyle:NSByteCountFormatterCountStyleFile];
    return [NSString stringWithFormat:@"There is not enough space on this iPad. The game needs %@ more.", missing];
}

// Returns what to tell the player if a folder is still in iCloud.
- (NSString*)downloadFolder:(NSURL*)url
{
    [NSFileManager.defaultManager startDownloadingUbiquitousItemAtURL:url error:nil];
    return @"Some files of this folder are still in iCloud.\n\n"
           @"Go to the Files app, touch and hold the folder, and choose Download Now. Come back when that is done.";
}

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
    if (plan.problem == GameImportProblem::Fallout1) {
        return @"This is the first Fallout. Choose the Fallout 2 folder first, you can add this one afterwards.";
    }
    if (plan.problem == GameImportProblem::EtTuOnly) {
        return @"This is the folder of Fallout Et Tu. Choose the Fallout 2 folder that it is in.";
    }
    if (plan.problem == GameImportProblem::NotDownloaded) {
        return [self downloadFolder:url];
    }

    if (NSString* message = [self checkSpace:plan.totalSize]) {
        return message;
    }

    gameImportBegin(plan);
    _totalSize = plan.totalSize;
    _stage = LauncherStage::Copying;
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

    gameImportFinish(plan);
    return nil;
}

- (NSString*)setUpFalloutFrom:(NSURL*)url
{
    // The archive of the first Fallout is not like the one of the second.
    NSString* gamePath = nil;
    for (NSString* name in [NSFileManager.defaultManager contentsOfDirectoryAtPath:url.path error:nil]) {
        if ([name caseInsensitiveCompare:@"master.dat"] == NSOrderedSame) {
            gamePath = [url.path stringByAppendingPathComponent:name];
        } else if (gameImportToLower(gameImportGetNameInCloud(name.UTF8String)) == "master.dat") {
            return [self downloadFolder:url];
        }
    }
    if (gamePath == nil) {
        return @"This folder does not have the first Fallout in it. Choose the one with the file MASTER.DAT.";
    }

    __block std::unique_ptr<DatArchive> game;
    [[[NSFileCoordinator alloc] init] coordinateReadingItemAtURL:[NSURL fileURLWithPath:gamePath]
                                                         options:NSFileCoordinatorReadingWithoutChanges
                                                           error:nil
                                                      byAccessor:^(NSURL* readingURL) {
                                                          game = DatArchive::openFallout1(readingURL.fileSystemRepresentation);
                                                      }];
    const std::shared_ptr<DatArchive> archive = std::move(game);
    if (archive == nullptr) {
        return @"Could not read MASTER.DAT. Choose the folder of the first Fallout, and not the one of Fallout 2.";
    }

    if (NSString* message = [self checkSpace:1500000000]) {
        return message;
    }

    NSString* modPath = [NSTemporaryDirectory() stringByAppendingPathComponent:@"Fallout1in2.zip"];
    if (![self downloadModTo:modPath]) {
        return _stopped ? @"Stopped." : @"Could not download Fallout Et Tu. Check that this iPad is connected to the internet, then try again.";
    }

    _copiedSize = 0;
    _totalSize = 1000;
    _stage = LauncherStage::SettingUp;

    EtTuSetup setup;
    setup.modPath = modPath.fileSystemRepresentation;
    setup.destination = [_folder stringByAppendingPathComponent:@(kEtTuFolderName)].fileSystemRepresentation;
    setup.readGameFile = [archive](const std::string& path, std::vector<unsigned char>* data) {
        const std::unique_ptr<DatArchiveStream> stream = archive->openEntry(path);
        if (stream == nullptr) {
            return false;
        }
        data->resize(static_cast<size_t>(stream->size()));
        return stream->read(data->data(), data->size()) == data->size();
    };
    setup.progress = [self](double done) {
        self->_copiedSize = static_cast<unsigned long long>(done * 1000);
        return !self->_stopped;
    };
    const EtTuSetupResult result = etTuSetUp(setup);
    [NSFileManager.defaultManager removeItemAtPath:modPath error:nil];

    switch (result) {
    case EtTuSetupResult::Ok:
        return nil;
    case EtTuSetupResult::Stopped:
        return @"Stopped.";
    case EtTuSetupResult::BadMod:
        return @"The download of Fallout Et Tu is damaged. Please try again.";
    case EtTuSetupResult::BadGame:
        return @"This copy of the first Fallout is not complete. Choose the folder of a full installation.";
    case EtTuSetupResult::CannotWrite:
        return @"Could not save the files of the first Fallout. Check that there is enough space on this iPad.";
    }
    return nil;
}

- (BOOL)downloadModTo:(NSString*)path
{
    _stage = LauncherStage::Downloading;

    __block BOOL ok = NO;
    const dispatch_semaphore_t finished = dispatch_semaphore_create(0);
    NSURLSession* session = [NSURLSession sessionWithConfiguration:NSURLSessionConfiguration.ephemeralSessionConfiguration];
    NSURLSessionDownloadTask* task = [session
        downloadTaskWithURL:[NSURL URLWithString:@(kEtTuUrl)]
          completionHandler:^(NSURL* location, NSURLResponse* response, NSError* error) {
              const BOOL found = [response isKindOfClass:NSHTTPURLResponse.class] && static_cast<NSHTTPURLResponse*>(response).statusCode == 200;
              if (location != nil && found) {
                  // The file is gone once this returns.
                  [NSFileManager.defaultManager removeItemAtPath:path error:nil];
                  ok = [NSFileManager.defaultManager moveItemAtURL:location toURL:[NSURL fileURLWithPath:path] error:nil];
              }
              dispatch_semaphore_signal(finished);
          }];
    [task resume];

    while (dispatch_semaphore_wait(finished, dispatch_time(DISPATCH_TIME_NOW, 100 * NSEC_PER_MSEC)) != 0) {
        const int64_t expected = task.countOfBytesExpectedToReceive;
        _copiedSize = static_cast<unsigned long long>(task.countOfBytesReceived);
        _totalSize = expected > 0 ? static_cast<unsigned long long>(expected) : 0;
        if (_stopped) {
            [task cancel];
        }
    }

    [session finishTasksAndInvalidate];
    return ok && !_stopped;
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
        if (NSString* path = environment[@"FALLOUT_ADD_FIRST"]) {
            [launcher addFalloutFrom:[NSURL fileURLWithPath:path isDirectory:YES]];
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
