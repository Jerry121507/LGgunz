import AppKit
import ImageIO
import UniformTypeIdentifiers

enum Wallpaper {
    static let directory = URL.applicationSupportDirectory
        .appendingPathComponent(checkInstall ? "local.jerry.gunz.check" : "local.jerry.gunz.town", isDirectory:true)
    static let file = directory.appendingPathComponent("Lobby.jpg")
    static var installed: Bool { FileManager.default.isReadableFile(atPath:file.path) }
    static let formats: [UTType] = [.jpeg, .png, .heic, .webP]

    // A single, orientation-corrected local copy keeps the original path and metadata private.
    static func install(_ url: URL) throws {
        let info = try url.resourceValues(forKeys:[.fileSizeKey,.isRegularFileKey])
        guard info.isRegularFile == true, let size=info.fileSize, size > 0, size <= 64*1024*1024,
              let source = CGImageSourceCreateWithURL(url as CFURL, nil),
              let type = CGImageSourceGetType(source),
              formats.contains(where: { $0.identifier == type as String }),
              let props = CGImageSourceCopyPropertiesAtIndex(source,0,nil) as? [CFString:Any],
              let w=props[kCGImagePropertyPixelWidth] as? Int, let h=props[kCGImagePropertyPixelHeight] as? Int,
              w>0, h>0, w<=100_000_000/h else {throw CocoaError(.fileReadCorruptFile)}
        let options: [CFString:Any] = [kCGImageSourceCreateThumbnailFromImageAlways:true,
            kCGImageSourceCreateThumbnailWithTransform:true, kCGImageSourceThumbnailMaxPixelSize:min(4096,max(w,h))]
        let bytes = NSMutableData()
        guard let image = CGImageSourceCreateThumbnailAtIndex(source,0,options as CFDictionary),
              let output = CGImageDestinationCreateWithData(bytes,UTType.jpeg.identifier as CFString,1,nil)
        else {throw CocoaError(.fileReadCorruptFile)}
        CGImageDestinationAddImage(output,image,[kCGImageDestinationLossyCompressionQuality:0.94] as CFDictionary)
        guard CGImageDestinationFinalize(output) else {throw CocoaError(.fileWriteUnknown)}
        try FileManager.default.createDirectory(at:directory,withIntermediateDirectories:true)
        try (bytes as Data).write(to:file,options:.atomic)
    }

    static func reset() throws {
        if FileManager.default.fileExists(atPath:file.path) {try FileManager.default.removeItem(at:file)}
    }
}

extension Game {
    func wallpaperChanged(_ status:String) {
        view.evaluateJavaScript("window.wallpaperChanged?.(\(Wallpaper.installed), '\(status)')")
    }
    func chooseWallpaper() {
        guard window.attachedSheet == nil else {wallpaperChanged("cancel"); return}
        let panel = NSOpenPanel()
        panel.title = "选择大厅背景图"
        panel.prompt = "使用图片"
        panel.allowedContentTypes = Wallpaper.formats
        panel.canChooseDirectories = false
        panel.allowsMultipleSelection = false
        panel.beginSheetModal(for:window) { [weak self] result in
            guard let self else {return}
            guard result == .OK, let url=panel.url else {self.wallpaperChanged("cancel"); return}
            Task {
                do {
                    try await Task.detached(priority:.userInitiated) {try Wallpaper.install(url)}.value
                    self.wallpaperChanged("ok")
                } catch {self.wallpaperChanged("error")}
            }
        }
    }
}
