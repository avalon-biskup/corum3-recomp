/* The window shown before the game: pick the picture shape.  Returns the chosen width, or 0 to quit. */
#import <Cocoa/Cocoa.h>
@interface Pick : NSObject @property NSMutableArray<NSButton *> *b; @end
@implementation Pick - (void)pick:(NSButton *)x { for (NSButton *k in _b) k.state = k == x; } @end
int launcher(int width) { @autoreleasepool {
    static const int w[3] = {640, 768, 848};
    NSString *t[3] = {@"Original (4:3)", @"Widescreen (16:10)", @"Widescreen (16:9)"};   /* no @[] literal: newer compilers make it need macOS 15 */
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp activateIgnoringOtherApps:YES];
    NSAlert *a = [NSAlert new];
    a.messageText = @"Corum III";
    a.informativeText = @"Choose the screen shape. Movies always play in 4:3.";
    [a addButtonWithTitle:@"Play"]; [[a addButtonWithTitle:@"Quit"] setKeyEquivalent:@"\033"];
    Pick *p = [Pick new]; p.b = [NSMutableArray new];
    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 200, 78)];
    for (int k = 0; k < 3; k++) {
        NSButton *r = [NSButton radioButtonWithTitle:t[k] target:p action:@selector(pick:)];
        r.frame = NSMakeRect(20, 52 - 26*k, 180, 22); r.state = w[k] == width; [p.b addObject:r]; [v addSubview:r];
    }
    a.accessoryView = v;
    if ([a runModal] != NSAlertFirstButtonReturn) return 0;
    for (int k = 0; k < 3; k++) if (p.b[k].state) return w[k];
    return 640;
} }
