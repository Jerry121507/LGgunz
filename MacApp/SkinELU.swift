import Foundation

private extension Array where Element == UInt8 {
    func field(_ p: Int, _ length: Int = 40) throws -> String {
        let bytes = self[p..<(p+length)].prefix(while:{$0 != 0})
        guard bytes.count < length else { throw SkinError("模型名称过长") }
        return String(decoding:bytes,as:UTF8.self)
    }
}

// GunZ 1 skinned meshes. Preserve the base node order (also used by weapon sockets).
struct SkinELU {
    struct Node {
        let name: String
        var data: Bytes
        let matOffset: Int
        var material: Int { data.long(matOffset) }
        var slot: String? {
            let tokens = name.lowercased().split(separator:"_")
            guard tokens.count >= 2, tokens[0] == "eq" else { return nil }
            let key = String(tokens[1])
            if key == "feets" {return "feet"}
            return ["head","face","chest","legs","hands","feet"].contains(key) ? key : nil
        }
    }
    var materials = [Bytes]()
    var nodes = [Node]()
    init(_ b: Bytes) throws {
        guard b.count >= 16, b.long(0) == 0x0107f060, (0x5005...0x5007).contains(b.long(4)),
              b.long(8) <= 512, b.long(12) <= 512 else { throw SkinError("仅支持 GunZ 1 的 ELU 5005 至 5007") }
        let version = b.long(4), stride = version == 0x5005 ? 152 : (version == 0x5006 ? 584 : 588)
        var p = 16
        for _ in 0..<b.long(8) {
            guard p+stride <= b.count else { throw SkinError() }
            var m = Bytes(b[p..<(p+stride)])
            if stride == 152 {
                for j in [144,104] {m.insert(contentsOf:Bytes(repeating:0,count:216),at:j)}
            }
            if stride < 588 { m.put(0) }
            materials.append(m)
            p += stride
        }
        for _ in 0..<b.long(12) {
            let start = p
            guard p+256 <= b.count else { throw SkinError() }
            let name = try b.field(p)
            p += 256+b.long(p+252)*12
            guard p+4 <= b.count else { throw SkinError() }
            p += 4+b.long(p)*104
            guard p+4 <= b.count else { throw SkinError() }
            p += 4+b.long(p)*12
            let mat = p-start
            guard p+8 <= b.count else { throw SkinError() }
            p += 8+b.long(p+4)*244
            guard p <= b.count else { throw SkinError() }
            nodes.append(Node(name:name,data:Bytes(b[start..<p]),matOffset:mat))
        }
        guard p == b.count else { throw SkinError("ELU 数据长度异常") }
    }
    var file: Bytes {
        var b = Bytes()
        for v in [0x0107f060,0x5007,materials.count,nodes.count] {b.put(v)}
        for m in materials { b += m }
        for node in nodes { b += node.data }
        return b
    }
    struct Part {
        let node: Node
        var materials: [Bytes]
        mutating func textures(_ lookup: (String) throws -> String) throws {
            for j in materials.indices {
                for p in [64,320] {
                    let path = try materials[j].field(p,256)
                    if path.isEmpty { continue }
                    let file = try lookup(path)
                    let bytes = Bytes(file.utf8)
                    guard (4...128).contains(bytes.count) else { throw SkinError("贴图名不兼容") }
                    materials[j].replaceSubrange(p..<(p+256),with:bytes+Bytes(repeating:0,count:256-bytes.count))
                }
            }
        }
    }
    mutating func apply(_ part: Part, to target: String) throws {
        guard let index = nodes.firstIndex(where:{$0.name == target}) else {throw SkinError("缺少基础部件 " + target)}
        let old = nodes[index], mat = old.material
        var node = part.node
        let p = node.matOffset, n = node.data.long(252), f = node.data.long(256+n*12)
        guard (1...65535).contains(n), (1...65535).contains(f), node.data.long(p+4) == n,
              try node.data.field(40) == old.data.field(40) else {throw SkinError("部件没有兼容的蒙皮或父骨骼")}
        guard let parent = part.materials.last, parent.long(4) == 0xffffffff,
              parent.long(60) == part.materials.count-1, part.materials.count <= 32 else {throw SkinError("材质组不兼容")}
        for j in 0..<f {
            let a = 260+n*12+j*56
            guard node.data.long(a)<n, node.data.long(a+4)<n, node.data.long(a+8)<n,
                  node.data.long(a+48)<32 else {throw SkinError("三角面索引异常")}
        }
        let bones = nodes.map(\.name)
        for j in 0..<n {
            let a = p+8+j*244, count = node.data.long(a+192)
            guard (1...4).contains(count) else {throw SkinError("蒙皮权重数量不兼容")}
            for k in 0..<count {
                let bone = try node.data.field(a+40*k)
                guard let id = bones.firstIndex(of:bone), bone.hasPrefix("Bip01"),
                      Float(bitPattern:UInt32(node.data.long(a+160+k*4))).isFinite else { throw SkinError("无法匹配骨骼 " + bone) }
                node.data.setLong(a+176+k*4,id)
            }
        }
        node.data.replaceSubrange(0..<40,with:old.data.prefix(40))
        node.data.setLong(p,mat)
        nodes[index] = node
        guard let at = materials.firstIndex(where:{$0.long(0) == mat}) else {throw SkinError("缺少基础材质")}
        materials.removeAll{ $0.long(0) == mat }
        materials.insert(contentsOf:part.materials.map { m in var copy=m; copy.setLong(0,mat); return copy },at:at)
    }
}
