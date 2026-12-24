import Foundation
import AppKit
import CoreGraphics

struct RGB {
    let r: CGFloat
    let g: CGFloat
    let b: CGFloat
}

// Smoothly interpolates our 6-stop Indigo -> Blue -> Green -> Yellow -> Orange -> Red ramp
func rainbowColor(_ t: CGFloat) -> RGB {
    let stops: [RGB] = [
        RGB(r: 0.31, g: 0.27, b: 0.90), // Indigo
        RGB(r: 0.15, g: 0.39, b: 0.92), // Blue
        RGB(r: 0.09, g: 0.72, b: 0.38), // Green
        RGB(r: 0.92, g: 0.74, b: 0.05), // Yellow
        RGB(r: 0.98, g: 0.45, b: 0.09), // Orange
        RGB(r: 0.94, g: 0.24, b: 0.24)  // Red
    ]
    let clamped = max(0.0, min(1.0, t))
    let scaled = clamped * CGFloat(stops.count - 1)
    let idx = min(stops.count - 2, Int(floor(scaled)))
    let frac = scaled - CGFloat(idx)
    let a = stops[idx]
    let b = stops[idx + 1]
    return RGB(
        r: a.r + (b.r - a.r) * frac,
        g: a.g + (b.g - a.g) * frac,
        b: a.b + (b.b - a.b) * frac
    )
}

func cgColor(_ r: CGFloat, _ g: CGFloat, _ b: CGFloat, _ a: CGFloat = 1.0) -> CGColor {
    return CGColor(srgbRed: r, green: g, blue: b, alpha: a)
}

func sampleQuadBezier(_ p0: CGPoint, _ c: CGPoint, _ p1: CGPoint, steps: Int) -> [CGPoint] {
    var pts: [CGPoint] = []
    pts.reserveCapacity(steps + 1)
    for i in 0...steps {
        let t = CGFloat(i) / CGFloat(steps)
        let u = 1.0 - t
        let x = u * u * p0.x + 2.0 * u * t * c.x + t * t * p1.x
        let y = u * u * p0.y + 2.0 * u * t * c.y + t * t * p1.y
        pts.append(CGPoint(x: x, y: y))
    }
    return pts
}

func sampleCubicBezier(_ p0: CGPoint, _ c1: CGPoint, _ c2: CGPoint, _ p1: CGPoint, steps: Int) -> [CGPoint] {
    var pts: [CGPoint] = []
    pts.reserveCapacity(steps + 1)
    for i in 0...steps {
        let t = CGFloat(i) / CGFloat(steps)
        let u = 1.0 - t
        let uu = u * u
        let tt = t * t
        let x = uu * u * p0.x + 3.0 * uu * t * c1.x + 3.0 * u * tt * c2.x + tt * t * p1.x
        let y = uu * u * p0.y + 3.0 * uu * t * c1.y + 3.0 * u * tt * c2.y + tt * t * p1.y
        pts.append(CGPoint(x: x, y: y))
    }
    return pts
}

func drawTiltedGrid(in cg: CGContext, rect: CGRect, minorColor: CGColor, majorColor: CGColor, minorWidth: CGFloat, majorWidth: CGFloat) {
    cg.saveGState()
    cg.clip(to: rect)
    cg.translateBy(x: 512, y: 512)
    cg.rotate(by: -16.0 * .pi / 180.0)
    cg.translateBy(x: -512, y: -512)

    cg.setLineCap(.butt)
    cg.setStrokeColor(minorColor)
    cg.setLineWidth(minorWidth)
    for x in stride(from: -120, through: 1140, by: 46) {
        cg.move(to: CGPoint(x: CGFloat(x), y: -120))
        cg.addLine(to: CGPoint(x: CGFloat(x), y: 1140))
    }
    for y in stride(from: -120, through: 1140, by: 46) {
        cg.move(to: CGPoint(x: -120, y: CGFloat(y)))
        cg.addLine(to: CGPoint(x: 1140, y: CGFloat(y)))
    }
    cg.strokePath()

    cg.setStrokeColor(majorColor)
    cg.setLineWidth(majorWidth)
    for x in stride(from: -120, through: 1140, by: 138) {
        cg.move(to: CGPoint(x: CGFloat(x), y: -120))
        cg.addLine(to: CGPoint(x: CGFloat(x), y: 1140))
    }
    for y in stride(from: -120, through: 1140, by: 138) {
        cg.move(to: CGPoint(x: -120, y: CGFloat(y)))
        cg.addLine(to: CGPoint(x: 1140, y: CGFloat(y)))
    }
    cg.strokePath()
    cg.restoreGState()
}

