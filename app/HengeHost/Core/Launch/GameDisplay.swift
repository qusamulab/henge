import CoreGraphics
import QuartzCore

/// The layers a guest draws into, bottom first: the GLES surface, what the app draws into its SurfaceView with
/// a Canvas, and the views of a Java Activity.
final class GameDisplay: @unchecked Sendable {
    let surface = CAEAGLLayer()
    let scale: CGFloat
    private let planes = [CALayer(), CALayer()]
    /// A NativeActivity's surface fills the window; a Java Activity places it where its SurfaceView is.
    private var placed = false

    private let lock = NSLock()
    private var pending: [Int: CGImage?] = [:]

    init(scale: CGFloat) {
        self.scale = scale
        surface.isOpaque = true
        surface.contentsScale = scale
        surface.drawableProperties = [kEAGLDrawablePropertyRetainedBacking: false,
                                      kEAGLDrawablePropertyColorFormat: kEAGLColorFormatRGBA8]
        for plane in planes { plane.contentsScale = scale }
    }

    func attach(to layer: CALayer) {
        layer.addSublayer(surface)
        for plane in planes { layer.addSublayer(plane) }
    }

    func layout(in bounds: CGRect) {
        withoutAnimation {
            planes[Int(VM_HOST_PLANE_WINDOW.rawValue)].frame = bounds
            if !placed { setSurfaceFrame(bounds) }
        }
    }

    private func setSurfaceFrame(_ frame: CGRect) {
        surface.frame = frame
        planes[Int(VM_HOST_PLANE_SURFACE.rawValue)].frame = frame
    }

    private func withoutAnimation(_ change: () -> Void) {
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        change()
        CATransaction.commit()
    }

    // MARK: Called on guest threads

    /// Returns once the layer has its new size, because the guest sizes its framebuffer by it.
    func place(x: Int32, y: Int32, width: Int32, height: Int32) {
        let frame = CGRect(x: CGFloat(x) / scale, y: CGFloat(y) / scale, width: CGFloat(width) / scale, height: CGFloat(height) / scale)
        DispatchQueue.main.sync {
            placed = true
            withoutAnimation { setSurfaceFrame(frame) }
        }
    }

    /// Copies the pixels and shows them on the next turn of the main loop; only the newest frame of a plane counts.
    func present(plane: Int, pixels: UnsafePointer<UInt32>?, width: Int, height: Int) {
        let image = pixels.flatMap { Self.image($0, width: width, height: height) }
        lock.lock()
        let scheduled = !pending.isEmpty
        pending[plane] = .some(image)
        lock.unlock()
        if !scheduled { DispatchQueue.main.async { self.showPending() } }
    }

    private func showPending() {
        lock.lock()
        let images = pending
        pending = [:]
        lock.unlock()
        withoutAnimation {
            for (plane, image) in images { planes[plane].contents = image }
        }
    }

    private static func image(_ pixels: UnsafePointer<UInt32>, width: Int, height: Int) -> CGImage? {
        let data = Data(bytes: pixels, count: width * height * 4)
        guard let provider = CGDataProvider(data: data as CFData), let space = CGColorSpace(name: CGColorSpace.sRGB) else { return nil }
        let format = CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        return CGImage(width: width, height: height, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: width * 4, space: space,
                       bitmapInfo: format, provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
    }
}
