#include "ChainedUpWindow.h"
#import <Cocoa/Cocoa.h>

namespace cua {

void blendHostTitleBar(juce::Component& editor) {
    auto* peer = editor.getPeer();
    const int w = editor.getWidth();
    if (peer == nullptr || w <= 0) return;
    NSWindow* win = [(NSView*) peer->getNativeHandle() window];
    if (win == nil || (win.styleMask & NSWindowStyleMaskTitled) == 0) return;

    // the editor's top pixel row, tiled up through the title bar, so the seam disappears
    const auto row = editor.createComponentSnapshot({ 0, 0, w, 1 }, false, 1.0f);
    NSBitmapImageRep* rep = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:w pixelsHigh:1 bitsPerSample:8
                                                                samplesPerPixel:3 hasAlpha:NO isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
                                                                    bytesPerRow:w * 3 bitsPerPixel:24] autorelease];
    unsigned char* px = rep.bitmapData;
    for (int x = 0; x < w; ++x) {
        const auto c = row.getPixelAt(x, 0);
        px[x * 3] = c.getRed(); px[x * 3 + 1] = c.getGreen(); px[x * 3 + 2] = c.getBlue();
    }
    rep = [rep bitmapImageRepByRetaggingWithColorSpace:NSColorSpace.sRGBColorSpace];
    NSImage* img = [[[NSImage alloc] initWithSize:NSMakeSize(w, 1)] autorelease];
    [img addRepresentation:rep];

    win.titlebarAppearsTransparent = YES;
    win.titleVisibility = NSWindowTitleHidden;
    win.backgroundColor = [NSColor colorWithPatternImage:img];
}

} // namespace cua