func drawSmoothTrack(_ cg: CGContext, points: [CGPoint], tStart: CGFloat, tEnd: CGFloat, width: CGFloat, haloAlpha: CGFloat = 0.42) {
    guard points.count >= 2 else { return }

    // Subtle dark halo so colours pop cleanly on both light and dark basemap quadrants
    cg.saveGState()
    cg.setLineCap(.round)
    cg.setLineJoin(.round)
    cg.setStrokeColor(cgColor(0.05, 0.07, 0.11, haloAlpha))
    cg.setLineWidth(width + 7.5)
    cg.move(to: points[0])
    for i in 1..<points.count {
        cg.addLine(to: points[i])
    }
    cg.strokePath()
    cg.restoreGState()

    // Smoothly coloured foreground segments
    cg.saveGState()
    cg.setLineCap(.round)
    cg.setLineWidth(width)
    let count = points.count - 1
    for i in 0..<count {
        let t = tStart + (tEnd - tStart) * (CGFloat(i) / CGFloat(max(1, count - 1)))
        let c = rainbowColor(t)
        cg.setStrokeColor(cgColor(c.r, c.g, c.b, 0.96))
        cg.move(to: points[i])
        cg.addLine(to: points[i + 1])
        cg.strokePath()
    }
    cg.restoreGState()
}

func drawParticle(_ cg: CGContext, at pt: CGPoint, radius: CGFloat, color: RGB) {
    cg.saveGState()
    // Outer soft glow
    let glowRect = CGRect(x: pt.x - radius * 2.2, y: pt.y - radius * 2.2, width: radius * 4.4, height: radius * 4.4)
    cg.setFillColor(cgColor(color.r, color.g, color.b, 0.38))
    cg.fillEllipse(in: glowRect)

    // Crisp rim
    let rimRect = CGRect(x: pt.x - radius * 1.25, y: pt.y - radius * 1.25, width: radius * 2.5, height: radius * 2.5)
    cg.setFillColor(cgColor(0.06, 0.08, 0.12, 0.85))
    cg.fillEllipse(in: rimRect)

    // Bright core
    let coreRect = CGRect(x: pt.x - radius, y: pt.y - radius, width: radius * 2.0, height: radius * 2.0)
    cg.setFillColor(cgColor(1.0, 1.0, 1.0, 0.98))
    cg.fillEllipse(in: coreRect)
    cg.restoreGState()
}

