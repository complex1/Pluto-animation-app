// One upright PNG on stdin, one JSON result on stdout. The caller owns the
// original image and chooses whether foreground extraction is necessary.
import Foundation
import Vision
import CoreImage
import ImageIO

private func readImage() -> CGImage? {
    let limit = 68 * 1024 * 1024
    let data = FileHandle.standardInput.readData(ofLength: limit + 1)
    guard data.count <= limit,
          data.starts(with: [137, 80, 78, 71, 13, 10, 26, 10]),
          let source = CGImageSourceCreateWithData(data as CFData, nil),
          CGImageSourceGetStatus(source) == .statusComplete,
          let info = CGImageSourceCopyPropertiesAtIndex(source, 0, nil) as? [CFString: Any],
          let width = info[kCGImagePropertyPixelWidth] as? Int,
          let height = info[kCGImagePropertyPixelHeight] as? Int,
          (1...4096).contains(width), (1...4096).contains(height),
          let image = CGImageSourceCreateImageAtIndex(source, 0, nil),
          image.width == width, image.height == height else { return nil }

    // Transparent cutouts often have black RGB outside the contour. Provide
    // a light background for pose and face detection on dark line artwork.
    guard image.alphaInfo != .none,
          let context = CGContext(data: nil, width: width, height: height,
                                  bitsPerComponent: 8, bytesPerRow: 0,
                                  space: CGColorSpaceCreateDeviceRGB(),
                                  bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)
        else { return image }
    let frame = CGRect(x: 0, y: 0, width: width, height: height)
    context.setFillColor(gray: 1, alpha: 1)
    context.fill(frame)
    context.draw(image, in: frame)
    return context.makeImage() ?? image
}

private func joints(_ pose: VNHumanBodyPoseObservation, _ size: CGSize) -> [String: [Double]] {
    let keys: [(String, VNHumanBodyPoseObservation.JointName)] = [
        ("nose", .nose), ("neck", .neck), ("leftEye", .leftEye), ("rightEye", .rightEye),
        ("leftShoulder", .leftShoulder), ("rightShoulder", .rightShoulder),
        ("leftElbow", .leftElbow), ("rightElbow", .rightElbow),
        ("leftWrist", .leftWrist), ("rightWrist", .rightWrist),
        ("leftHip", .leftHip), ("rightHip", .rightHip),
        ("leftKnee", .leftKnee), ("rightKnee", .rightKnee),
        ("leftAnkle", .leftAnkle), ("rightAnkle", .rightAnkle)
    ]
    var result: [String: [Double]] = [:]
    for (key, joint) in keys {
        guard let p = try? pose.recognizedPoint(joint),
              p.confidence > 0, p.confidence <= 1,
              (0...1).contains(p.x), (0...1).contains(p.y) else { continue }
        result[key] = [p.x * size.width, (1 - p.y) * size.height, Double(p.confidence)]
    }
    return result
}

// Vision reports bottom-left coordinates. Boxes below are top-left pixel
// bounds with an exclusive right and bottom, directly usable as crops.
private func face(_ observation: VNFaceObservation, _ size: CGSize) -> [String: [Int]]? {
    func box(_ rect: CGRect) -> [Int]? {
        let r = rect.intersection(CGRect(origin: .zero, size: size)).integral
        guard !r.isEmpty, !r.isInfinite else { return nil }
        return [Int(r.minX), Int(size.height - r.maxY), Int(r.maxX), Int(size.height - r.minY)]
    }
    let bounds = VNImageRectForNormalizedRect(observation.boundingBox, Int(size.width), Int(size.height))
    guard let bounds = box(bounds) else { return nil }
    var result = ["box": bounds]
    let landmarks = observation.landmarks
    for (name, region) in [("leftEye", landmarks?.leftEye), ("rightEye", landmarks?.rightEye),
                           ("leftBrow", landmarks?.leftEyebrow), ("rightBrow", landmarks?.rightEyebrow),
                           ("mouth", landmarks?.outerLips)] {
        guard let region = region, region.pointCount > 0 else { continue }
        var rect = CGRect.null
        for p in region.pointsInImage(imageSize: size) where p.x.isFinite && p.y.isFinite {
            rect = rect.union(CGRect(origin: p, size: .zero))
        }
        result[name] = box(rect)
    }
    return result
}

@available(macOS 14.0, *)
private func foreground(_ handler: VNImageRequestHandler, _ size: CGSize) throws -> String? {
    let request = VNGenerateForegroundInstanceMaskRequest()
    try handler.perform([request])
    guard let instances = request.results?.first, !instances.allInstances.isEmpty else { return nil }
    let buffer = try instances.generateScaledMaskForImage(forInstances: instances.allInstances,
                                                         from: handler)
    let mask = CIImage(cvPixelBuffer: buffer, options: [.colorSpace: NSNull()])
    guard mask.extent.size == size else { return nil }
    let context = CIContext(options: [.workingColorSpace: NSNull()])
    let png = context.pngRepresentation(of: mask, format: .L8, colorSpace: CGColorSpaceCreateDeviceGray())
    return png?.base64EncodedString()
}

private func analyze(_ image: CGImage) -> [String: Any] {
    let size = CGSize(width: image.width, height: image.height)
    let handler = VNImageRequestHandler(cgImage: image, orientation: .up)
    let body = VNDetectHumanBodyPoseRequest()
    let faces = VNDetectFaceLandmarksRequest()
    // A failed optional model must not erase successful observations.
    try? handler.perform([body])
    try? handler.perform([faces])
    let poses = body.results ?? []
    let largestFirst = (faces.results ?? []).sorted {
        $0.boundingBox.width * $0.boundingBox.height > $1.boundingBox.width * $1.boundingBox.height
    }
    var result: [String: Any] = ["people": poses.count, "faces": largestFirst.compactMap { face($0, size) }]
    if let best = poses.max(by: { $0.confidence < $1.confidence }) {
        result["joints"] = joints(best, size)
    }
    if #available(macOS 14.0, *), CommandLine.arguments.contains("--mask") {
        result["mask"] = try? foreground(handler, size)
    }
    return result
}

guard let image = readImage(),
      let json = try? JSONSerialization.data(withJSONObject: analyze(image), options: [.withoutEscapingSlashes]) else {
    FileHandle.standardOutput.write(Data("{\"error\":\"Expected an upright PNG up to 4096 px per side.\"}\n".utf8))
    exit(1)
}
FileHandle.standardOutput.write(json)
FileHandle.standardOutput.write(Data([10]))
