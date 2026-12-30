// What Blood's ui package doesn't do for a Mac window. See src/window.blood.
#import <AppKit/AppKit.h>

static bool asked, doubled;
static NSPoint spot;
static CGFloat width;

@interface TransfuseMenu : NSObject
@end
@implementation TransfuseMenu
- (void)settings:(id)sender { asked = true; }
// The system went light or dark. An event of its own wakes the app, which then asks for it.
- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context {
    [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0 timestamp:0
        windowNumber:0 context:nil subtype:0 data1:0 data2:0] atStart:NO];
}
@end

static NSWindow *window(void) {
    if (NSApp.mainWindow) return NSApp.mainWindow;
    for (NSWindow *w in NSApp.windows) if (w.isVisible && w.styleMask & NSWindowStyleMaskTitled) return w;
    return nil;
}

// Does what the user chose for a double-click in System Settings, Desktop & Dock.
void transfuse_window_zoom(void) {
    NSString *want = [NSUserDefaults.standardUserDefaults stringForKey:@"AppleActionOnDoubleClick"];
    if ([want isEqualToString:@"None"]) return;
    if ([want isEqualToString:@"Minimize"]) [window() performMiniaturize:nil];
    else [window() performZoom:nil];
}

// The window keeps presses in its title bar to itself, so that it can be dragged. This only looks at them.
static void look(NSEvent *e) {
    NSWindow *w = e.window;
    if (e.clickCount != 2 || !w || w.styleMask & NSWindowStyleMaskFullScreen) return;
    NSView *frame = w.contentView.superview;
    // Not the window's own three buttons.
    if (![[frame hitTest:[frame convertPoint:e.locationInWindow fromView:nil]] isDescendantOf:w.contentView]) return;
    spot = NSMakePoint(e.locationInWindow.x, w.contentView.frame.size.height - e.locationInWindow.y);
    width = w.contentView.frame.size.width;
    doubled = true;
}

bool transfuse_window_doubled(float *x, float *y, float *w) {
    if (!doubled) return false;
    doubled = false;
    *x = spot.x, *y = spot.y, *w = width;
    return true;
}

// Puts Settings at the top of the app's menu, and looks for double-clicks and for a change to light or dark.
void transfuse_window_start(void) {
    static TransfuseMenu *target;
    NSMenu *menu = NSApp.mainMenu.itemArray.firstObject.submenu;
    if (target || !menu) return;
    target = [TransfuseMenu new];
    [NSApp addObserver:target forKeyPath:@"effectiveAppearance" options:0 context:NULL];
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown handler:^(NSEvent *e) { look(e); return e; }];
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:@"Settings…" action:@selector(settings:) keyEquivalent:@","];
    item.target = target;
    [menu insertItem:item atIndex:0];
    [menu insertItem:NSMenuItem.separatorItem atIndex:1];
}

// Whether the system is light. The window has an appearance of its own, so this one is the system's.
bool transfuse_window_light(void) {
    NSAppearance *now = [NSApplication sharedApplication].effectiveAppearance;
    return [[now bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]] isEqualToString:NSAppearanceNameAqua];
}

// Only Windows needs these.
void transfuse_window_console(void) {}
int transfuse_keys_load(const unsigned char *path, size_t n, const unsigned char *pass, size_t pass_n, unsigned char *print, size_t print_n) { return 4; }
void transfuse_keys_clear(void) {}

// Whether Settings was picked since the last time.
bool transfuse_window_settings(void) {
    bool was = asked;
    asked = false;
    return was;
}