func renderIcon(pixelSize: Int) -> Data {
    guard let rep = NSBitmapImageRep(
        bitmapDataPlanes: nil,
        pixelsWide: pixelSize,
        pixelsHigh: pixelSize,
        bitsPerSample: 8,
        samplesPerPixel: 4,
        hasAlpha: true,
        isPlanar: false,
        colorSpaceName: .deviceRGB,
        bytesPerRow: 0,
        bitsPerPixel: 0
    ) else {
        fatalError("Failed to allocate bitmap")
    }
    rep.size = NSSize(width: pixelSize, height: pixelSize)

    NSGraphicsContext.saveGraphicsState()
    guard let nsCtx = NSGraphicsContext(bitmapImageRep: rep) else {
        fatalError("Failed to create graphics context")
    }
    NSGraphicsContext.current = nsCtx
    let cg = nsCtx.cgContext

    let scale = CGFloat(pixelSize) / 1024.0
    cg.scaleBy(x: scale, y: scale)
    cg.clear(CGRect(x: 0, y: 0, width: 1024, height: 1024))

    // Standard macOS squircle bounds inside 1024x1024 canvas
    let iconRect = CGRect(x: 100, y: 100, width: 824, height: 824)
    let squircle = CGPath(roundedRect: iconRect, cornerWidth: 185, cornerHeight: 185, transform: nil)

    // Outer drop shadow
    cg.saveGState()
    cg.setShadow(offset: CGSize(width: 0, height: -14), blur: 28, color: cgColor(0.0, 0.0, 0.0, 0.45))
    cg.setFillColor(cgColor(0.08, 0.10, 0.14, 1.0))
    cg.addPath(squircle)
    cg.fillPath()
    cg.restoreGState()

    // Clip to squircle for all map quadrants and tracks
    cg.saveGState()
    cg.addPath(squircle)
    cg.clip()

    let qTopLeft     = CGRect(x: 100, y: 512, width: 412, height: 412)
    let qTopRight    = CGRect(x: 512, y: 512, width: 412, height: 412)
    let qBottomLeft  = CGRect(x: 100, y: 100, width: 412, height: 412)
    let qBottomRight = CGRect(x: 512, y: 100, width: 412, height: 412)

    // 1. Top-Left: OpenStreetMap (Dark Inverted)
    cg.saveGState()
    cg.setFillColor(cgColor(0.08, 0.10, 0.15))
    cg.fill(qTopLeft)
    cg.clip(to: qTopLeft)
    cg.setFillColor(cgColor(0.11, 0.17, 0.25))
    cg.fillEllipse(in: CGRect(x: 80, y: 690, width: 220, height: 140))
    drawTiltedGrid(
        in: cg, rect: qTopLeft,
        minorColor: cgColor(0.15, 0.19, 0.26, 0.9),
        majorColor: cgColor(0.24, 0.29, 0.39, 0.95),
        minorWidth: 3.5, majorWidth: 7.5
    )
    cg.restoreGState()

    // 2. Top-Right: Satellite / Google Aerial
    cg.saveGState()
    cg.clip(to: qTopRight)
    let satGrad = CGGradient(
        colorsSpace: CGColorSpaceCreateDeviceRGB(),
        colors: [
            cgColor(0.10, 0.17, 0.12),
            cgColor(0.14, 0.22, 0.16),
            cgColor(0.09, 0.14, 0.18)
        ] as CFArray,
        locations: [0.0, 0.55, 1.0]
    )!
    cg.drawLinearGradient(satGrad, start: CGPoint(x: 512, y: 924), end: CGPoint(x: 924, y: 512), options: [])
    // Organic forest canopy & park shapes
    cg.setFillColor(cgColor(0.16, 0.28, 0.17, 0.85))
    cg.fillEllipse(in: CGRect(x: 610, y: 680, width: 210, height: 160))
    cg.setFillColor(cgColor(0.19, 0.32, 0.19, 0.70))
    cg.fillEllipse(in: CGRect(x: 700, y: 550, width: 170, height: 140))
    // Subtle dark harbour corner
    cg.setFillColor(cgColor(0.08, 0.14, 0.20, 0.90))
    cg.fillEllipse(in: CGRect(x: 760, y: 770, width: 210, height: 180))
    // Faint aerial avenues
    drawTiltedGrid(
        in: cg, rect: qTopRight,
        minorColor: cgColor(0.22, 0.25, 0.23, 0.55),
        majorColor: cgColor(0.32, 0.35, 0.32, 0.75),
        minorWidth: 3.0, majorWidth: 6.5
    )
    cg.restoreGState()

    // 3. Bottom-Left: OpenStreetMap (Colour)
    cg.saveGState()
    cg.clip(to: qBottomLeft)
    cg.setFillColor(cgColor(0.95, 0.94, 0.91))
    cg.fill(qBottomLeft)
    // Green park & blue lake corner
    cg.setFillColor(cgColor(0.79, 0.92, 0.71))
    cg.fillEllipse(in: CGRect(x: 240, y: 270, width: 190, height: 150))
    cg.setFillColor(cgColor(0.66, 0.83, 0.90))
    cg.fillEllipse(in: CGRect(x: 70, y: 60, width: 240, height: 175))
    drawTiltedGrid(
        in: cg, rect: qBottomLeft,
        minorColor: cgColor(1.0, 1.0, 1.0, 0.95),
        majorColor: cgColor(0.97, 0.82, 0.43, 0.98),
        minorWidth: 4.5, majorWidth: 9.0
    )
    cg.restoreGState()

    // 4. Bottom-Right: OpenTopoMap / Terrain
    cg.saveGState()
    cg.clip(to: qBottomRight)
    cg.setFillColor(cgColor(0.93, 0.90, 0.83))
    cg.fill(qBottomRight)
    cg.setFillColor(cgColor(0.83, 0.89, 0.74, 0.85))
    cg.fillEllipse(in: CGRect(x: 610, y: 230, width: 240, height: 200))
    // Topographic contour rings
    cg.setStrokeColor(cgColor(0.70, 0.58, 0.42, 0.58))
    cg.setLineWidth(3.0)
    for step in 0..<6 {
        let inset = CGFloat(step) * 30.0
        cg.strokeEllipse(in: CGRect(x: 565 + inset * 0.8, y: 155 + inset * 0.7,
                                    width: 330 - inset * 1.5, height: 290 - inset * 1.4))
    }
    // Thin topo stream
    cg.setStrokeColor(cgColor(0.56, 0.75, 0.88, 0.95))
    cg.setLineWidth(6.5)
    cg.setLineCap(.round)
    cg.move(to: CGPoint(x: 512, y: 210))
    cg.addCurve(to: CGPoint(x: 924, y: 315),
                control1: CGPoint(x: 640, y: 280),
                control2: CGPoint(x: 780, y: 220))
    cg.strokePath()
    cg.restoreGState()

    // Subtle crisp quadrant crossbars
    cg.saveGState()
    cg.setStrokeColor(cgColor(0.08, 0.10, 0.14, 0.45))
    cg.setLineWidth(2.5)
    cg.move(to: CGPoint(x: 512, y: 100))
    cg.addLine(to: CGPoint(x: 512, y: 924))
    cg.move(to: CGPoint(x: 100, y: 512))
    cg.addLine(to: CGPoint(x: 924, y: 512))
    cg.strokePath()
    cg.restoreGState()

    // 5. Smoothly Coloured GPS Tracks Spanning All Four Quadrants
    // Track A: Sweeping diagonal corridor (Bottom-Left -> Top-Right)
    let trackA = sampleCubicBezier(
        CGPoint(x: 165, y: 190),
        CGPoint(x: 340, y: 330),
        CGPoint(x: 585, y: 560),
        CGPoint(x: 840, y: 815),
        steps: 96
    )
    drawSmoothTrack(cg, points: trackA, tStart: 0.02, tEnd: 0.98, width: 16.0)

    // Track B: Flowing S-curve across Top-Left -> Bottom-Right
    let trackB = sampleCubicBezier(
        CGPoint(x: 195, y: 830),
        CGPoint(x: 420, y: 740),
        CGPoint(x: 560, y: 340),
        CGPoint(x: 835, y: 235),
        steps: 96
    )
    drawSmoothTrack(cg, points: trackB, tStart: 0.18, tEnd: 0.88, width: 14.0)

    // Track C: Tilted arterial cross-route (Bottom-Left -> Top-Left -> Top-Right)
    let trackC1 = sampleQuadBezier(
        CGPoint(x: 245, y: 170),
        CGPoint(x: 300, y: 470),
        CGPoint(x: 365, y: 775),
        steps: 56
    )
    let trackC2 = sampleQuadBezier(
        CGPoint(x: 365, y: 775),
        CGPoint(x: 550, y: 730),
        CGPoint(x: 770, y: 650),
        steps: 56
    )
    drawSmoothTrack(cg, points: trackC1 + trackC2.dropFirst(), tStart: 0.08, tEnd: 0.72, width: 11.5)

    // Track D: Lower cross-town ride (Bottom-Left -> Bottom-Right)
    let trackD = sampleQuadBezier(
        CGPoint(x: 160, y: 385),
        CGPoint(x: 490, y: 340),
        CGPoint(x: 855, y: 425),
        steps: 72
    )
    drawSmoothTrack(cg, points: trackD, tStart: 0.30, tEnd: 0.94, width: 11.0)

    // Glowing particle heads at leading endpoints
    drawParticle(cg, at: trackA.last!, radius: 13.0, color: rainbowColor(0.98))
    drawParticle(cg, at: trackB.last!, radius: 11.5, color: rainbowColor(0.88))
    drawParticle(cg, at: trackC2.last!, radius: 10.0, color: rainbowColor(0.72))
    drawParticle(cg, at: trackD.last!, radius: 10.0, color: rainbowColor(0.94))

    // Subtle specular inner edge around squircle
    cg.saveGState()
    cg.addPath(squircle)
    cg.setStrokeColor(cgColor(1.0, 1.0, 1.0, 0.22))
    cg.setLineWidth(4.0)
    cg.strokePath()
    cg.restoreGState()

    cg.restoreGState() // end squircle clip
    NSGraphicsContext.restoreGraphicsState()

    guard let pngData = rep.representation(using: .png, properties: [:]) else {
        fatalError("Failed to encode PNG")
    }
    return pngData
}

