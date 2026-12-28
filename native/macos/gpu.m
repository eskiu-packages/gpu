// <gpu/ui> on macOS: an NSView backed by a CAMetalLayer for NativeView("gpu"). On the "gpu"
// channel it sends "resize W H" and "destroy" as the mobile views do, the mouse as touches
// ("touch TIME_MS 1 ID PHASE X Y", <gpu/touch>: the left button is id 0, the right one id 1)
// and the keyboard as "key down NAME" and "key up NAME" (use_gpu_keys).
#import <QuartzCore/CAMetalLayer.h>
#import "ui_native.h"

@interface EskiuGpuView : NSView
@property(nonatomic, assign) int pixelWidth;
@property(nonatomic, assign) int pixelHeight;
@end

static __weak EskiuGpuView *liveView;
static id keyMonitor;

// A key's name: a letter or digit in lower case, or a word for the others; nil for the rest.
static NSString *gpu_key_name(NSEvent *event) {
    switch (event.keyCode) {
    case 49: return @"space";
    case 48: return @"tab";
    case 53: return @"escape";
    case 36: case 76: return @"return";
    case 51: return @"backspace";
    case 123: return @"left";
    case 124: return @"right";
    case 125: return @"down";
    case 126: return @"up";
    default: break;
    }
    NSString *text = event.charactersIgnoringModifiers.lowercaseString;
    if (text.length != 1) return nil;
    unichar c = [text characterAtIndex:0];
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? text : nil;
}

@implementation EskiuGpuView
- (instancetype)initWithFrame:(NSRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.wantsLayer = YES;
        self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawNever;
    }
    return self;
}

- (CALayer *)makeBackingLayer {
    CAMetalLayer *layer = [CAMetalLayer layer];
    layer.opaque = YES;
    return layer;
}

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent *)event {
    return YES;
}

- (BOOL)acceptsFirstResponder {
    return YES;
}

- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    if (self.window) {
        liveView = self;
        [self updateDrawableSize];
    } else if (liveView == self) {
        liveView = nil;
        self.pixelWidth = 0;
        self.pixelHeight = 0;
        ui_native_emit("gpu", "destroy");
    }
}

- (void)setFrameSize:(NSSize)size {
    [super setFrameSize:size];
    [self updateDrawableSize];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    [self updateDrawableSize];
}

- (void)updateDrawableSize {
    if (!self.window) return;
    CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 1;
    CAMetalLayer *metal = (CAMetalLayer *)self.layer;
    metal.contentsScale = scale;
    int w = (int)llround(self.bounds.size.width * scale);
    int h = (int)llround(self.bounds.size.height * scale);
    if (w <= 0 || h <= 0) return;
    if (w == self.pixelWidth && h == self.pixelHeight) return;
    self.pixelWidth = w;
    self.pixelHeight = h;
    metal.drawableSize = CGSizeMake(w, h);
    liveView = self;
    ui_native_emit("gpu", [NSString stringWithFormat:@"resize %d %d", w, h].UTF8String);
}

// One button as a touch, in pixels as the drawable's size.
- (void)send:(NSEvent *)event ident:(int)ident phase:(int)phase {
    NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
    CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 1;
    NSString *payload = [NSString stringWithFormat:@"touch %lld 1 %d %d %ld %ld", (long long)llround(event.timestamp * 1000.0),
                                                   ident, phase, lround(p.x * scale), lround(p.y * scale)];
    ui_native_emit("gpu", payload.UTF8String);
}

- (void)mouseDown:(NSEvent *)event {
    [self.window makeFirstResponder:self];
    [self send:event ident:0 phase:0];
}

- (void)mouseDragged:(NSEvent *)event {
    [self send:event ident:0 phase:1];
}

- (void)mouseUp:(NSEvent *)event {
    [self send:event ident:0 phase:2];
}

- (void)rightMouseDown:(NSEvent *)event {
    [self.window makeFirstResponder:self];
    [self send:event ident:1 phase:0];
}

- (void)rightMouseDragged:(NSEvent *)event {
    [self send:event ident:1 phase:1];
}

- (void)rightMouseUp:(NSEvent *)event {
    [self send:event ident:1 phase:2];
}

// Keys reach use_gpu_keys through the monitor below; here they only stop the system's beep.
- (void)keyDown:(NSEvent *)event {
}

- (void)keyUp:(NSEvent *)event {
}
@end

void *gpu_ui_native_handle(int *width, int *height) {
    EskiuGpuView *view = liveView;
    if (!view || view.pixelWidth <= 0 || view.pixelHeight <= 0) {
        if (width) *width = 0;
        if (height) *height = 0;
        return NULL;
    }
    if (width) *width = view.pixelWidth;
    if (height) *height = view.pixelHeight;
    return (__bridge void *)view.layer;
}

UI_NATIVE_SETUP(gpu) {
    ui_register_view(@"gpu", ^NSView *(UiViewEmit emit) {
        (void)emit;
        return [[EskiuGpuView alloc] initWithFrame:NSMakeRect(0, 0, 1, 1)];
    }, ^(NSView *view, NSString *name, NSString *value) {
        (void)view;
        (void)name;
        (void)value;
    });
    // While a GpuView is in a window its keys are the app's, but those of a text field being
    // typed in, and those with Command (the menus'). Escape goes on to the host too.
    keyMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown | NSEventMaskKeyUp | NSEventMaskFlagsChanged
                                                       handler:^NSEvent *(NSEvent *event) {
        EskiuGpuView *view = liveView;
        if (!view || event.window != view.window) return event;
        BOOL typing = [event.window.firstResponder isKindOfClass:NSText.class];
        // A key that went down before the text field or Command took over still comes up.
        if (typing && event.type != NSEventTypeKeyUp) return event;
        if (event.type == NSEventTypeFlagsChanged) {
            // AppKit gives no key up while Command is down.
            if ((event.keyCode == 55 || event.keyCode == 54) && (event.modifierFlags & NSEventModifierFlagCommand)) ui_native_emit("gpu", "blur");
            if (event.keyCode == 56 || event.keyCode == 60) {
                BOOL down = (event.modifierFlags & NSEventModifierFlagShift) != 0;
                ui_native_emit("gpu", down ? "key down shift" : "key up shift");
            }
            return event;
        }
        if ((event.modifierFlags & NSEventModifierFlagCommand) && event.type != NSEventTypeKeyUp) return event;
        NSString *name = gpu_key_name(event);
        if (!name) return event;
        if (event.type == NSEventTypeKeyDown && event.isARepeat) return nil;
        NSString *payload = [NSString stringWithFormat:@"key %@ %@", event.type == NSEventTypeKeyDown ? @"down" : @"up", name];
        ui_native_emit("gpu", payload.UTF8String);
        return typing || [name isEqualToString:@"escape"] ? event : nil;
    }];
    // Another window or app has the keyboard: the keys held are released.
    [NSNotificationCenter.defaultCenter addObserverForName:NSWindowDidResignKeyNotification object:nil queue:nil
                                                usingBlock:^(NSNotification *note) {
        if (liveView && note.object == liveView.window) ui_native_emit("gpu", "blur");
    }];
}
