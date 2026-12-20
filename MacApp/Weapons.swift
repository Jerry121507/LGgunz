import AppKit
import UniformTypeIdentifiers
import WebKit

struct WeaponChoice: Codable {
    var id = "auto"
    var axis = 0
    var roll = 0
    var scale = 100
}

struct WeaponCatalog: Encodable {
    let files: [String]
    let choice: WeaponChoice
    let profiles: [String:WeaponChoice]
}

@MainActor final class Weapons {
    static let model = "model_ogz.mrs"
    static let limit = 32 * 1024 * 1024
    static let formats = ["glb","png","jpg","jpeg"]
    let directory: URL
    private var files = [URL]()
    private(set) var choice = WeaponChoice()
    private var profiles = [String:WeaponChoice]()
    private let fm = FileManager.default
    init(_ root: URL) {
        directory = root.appendingPathComponent("Weapons",isDirectory:true)
        if let data=preferences.data(forKey:"offline.weaponFits"),
           let saved=try? JSONDecoder().decode([String:WeaponChoice].self,from:data) {profiles=saved}
        if let saved = preferences.string(forKey:"offline.weapon"),
           let value = try? JSONDecoder().decode(WeaponChoice.self,from:Data(saved.utf8)) {choice=value}
    }
    func folder() throws -> URL {
        guard directory.resolvingSymlinksInPath().path == directory.path else {throw SkinError()}
        try fm.createDirectory(at:directory,withIntermediateDirectories:true)
        return directory
    }
    private func valid(_ file:URL) -> Bool {
        guard Self.formats.contains(file.pathExtension.lowercased()),
              file.resolvingSymlinksInPath().path == file.path,
              let info=try? file.resourceValues(forKeys:[.fileSizeKey,.isRegularFileKey]),
              info.isRegularFile==true,let n=info.fileSize else {return false}
        return (1...Self.limit).contains(n)
    }
    func scan() {
        let all=(try? fm.contentsOfDirectory(at:directory,includingPropertiesForKeys:nil,options:.skipsHiddenFiles)) ?? []
        files=all.filter(valid).sorted{$0.lastPathComponent.localizedStandardCompare($1.lastPathComponent) == .orderedAscending}
        profiles=profiles.filter{exists($0.key)}
        if !exists(choice.id) {choice=WeaponChoice()}
    }
    var catalog: WeaponCatalog {WeaponCatalog(files:files.map(\.lastPathComponent),choice:choice,profiles:profiles)}
    private func exists(_ id:String)->Bool {["auto","stock","r99"].contains(id) || files.contains{$0.lastPathComponent==id}}
    func select(_ json:String) throws {
        let value=try JSONDecoder().decode(WeaponChoice.self,from:Data(json.utf8))
        guard exists(value.id),(0...6).contains(value.axis),(0...3).contains(value.roll),
              (65...125).contains(value.scale) else {throw SkinError()}
        if value.id.lowercased().hasSuffix(".glb") {
            profiles[value.id]=value
            preferences.set(try JSONEncoder().encode(profiles),forKey:"offline.weaponFits")
        }
        choice=value
        preferences.set(json,forKey:"offline.weapon")
    }
    func read(_ index:Int) throws -> Data {
        guard files.indices.contains(index),valid(files[index]) else {throw SkinError()}
        return try Data(contentsOf:files[index])
    }
    func install(_ file:URL) throws -> String {
        guard valid(file),!file.lastPathComponent.hasPrefix(".") else {throw SkinError()}
        let target=try folder().appendingPathComponent(file.lastPathComponent)
        if file.path != target.path {try fm.copyItem(at:file,to:target)}
        scan()
        return target.lastPathComponent
    }
}

extension Game {
    func weaponReply(_ id:String="", error:String="") {
        guard currentURL==lobby else {return}
        let data=try! JSONEncoder().encode(source.weapons.catalog)
        view.callAsyncJavaScript("window.weaponReply(JSON.parse(data),id,error)",arguments:[
            "data":String(decoding:data,as:UTF8.self),"id":id,"error":error],in:nil,in:.page) { _ in }
    }
    func importWeapon() {
        let panel=NSOpenPanel()
        panel.title="导入枪械皮肤"
        panel.prompt="导入"
        panel.allowedContentTypes=Weapons.formats.compactMap{UTType(filenameExtension:$0)}
        panel.canChooseDirectories=false
        panel.allowsMultipleSelection=false
        panel.beginSheetModal(for:window) { [weak self] result in
            guard let self,result == .OK,let url=panel.url else {return}
            do {self.weaponReply(try self.source.weapons.install(url))}
            catch {self.weaponReply(error:"导入失败。请检查文件大小、同名文件和目录写入权限。")}
        }
    }
}