let outputIcns = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "resources/RunParticles.icns"
let fm = FileManager.default
let tempIconset = URL(fileURLWithPath: NSTemporaryDirectory())
    .appendingPathComponent("RunParticlesPlus-\(UUID().uuidString).iconset")

try fm.createDirectory(at: tempIconset, withIntermediateDirectories: true)

let specs: [(String, Int)] = [
    ("icon_16x16.png", 16),
    ("icon_16x16@2x.png", 32),
    ("icon_32x32.png", 32),
    ("icon_32x32@2x.png", 64),
    ("icon_128x128.png", 128),
    ("icon_128x128@2x.png", 256),
    ("icon_256x256.png", 256),
    ("icon_256x256@2x.png", 512),
    ("icon_512x512.png", 512),
    ("icon_512x512@2x.png", 1024)
]

for (filename, px) in specs {
    let data = renderIcon(pixelSize: px)
    try data.write(to: tempIconset.appendingPathComponent(filename))
}

let proc = Process()
proc.executableURL = URL(fileURLWithPath: "/usr/bin/iconutil")
proc.arguments = ["-c", "icns", tempIconset.path, "-o", outputIcns]
try proc.run()
proc.waitUntilExit()

try? fm.removeItem(at: tempIconset)

if proc.terminationStatus != 0 {
    fatalError("iconutil exited with status \(proc.terminationStatus)")
}
print("Generated \(outputIcns) successfully.")
