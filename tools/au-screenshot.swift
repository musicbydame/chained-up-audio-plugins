// au-screenshot: loads an installed Audio Unit, plays a synthetic 124 BPM loop through it (output
// muted), opens the plug-in's own editor in a real window and captures it with `screencapture`.
//
//   swift tools/au-screenshot.swift <type> <subtype> <out.png> [seconds=5] [preset index]
//   e.g. swift tools/au-screenshot.swift aufx Umbr docs/images/velvet.png
//
// The terminal running it needs Screen Recording permission.
import AVFoundation
import AppKit
import CoreAudioKit

func fourCC(_ s: String) -> OSType { s.utf8.reduce(0) { ($0 << 8) | OSType($1) } }

let args = CommandLine.arguments
guard args.count >= 4 else { print("usage: au-screenshot <type> <subtype> <out.png> [seconds] [preset]"); exit(2) }
let type = args[1], out = args[3]
let seconds = args.count > 4 ? Double(args[4]) ?? 5 : 5
let presetIndex = args.count > 5 ? Int(args[5]) : nil
let desc = AudioComponentDescription(componentType: fourCC(type), componentSubType: fourCC(args[2]),
                                     componentManufacturer: fourCC("Chup"), componentFlags: 0, componentFlagsMask: 0)

let sr = 48000.0, bpm = 124.0
let format = AVAudioFormat(standardFormatWithSampleRate: sr, channels: 2)!

// Four bars of kick, hats, saw bass and a minor-chord pad, so meters and spectra have something to show.
func makeLoop() -> AVAudioPCMBuffer {
    let beat = 60.0 / bpm, frames = AVAudioFrameCount(16 * beat * sr)
    let buf = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: frames)!
    buf.frameLength = frames
    let l = buf.floatChannelData![0], r = buf.floatChannelData![1]
    let bassNotes: [Double] = [55, 55, 65.41, 49]          // A1 A1 C2 G1, one per bar
    let pad: [Double] = [220, 261.63, 329.63, 392]
    var seed: UInt32 = 1
    for i in 0..<Int(frames) {
        let t = Double(i) / sr, inBeat = t.truncatingRemainder(dividingBy: beat)
        let bar = min(Int(t / (4 * beat)), 3)
        let kick = sin(2 * .pi * (50 * inBeat + 60 * (1 - exp(-inBeat * 30)) / 30)) * exp(-inBeat * 9)
        let eighth = t.truncatingRemainder(dividingBy: beat / 2)
        seed = seed &* 1664525 &+ 1013904223
        let hat = (Double(seed) / Double(UInt32.max) * 2 - 1) * exp(-eighth * 60) * 0.25
        let f = bassNotes[bar], phase = (t * f).truncatingRemainder(dividingBy: 1)
        let bass = (2 * phase - 1) * 0.3 * (1 - exp(-inBeat * 40))
        let padL = pad.enumerated().reduce(0.0) { $0 + sin(2 * .pi * $1.element * t * (1 + 0.002 * Double($1.offset))) } * 0.06
        let padR = pad.reduce(0.0) { $0 + sin(2 * .pi * $1 * t * 1.003) } * 0.06
        l[i] = Float(kick * 0.8 + hat * 0.6 + bass + padL)
        r[i] = Float(kick * 0.8 + hat + bass + padR)
    }
    return buf
}

let app = NSApplication.shared
app.setActivationPolicy(.regular)
let engine = AVAudioEngine()
let player = AVAudioPlayerNode()
var window: NSWindow?

AVAudioUnit.instantiate(with: desc, options: []) { unit, error in
    guard let unit else { print("cannot load \(type) \(args[2]): \(String(describing: error))"); exit(1) }
    let au = unit.auAudioUnit
    print("presets:", (au.factoryPresets ?? []).enumerated().map { "\($0.offset)=\($0.element.name)" }.joined(separator: ", "))
    if let i = presetIndex, let presets = au.factoryPresets, i < presets.count { au.currentPreset = presets[i] }
    // Host transport: playing at 124 BPM, so tempo-synced and MIDI-generating plug-ins run.
    var start: Double?
    au.transportStateBlock = { flags, pos, _, _ in
        flags?.pointee = [.changed, .moving]
        pos?.pointee = 0
        return true
    }
    au.musicalContextBlock = { tempo, num, den, beatPos, offset, downbeat in
        tempo?.pointee = bpm; num?.pointee = 4; den?.pointee = 4; offset?.pointee = 0
        let now = CACurrentMediaTime(); if start == nil { start = now }
        let beats = (now - start!) * bpm / 60
        beatPos?.pointee = beats; downbeat?.pointee = (beats / 4).rounded(.down) * 4
        return true
    }
    engine.attach(unit)
    if type != "aumi" {                               // MIDI FX have no audio path; just show the editor
        if type == "aumu" {
            engine.connect(unit, to: engine.mainMixerNode, format: format)
        } else {
            engine.attach(player)
            engine.connect(player, to: unit, format: format)
            engine.connect(unit, to: engine.mainMixerNode, format: format)
        }
        engine.mainMixerNode.outputVolume = 0
        do { try engine.start() } catch { print("engine: \(error)"); exit(1) }
        if type != "aumu" { player.scheduleBuffer(makeLoop(), at: nil, options: .loops); player.play() }
    } else {
        try? au.allocateRenderResources()
    }
    au.requestViewController { vc in
        guard let vc else { print("no editor view"); exit(1) }
        let size = vc.view.frame.size == .zero ? vc.preferredContentSize : vc.view.frame.size
        let w = NSWindow(contentRect: NSRect(origin: .zero, size: size), styleMask: [.titled], backing: .buffered, defer: false)
        w.contentViewController = vc
        w.setContentSize(size)
        w.center()
        CGWarpMouseCursorPosition(CGPoint(x: 2, y: 400))   // keep the pointer off the editor so no hover/tooltip is captured
        w.makeKeyAndOrderFront(nil)
        app.activate(ignoringOtherApps: true)
        window = w
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds) {
            let p = Process()
            p.executableURL = URL(fileURLWithPath: "/usr/sbin/screencapture")
            // -o drops the window shadow; the title bar is cropped below so only the editor remains.
            p.arguments = ["-o", "-x", "-l", String(w.windowNumber), out]
            try? p.run(); p.waitUntilExit()
            let titleBar = w.frame.height - w.contentLayoutRect.height
            if p.terminationStatus == 0, let img = NSImage(contentsOfFile: out),
               let cg = img.cgImage(forProposedRect: nil, context: nil, hints: nil) {
                let scale = CGFloat(cg.height) / w.frame.height
                let crop = cg.cropping(to: CGRect(x: 0, y: Int(titleBar * scale), width: cg.width, height: cg.height - Int(titleBar * scale)))!
                try? NSBitmapImageRep(cgImage: crop).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
                print("wrote \(out) \(crop.width)x\(crop.height)")
                exit(0)
            }
            print("screencapture failed (Screen Recording permission?)"); exit(1)
        }
    }
}
app.run()
