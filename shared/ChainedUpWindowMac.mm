#include "ChainedUpWindow.h"
#include "ChainedUpV6.h"
#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

namespace cua {

namespace v6 {
bool reduceMotion() { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion; }
}

bool blendHostTitleBar(juce::Component& editor, int designW) {
    auto* peer = editor.getPeer();
    if (peer == nullptr || editor.getWidth() <= 0) return false;
    NSView* view = (NSView*) peer->getNativeHandle();
    NSWindow* win = view.window;
    if (win == nil) return false;
    if ((win.styleMask & NSWindowStyleMaskTitled) == 0) return true; // nothing to blend
    NSView* bar = [win standardWindowButton:NSWindowCloseButton].superview;
    if (bar == nil || bar.bounds.size.height <= 0) return false;

    // strip in design units: the editor's top edge meets the bar's bottom edge
    const NSRect inWin = [view convertRect:view.bounds toView:nil];
    // only when the editor meets the title bar; hosts with their own toolbar above it (Logic) keep theirs
    if (std::abs(NSMaxY(inWin) - NSMaxY(win.contentLayoutRect)) > 1.0) return true;
    const CGFloat barW = bar.bounds.size.width, barH = bar.bounds.size.height, bs = win.backingScaleFactor;
    const float scale = (float) editor.getWidth() / (float) designW;
    const int pw = juce::roundToInt(barW * bs), ph = juce::roundToInt(barH * bs);
    juce::Image img(juce::Image::RGB, pw, ph, false);
    {
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(scale).translated((float) inWin.origin.x, (float) barH).scaled((float) bs));
        const juce::Rectangle<float> strip((float) -inWin.origin.x / scale, (float) -barH / scale, (float) barW / scale, (float) barH / scale);
        v6::titleStrip(g, strip, (float) designW);
    }

    NSBitmapImageRep* rep = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:pw pixelsHigh:ph bitsPerSample:8
                                                                samplesPerPixel:3 hasAlpha:NO isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                                                                    bytesPerRow:pw * 3 bitsPerPixel:24] autorelease];
    {
        const juce::Image::BitmapData px(img, juce::Image::BitmapData::readOnly);
        unsigned char* out = rep.bitmapData;
        for (int y = 0; y < ph; ++y)
            for (int x = 0; x < pw; ++x, out += 3) {
                const auto c = px.getPixelColour(x, y);
                out[0] = c.getRed(); out[1] = c.getGreen(); out[2] = c.getBlue();
            }
    }
    rep = [rep bitmapImageRepByRetaggingWithColorSpace:NSColorSpace.sRGBColorSpace];

    // a layer, not a view: it never takes the clicks that drag the window
    bar.wantsLayer = YES;
    CALayer* layer = nil;
    for (CALayer* l in bar.layer.sublayers)
        if ([l.name isEqualToString:@"cua.titlestrip"]) layer = l;
    if (layer == nil) {
        layer = [CALayer layer];
        layer.name = @"cua.titlestrip";
        layer.contentsGravity = kCAGravityResize;
        layer.autoresizingMask = kCALayerWidthSizable | kCALayerHeightSizable;
        [bar.layer insertSublayer:layer atIndex:0];
    }
    [CATransaction begin];
    [CATransaction setDisableActions:YES]; // no fade on every resize step
    layer.frame = bar.layer.bounds;
    layer.contents = (id) rep.CGImage;
    [CATransaction commit];

    win.titlebarAppearsTransparent = YES;
    win.titleVisibility = NSWindowTitleHidden;
    v6::setPanelInTitleBar(true);
    editor.repaint();
    return true;
}

SpaceKey::SpaceKey(juce::Component& editor, std::function<bool(bool)> onSpace) {
    auto* ed = &editor;
    monitor = [[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown | NSEventMaskKeyUp handler:^NSEvent*(NSEvent* e) {
        if (e.keyCode != 49) return e; // the space bar
        if (e.type == NSEventTypeKeyUp) {
            const bool ours = held;
            held = false;
            return ours ? nil : e;
        }
        const auto mods = NSEventModifierFlagCommand | NSEventModifierFlagControl | NSEventModifierFlagOption | NSEventModifierFlagShift;
        auto* peer = ed->getPeer();
        if (peer == nullptr || (e.modifierFlags & mods) != 0) return e;
        NSWindow* win = ((NSView*) peer->getNativeHandle()).window;
        if (win == nil || e.window != win) return e;
        if (dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()) != nullptr
            || [win.firstResponder isKindOfClass:[NSText class]]) return e;
        if (!onSpace(e.isARepeat)) return e;
        held = true;
        return nil;
    }] retain];
}

SpaceKey::~SpaceKey() {
    [NSEvent removeMonitor:(id) monitor];
    [(id) monitor release];
}

} // namespace cua
