import Foundation

struct LocalMap: Encodable {
    let name: String
    let size: Int
    let external: Bool
    var file: URL? = nil
    var preview = false
    enum CodingKeys: String, CodingKey { case name, size, external, preview }
    var path: String { "Maps/" + name.lowercased() + ".mrs" }
}

// Only data files can be overridden. HTML, scripts and WASM always come from the app.
final class Library {
    let root = Bundle.main.bundleURL.deletingLastPathComponent().resolvingSymlinksInPath()
    private let fm = FileManager.default
    private(set) var maps: [LocalMap] = []
    private(set) var overrides: [String: URL] = [:]
    private(set) var problems: [String] = []
    private var selected: [String: URL] = [:]
    private var previews: [String: URL] = [:]
    private let signatures: [[UInt8]: [[UInt8]]] = [
        [0x50,0x4b,0x03,0x04]: [[0x50,0x4b,0x05,0x06]],
        [0,0,0x84,0x85]: [[7,2,3,5], [0x50,0x4b,0x05,0x06]],
        [0x7d,0xa5,0xe7,0xdf]: [[0xbf,0xef,0xe7,0xd7]]
    ]
    private func local(_ file: URL) -> Bool {
        guard file.standardizedFileURL.resolvingSymlinksInPath().path == file.path,
              file.path.hasPrefix(root.path + "/") else { return false }
        return (try? file.resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true
    }
    private func size(_ file: URL, mapName: String? = nil) -> Int? {
        guard local(file), let n = try? file.resourceValues(forKeys:[.fileSizeKey]).fileSize,
              n >= 32, n <= 128*1024*1024, let f = try? FileHandle(forReadingFrom: file) else {return nil}
        defer { try? f.close() }
        do {
            let first = try f.read(upToCount:4) ?? Data()
            if file.pathExtension.lowercased() == "ogg" {return first == Data("OggS".utf8) ? n : nil}
            guard let endings = signatures[Array(first)] else {return nil}
            try f.seek(toOffset:UInt64(n - 22))
            let tail = Array(try f.read(upToCount:22) ?? Data())
            guard tail.count == 22, endings.contains(Array(tail.prefix(4))) else {return nil}
            // Check the MZip directory before handing a third-party archive to the engine.
            let mrs2 = first.first == 0x7d
            func directoryBytes(_ bytes: [UInt8]) -> [UInt8] {
                if !mrs2 {return bytes}
                return bytes.map { ~(($0 >> 3) | ($0 << 5)) }
            }
            func word(_ a:[UInt8],_ i:Int) -> Int {Int(a[i]) + 256*Int(a[i+1])}
            func long(_ a:[UInt8],_ i:Int) -> Int {word(a,i) + 65536*word(a,i+2)}
            let footer = directoryBytes(tail)
            let count = word(footer,10), length = long(footer,12)
            guard count > 0, count == word(footer,8), length >= count*46,
                  length <= min(n-22,16*1024*1024), long(footer,16) == n-22-length else {return nil}
            try f.seek(toOffset:UInt64(n-22-length))
            let entries = directoryBytes(Array(try f.read(upToCount:length) ?? Data()))
            guard entries.count == length else {return nil}
            var offset = 0, expanded = 0, found = mapName == nil
            for _ in 0..<count {
                guard offset + 46 <= length, [0x02014b50,0x05024b80].contains(long(entries,offset)),
                      [0,8].contains(word(entries,offset+10)) else {return nil}
                let nameLength = word(entries,offset+28)
                let end = offset + 46 + nameLength
                expanded += long(entries,offset+24)
                guard nameLength > 0, nameLength < 216, end <= length, expanded <= 512*1024*1024,
                      long(entries,offset+42)+30+long(entries,offset+20) <= n-22-length else {return nil}
                if let name = mapName, !found {
                    let path = String(decoding:entries[(offset+46)..<end],as:UTF8.self)
                    found = path.lowercased() == name.lowercased()+".rs"
                }
                offset = end + word(entries,offset+30) + word(entries,offset+32)
            }
            return found && offset == length ? n : nil
        } catch {return nil}
    }
    func scan(_ assets: [String:Int]) {
        maps = [LocalMap(name:"Town",size:assets["Maps/town.mrs"] ?? 0,external:false)]
        overrides.removeAll()
        problems.removeAll()
        previews.removeAll()
        let folder = root.appendingPathComponent("Maps")
        let files = (try? fm.contentsOfDirectory(at:folder,includingPropertiesForKeys:nil,options:.skipsHiddenFiles)) ?? []
        var seen = Set<String>()
        for file in files.sorted(by:{$0.lastPathComponent.localizedStandardCompare($1.lastPathComponent) == .orderedAscending})
            where file.pathExtension.lowercased() == "mrs" {
            let name = file.deletingPathExtension().lastPathComponent
            guard name.range(of:"^[A-Za-z0-9_-][A-Za-z0-9_ -]{0,30}$",options:.regularExpression) != nil,
                  !name.hasSuffix(" ") else { problems.append(file.lastPathComponent + " 文件名不支持"); continue }
            guard let bytes = size(file,mapName:name) else {problems.append(file.lastPathComponent + " 包损坏、格式不支持或缺少同名 .rs 场景");continue}
            guard seen.insert(name.lowercased()).inserted else {problems.append(name + " 重名"); continue}
            let map = LocalMap(name:name,size:bytes,external:true,file:file)
            maps.append(map)
            for ext in ["jpg","png","jpeg"] {
                let image = file.deletingPathExtension().appendingPathExtension(ext)
                if local(image), let n = try? image.resourceValues(forKeys:[.fileSizeKey]).fileSize, n < 12*1024*1024 {
                    previews[name] = image
                    maps[maps.count-1].preview = true
                    break
                }
            }
        }
        for key in assets.keys where !key.hasPrefix("Maps/") {
            let file = root.appendingPathComponent(key)
            guard fm.fileExists(atPath:file.path) else {continue}
            if size(file) != nil { overrides[key] = file }
            else { problems.append(key + " 无法识别") }
        }
    }
    func preview(_ index:Int) -> URL? {
        guard maps.indices.contains(index),maps[index].external,let file = previews[maps[index].name],local(file) else {return nil}
        return file
    }
    func select(_ map: LocalMap, useOverrides: Bool) {
        selected = useOverrides ? overrides : [:]
        if map.external {
            // Keep the on-disk spelling even on case-sensitive APFS volumes.
            selected[map.path] = map.file
        }
    }
    @MainActor func weaponBase() throws -> Data? {
        guard let file=overrides[Weapons.model], size(file) != nil else {return nil}
        return try Data(contentsOf:file)
    }
    func external(_ key:String) throws -> Data? {
        guard let file = selected[key] else {return nil}
        guard let n = size(file,mapName:key.hasPrefix("Maps/") ? file.deletingPathExtension().lastPathComponent : nil) else {throw URLError(.cannotOpenFile)}
        let data = try Data(contentsOf:file)
        guard data.count == n else {throw URLError(.cannotDecodeContentData)}
        return data
    }
}
