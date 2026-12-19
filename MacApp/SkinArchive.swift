import Foundation
import Compression

struct SkinError: LocalizedError {
    let message: String
    init(_ text: String = "文件损坏或格式不兼容") { message = text }
    var errorDescription: String? { message }
}

typealias Bytes = [UInt8]
extension Array where Element == UInt8 {
    func word(_ p: Int) -> Int { Int(self[p]) | (Int(self[p+1]) << 8) }
    func long(_ p: Int) -> Int { word(p) | (word(p+2) << 16) }
    mutating func setLong(_ p: Int, _ v: Int) {
        for j in 0..<4 { self[p+j] = UInt8(truncatingIfNeeded: v >> (8*j)) }
    }
    mutating func put(_ v: Int, _ count: Int = 4) {
        for j in 0..<count { append(UInt8(truncatingIfNeeded: v >> (8*j))) }
    }
    var crc: Int { withUnsafeBufferPointer { Int(crc32(0, $0.baseAddress, UInt32($0.count))) } }
}

// Read only selected entries. Never unpack paths from a third-party archive onto disk.
struct SkinArchive {
    let data: Bytes
    struct Entry {
        let start, size, expanded, method, checksum: Int
    }
    private(set) var entries = [String:Entry]()
    init(_ input: Data) throws {
        guard (22...128*1024*1024).contains(input.count) else { throw SkinError("压缩包大小无效") }
        data = Bytes(input)
        let encoded = data.long(0) == 0xdfe7a57d
        func header(_ p: Int, _ size: Int) throws -> Bytes {
            guard p >= 0, size >= 0, p+size <= input.count else { throw SkinError() }
            let bytes = input[p..<(p+size)]
            if encoded { return bytes.map { ~(($0 >> 3) | ($0 << 5)) } }
            return Bytes(bytes)
        }
        var end = input.count-22
        if data.long(0) == 0x04034b50 {
            while end > max(0,input.count-65557) && data.long(end) != 0x06054b50 { end -= 1 }
        }
        let footer = try header(end,22)
        let count = footer.word(10), start = footer.long(16), length = footer.long(12)
        guard [0x06054b50,0x05030207,0x05030208].contains(footer.long(0)),
              (1...4096).contains(count), start+length == end, length <= 4194304 else { throw SkinError() }
        let dir = try header(start,length)
        var p = 0, total = 0
        for _ in 0..<count {
            guard p+46 <= length, [0x02014b50,0x05024b80].contains(dir.long(p)) else { throw SkinError() }
            let n = dir.word(p+28), next = p+46+n+dir.word(p+30)+dir.word(p+32)
            guard (1...1024).contains(n), next <= length else { throw SkinError() }
            let path = String(decoding:dir[(p+46)..<(p+46+n)],as:UTF8.self).replacingOccurrences(of:"\\",with:"/")
            let off = dir.long(p+42), local = try header(off,30)
            let pos = off+30+local.word(26)+local.word(28)
            let size = dir.long(p+20), expanded = dir.long(p+24), method = dir.word(p+10)
            total += expanded
            guard [0x04034b50,0x85840000].contains(local.long(0)),
                  [0,8].contains(method), method == local.word(8), pos+size <= start,
                  dir.word(p+8)&1 == 0, expanded <= 64*1024*1024, total <= 256*1024*1024,
                  method != 0 || expanded == size else { throw SkinError("压缩格式或文件大小不受支持") }
            if !path.hasSuffix("/"), !path.split(separator:"/").contains(where:{$0.hasPrefix(".") || $0 == "__MACOSX"}) {
                guard entries[path] == nil else { throw SkinError("压缩包内有同名文件") }
                entries[path] = Entry(start:pos,size:size,expanded:expanded,method:method,checksum:dir.long(p+16))
            }
            p = next
        }
        guard p == length else { throw SkinError() }
    }
    func get(_ path: String) throws -> Bytes {
        guard let e = entries[path], e.expanded > 0, e.size > 0 else { throw SkinError("缺少文件 " + path) }
        var bytes: Bytes
        if e.method == 0 { bytes = Bytes(data[e.start..<(e.start+e.size)]) }
        else {
            bytes = Bytes(repeating:0,count:e.expanded+1)
            let written = data.withUnsafeBufferPointer { src in
                compression_decode_buffer(&bytes,e.expanded+1,src.baseAddress!+e.start,e.size,nil,COMPRESSION_ZLIB)
            }
            guard written == e.expanded else { throw SkinError("解压失败 " + path) }
            bytes.removeLast()
        }
        guard bytes.crc == e.checksum else { throw SkinError("文件校验失败 " + path) }
        return bytes
    }

    // MZip accepts stored ZIP records. Keep the generated overlay entirely in memory.
    static func pack(_ files: [String:Bytes]) throws -> Data {
        guard files.count <= 4096, files.values.reduce(0,{$0+$1.count}) <= 128*1024*1024 else {throw SkinError("皮肤包过大")}
        var body = Bytes(), dir = Bytes()
        for key in files.keys.sorted() {
            let name = Bytes(key.utf8), blob = files[key]!
            guard !name.isEmpty, name.count < 180, !key.contains("/"), !key.contains("\\"), !key.contains("\0") else { throw SkinError("资源文件名不兼容") }
            var fields = Bytes()
            fields.put(20,2); fields.put(0,8); fields.put(blob.crc)
            fields.put(blob.count); fields.put(blob.count); fields.put(name.count,2); fields.put(0,2)
            dir.put(0x02014b50); dir.put(20,2); dir += fields
            dir += Bytes(repeating:0,count:10); dir.put(body.count); dir += name
            body.put(0x04034b50); body += fields; body += name; body += blob
        }
        let offset = body.count
        body += dir; body.put(0x06054b50); body.put(0); body.put(files.count,2); body.put(files.count,2)
        body.put(dir.count); body.put(offset); body.put(0,2)
        return Data(body)
    }
}
