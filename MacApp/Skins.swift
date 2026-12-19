import Foundation

struct LocalSkin: Encodable {
    let name, kind: String
    let file: URL?
    var id: String { file?.lastPathComponent ?? "" }
    enum CodingKeys: String, CodingKey { case name, kind }
    static let original = LocalSkin(name:"原版女角色",kind:"内置",file:nil)
}

struct Skins {
    static let key = "Model/woman-base.mrs"
    let root: URL
    private let fm = FileManager.default
    var folder: URL {root.appendingPathComponent("Skins",isDirectory:true)}
    private func local(_ file: URL) -> Bool {
        file.path.hasPrefix(folder.path+"/") && file.standardizedFileURL.resolvingSymlinksInPath().path == file.path
    }
    private func files(_ dir: URL) throws -> [URL] {
        try fm.contentsOfDirectory(at:dir,includingPropertiesForKeys:[.isDirectoryKey,.isRegularFileKey],options:.skipsHiddenFiles)
            .filter{local($0)}.sorted{$0.lastPathComponent.localizedStandardCompare($1.lastPathComponent) == .orderedAscending}
    }
    private func isDir(_ file: URL) -> Bool { (try? file.resourceValues(forKeys:[.isDirectoryKey]).isDirectory) == true }
    private func bytes(_ file: URL, max: Int = 128*1024*1024) throws -> Data {
        guard local(file), let info = try? file.resourceValues(forKeys:[.fileSizeKey,.isRegularFileKey]),
              info.isRegularFile == true, let size=info.fileSize, size > 0, size <= max else {throw SkinError("文件已移走或大小超限，请刷新")}
        let b = try Data(contentsOf:file)
        guard b.count == size else {throw SkinError("文件还在复制，请稍后刷新")}
        return b
    }
    func list() throws -> [LocalSkin] {
        try fm.createDirectory(at:folder,withIntermediateDirectories:true)
        guard folder.resolvingSymlinksInPath().path == folder.path else {throw SkinError("Skins 需要是本地文件夹")}
        var skins = [LocalSkin.original]
        for file in try files(folder) {
            let ext = file.pathExtension.lowercased(), dir = isDir(file)
            guard dir || ["zip","elu","mrs"].contains(ext) else { continue }
            let name = dir ? file.lastPathComponent : file.deletingPathExtension().lastPathComponent
            skins.append(LocalSkin(name:name,kind:dir ? "套装" : ext.uppercased(),file:file))
        }
        return skins
    }
    private func readFolder(_ dir: URL, depth: Int = 0) throws -> [URL] {
        guard depth < 6 else {throw SkinError("皮肤目录层级过深")}
        var result = [URL]()
        for f in try files(dir) where f.lastPathComponent != "__MACOSX" {
            if isDir(f) { result += try readFolder(f,depth:depth+1) }
            else {result.append(f)}
            if result.count > 1024 {throw SkinError("皮肤文件太多，请每套单独放置")}
        }
        return result
    }
    func load(_ skin: LocalSkin, prefix:String = "skin_", original: (String) throws -> Data) throws -> Data? {
        guard let file=skin.file else {return nil}
        guard local(file) else { throw SkinError("皮肤路径已失效") }
        var input = [String:Bytes](), budget = 96*1024*1024
        let textures = ["dds","tga","bmp","jpg","jpeg","png"]
        func accepts(_ name:String) -> Bool {
            let key=name.lowercased()
            return key == "mesh.txt" || key.hasSuffix(".elu") || textures.contains((key as NSString).pathExtension)
        }
        func add(_ name:String, _ b:Bytes) throws {
            let key = name.lowercased()
            budget -= b.count
            guard budget >= 0, input.count < 512 else { throw SkinError("解压后的资源超过限制") }
            guard input[key] == nil else {throw SkinError("有重名资源 " + name)}
            input[key] = b
        }
        let dir = isDir(file)
        let sources = dir ? try readFolder(file) : [file]
        let bundles = sources.filter{["mrs","zip"].contains($0.pathExtension.lowercased())}
        if bundles.count > 1 {throw SkinError("一个文件夹只放一个 ZIP 或女角色基础包")}
        if let package = bundles.first {
            let data = try bytes(package), archive = try SkinArchive(data)
            if package.pathExtension.lowercased() == "mrs" {
                guard archive.entries["woman-parts01.elu"] != nil, archive.entries["woman01.xml"] != nil else {
                    throw SkinError("需要已适配的女角色基础包 woman-base.mrs")
                }
                _ = try SkinELU(archive.get("woman-parts01.elu"))
                // Normalize local headers so the game's archive loader only receives checked lengths.
                var checked = [String:Bytes]()
                for name in archive.entries.keys {
                    guard !name.contains("/"), !name.contains("..") else {throw SkinError("女角色包必须是平铺目录")}
                    checked[name] = try archive.get(name)
                }
                return try SkinArchive.pack(checked)
            }
            for path in archive.entries.keys {
                let name = (path as NSString).lastPathComponent
                if accepts(name) {try add(name,archive.get(path))}
            }
        }
        for f in sources where accepts(f.lastPathComponent) {
            try add(f.lastPathComponent,Bytes(bytes(f,max:min(budget,32*1024*1024))))
        }
        let loose = !dir && file.pathExtension.lowercased()=="elu"
        let siblings = loose ? try files(folder) : []
        if loose, let meshFile = siblings.first(where:{$0.lastPathComponent.lowercased()=="mesh.txt"}) {
            try add("Mesh.txt",Bytes(bytes(meshFile,max:1024*1024)))
        }
        let mesh = String(decoding:input["mesh.txt"] ?? [],as:UTF8.self).lowercased()
        let regex = try NSRegularExpression(pattern:#"mesh_name\s*=\s*["'](eq_[a-z0-9_]+)["']"#)
        let explicit = Set(regex.matches(in:mesh,range:NSRange(mesh.startIndex...,in:mesh)).map{ (mesh as NSString).substring(with:$0.range(at:1)) })
        var options = [String:[SkinELU.Part]]()
        for key in input.keys.sorted() where key.hasSuffix(".elu") {
            guard !key.hasPrefix("man-") && !key.hasPrefix("man_") else {throw SkinError("当前练习角色使用女骨架，无法使用男装")}
            let elu = try SkinELU(input[key]!)
            for node in elu.nodes {
                guard let slot=node.slot, explicit.isEmpty || explicit.contains(node.name.lowercased()) else {continue}
                let mats = elu.materials.filter{$0.long(0)==node.material}
                options[slot,default:[]].append(.init(node:node,materials:mats))
            }
        }
        guard !options.isEmpty else {throw SkinError("未找到可穿戴的 GunZ 女装部件，请检查 ELU 和 Mesh.txt")}
        func texture(_ path:String) -> (String,String)? {
            let base = (path.replacingOccurrences(of:"\\",with:"/") as NSString).lastPathComponent.lowercased()
            let stem = (base as NSString).deletingPathExtension
            for name in [base+".dds",base,stem+".dds"] {
                if input[name] != nil || siblings.contains(where:{$0.lastPathComponent.lowercased()==name}) {return (base,name)}
            }
            return nil
        }
        var parts = [String:SkinELU.Part](), overlay = [String:Bytes]()
        for slot in options.keys.sorted() {
            let choices = options[slot]!
            let matches = choices.filter{$0.node.name.lowercased().hasSuffix("_"+skin.name.lowercased())}
            let picked: SkinELU.Part
            if matches.count == 1 { picked = matches[0] }
            else if choices.count == 1 { picked = choices[0] }
            else {
                let supplied = choices.filter { candidate in
                    var copy = candidate
                    do {
                        try copy.textures { path in
                            guard let (base,_) = texture(path) else {throw SkinError()}
                            return base
                        }
                        return true
                    } catch {return false}
                }
                guard supplied.count == 1 else {throw SkinError("同一部位有多个模型，请拆分套装或附上 Mesh.txt")}
                picked = supplied[0]
            }
            var part = picked
            try part.textures { path in
                guard let (base,match) = texture(path) else {throw SkinError("缺少贴图 " + path + " 或对应的 DDS")}
                if input[match] == nil, let sibling = siblings.first(where:{$0.lastPathComponent.lowercased()==match}) {
                    try add(match,Bytes(bytes(sibling,max:min(budget,32*1024*1024))))
                }
                guard let image = input[match], textures.contains((match as NSString).pathExtension), image.count >= 18 else {throw SkinError("无法读取贴图 " + match)}
                if match.hasSuffix(".dds") {
                    guard image.count >= 128, image.long(0)==0x20534444, (1...8192).contains(image.long(12)),
                          (1...8192).contains(image.long(16)) else {throw SkinError("DDS 贴图无效 " + match)}
                }
                let alias = prefix+base
                overlay[alias+(match.hasSuffix(".dds") && !base.hasSuffix(".dds") ? ".dds":"")] = image
                return alias
            }
            parts[slot] = part
        }

        let base = try SkinArchive(original(Self.key))
        func replace(_ source: SkinArchive,_ file: String,_ targets:[String:String]) throws {
            var model = try SkinELU(source.get(file))
            for (slot,target) in targets {
                if let part=parts[slot] {try model.apply(part,to:target)}
            }
            overlay[file] = model.file
        }
        try replace(base,"woman-parts01.elu",["feet":"eq_feets_01","hands":"eq_hands_01","head":"eq_head_hair006","chest":"eq_chest_01","legs":"eq_legs_01","face":"eq_face_003"])
        if parts["head"] != nil {
            let hair = try SkinArchive(original("Model/woman_ogz.mrs"))
            try replace(hair,"woman-parts03.elu",["head":"eq_head_pony"])
        }
        if parts["face"] != nil { try replace(base,"woman-parts02.elu",["face":"eq_face_001"]) }
        for path in base.entries.keys where overlay[path] == nil { overlay[path] = try base.get(path) }
        return try SkinArchive.pack(overlay)
    }
}

extension Skins {
    // Resolve a second locally imported outfit without altering the player's rig.
    func withTarget(_ skin: LocalSkin, player: Data?, original: (String) throws -> Data) throws -> Data? {
        guard let data = try load(skin,prefix:"target_",original:original) else {return player}
        let target = try SkinArchive(data)
        let base = try SkinArchive(player ?? original(Self.key))
        var files = [String:Bytes]()
        for path in base.entries.keys { files[path] = try base.get(path) }
        for path in target.entries.keys where path.hasPrefix("target_") { files[path] = try target.get(path) }
        let name = "woman-parts01.elu"
        var xml = Data(try target.get("woman01.xml"))
        guard let r = xml.range(of:Data(name.utf8)) else {throw SkinError("找不到练习模型骨架")}
        xml.replaceSubrange(r,with:Data("practice.elu".utf8))
        files["practice.elu"] = try target.get(name)
        files["practice.xml"] = Bytes(xml)
        return try SkinArchive.pack(files)
    }
}
