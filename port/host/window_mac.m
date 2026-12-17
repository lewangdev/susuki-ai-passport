// A window to play in. Up and left are the upper button, down and right the lower one, Return or Space is OK.
// T switches tilting on: the mouse over the picture is then the way the device is held.
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#include "host.h"

static uint16_t pixels[SU_PX_H][SU_PX_W];
static int key = -1; static unsigned key_code; static bool tilting;
static su_filter filter = { -1, -1, 0 };

static void fill(void *ctx, AudioQueueRef q, AudioQueueBufferRef b) {
    (void)ctx; b->mAudioDataByteSize = b->mAudioDataBytesCapacity;
    su_render_audio(b->mAudioData, (int)(b->mAudioDataByteSize / 2)); AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

@interface PlayView : NSView
@property double last, owed; @property bool lit;
@end
@implementation PlayView
- (BOOL)acceptsFirstResponder { return YES; }
- (void)keyDown:(NSEvent *)e {
    if (e.modifierFlags & NSEventModifierFlagCommand) { [super keyDown:e]; return; }
    if (e.isARepeat || key >= 0) return;
    switch (e.keyCode) {
    case 126: case 123: key = SU_UP; break;
    case 125: case 124: key = SU_DOWN; break;
    case 36: case 49: case 76: key = SU_OK; break;
    case 17: tilting = !tilting; return;
    case 53: [NSApp terminate:nil]; return;
    default: return;
    }
    key_code = e.keyCode;
}
- (void)keyUp:(NSEvent *)e { if (e.keyCode == key_code) key = -1; }
- (void)step:(NSTimer *)timer {
    (void)timer; double now = NSProcessInfo.processInfo.systemUptime;
    if (!self.window.isKeyWindow) { key = -1; self.last = now; return; }
    self.owed = MIN(self.owed + now - self.last, 0.1); self.last = now;
    if (tilting) {
        NSPoint p = [self convertPoint:self.window.mouseLocationOutsideOfEventStream fromView:nil];
        host_tilt((uint32_t)(now * 1000), su_clamp((int)(p.x / self.bounds.size.width * 200 - 100), -100, 100), su_clamp((int)(p.y / self.bounds.size.height * 200 - 100), -100, 100));
    }
    bool any = false;
    for (; self.owed >= 1.0 / SU_TICK_HZ; self.owed -= 1.0 / SU_TICK_HZ) {
        int k = su_filter_tick(&filter, key, 17); bool raw[SU_KEYS] = { k == 0, k == 1, k == 2 }; su_step(raw); any = su_ticks() % SU_FRAME_TICKS == 0 || any;
    }
    if (!any) return;
    self.lit = su_render();
    if (self.lit) for (int y = 0; y < SU_PX_H; y += 16) su_scan(y, 16, pixels[y]);
    self.needsDisplay = YES;
}
- (void)drawRect:(NSRect)r {
    [NSColor.blackColor setFill]; NSRectFill(r);
    if (!self.lit) return;
    static uint32_t argb[SU_PX_H][SU_PX_W];
    const unsigned lamp = 60 + 195 * (unsigned)su_light_now() / 100;      // the brightness setting, as far as a window can show it
    for (int y = 0; y < SU_PX_H; y++) for (int x = 0; x < SU_PX_W; x++) { unsigned p = pixels[y][x]; argb[y][x] = (p >> 11) * lamp / 31 << 16 | (p >> 5 & 63) * lamp / 63 << 8 | (p & 31) * lamp / 31; }
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef c = CGBitmapContextCreate(argb, SU_PX_W, SU_PX_H, 8, SU_PX_W * 4, cs, (CGBitmapInfo)kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
    CGImageRef im = CGBitmapContextCreateImage(c); CGContextRef g = NSGraphicsContext.currentContext.CGContext;
    CGContextSetInterpolationQuality(g, kCGInterpolationNone); CGContextDrawImage(g, NSRectToCGRect(self.bounds), im);
    CGImageRelease(im); CGContextRelease(c); CGColorSpaceRelease(cs);
}
@end
@interface Closer : NSObject <NSApplicationDelegate> @end
@implementation Closer
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)a { (void)a; return YES; }
@end

int host_window(int scene, uint32_t seed) {
    @autoreleasepool {
        [NSApplication sharedApplication]; NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
        Closer *closer = [Closer new]; NSApp.delegate = closer;
        NSMenu *bar = [NSMenu new], *menu = [NSMenu new]; NSMenuItem *item = [NSMenuItem new];
        [menu addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"]; item.submenu = menu; [bar addItem:item]; NSApp.mainMenu = bar;
        NSRect box = NSMakeRect(0, 0, SU_W * 4, SU_H * 4);
        NSWindow *w = [[NSWindow alloc] initWithContentRect:box styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable backing:NSBackingStoreBuffered defer:NO];
        w.title = @(game.title); PlayView *view = [[PlayView alloc] initWithFrame:box]; w.contentView = view; [w makeFirstResponder:view]; [w center];
        su_set_battery(80); su_boot(seed, scene); view.last = NSProcessInfo.processInfo.systemUptime;
        AudioStreamBasicDescription f = { .mSampleRate = SU_RATE, .mFormatID = kAudioFormatLinearPCM, .mFormatFlags = kLinearPCMFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, .mBytesPerPacket = 2, .mFramesPerPacket = 1, .mBytesPerFrame = 2, .mChannelsPerFrame = 1, .mBitsPerChannel = 16 };
        AudioQueueRef q = NULL;
        if (!AudioQueueNewOutput(&f, fill, NULL, NULL, NULL, 0, &q)) { for (int i = 0; i < 3; i++) { AudioQueueBufferRef b; if (!AudioQueueAllocateBuffer(q, 1024, &b)) fill(NULL, q, b); } AudioQueueStart(q, NULL); }
        NSTimer *timer = [NSTimer timerWithTimeInterval:1.0 / 60 target:view selector:@selector(step:) userInfo:nil repeats:YES]; [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
        [w makeKeyAndOrderFront:nil]; [NSApp activateIgnoringOtherApps:YES]; [NSApp run];
    }
    return 0;
}
