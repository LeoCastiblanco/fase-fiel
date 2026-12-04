// LACH Desinstalador — LACH Music
// Lista todos los plugins de audio instalados (VST3, AU, VST2, CLAP, AAX), agrupados por
// compañía, y los mueve a la Papelera (recuperable). Nunca borra nada de forma permanente.

import SwiftUI
import AppKit

// MARK: - Modelo

struct PluginFile: Identifiable, Hashable {
    var id: String { url.path }
    let url: URL
    let format: String          // VST3, AU, VST2, CLAP, AAX
    let userOnly: Bool          // está en ~/Library (solo tu usuario)
    let bundleID: String
    let version: String
}

struct PluginItem: Identifiable {
    var id: String { key }
    let key: String
    var name: String
    var company: String
    var files: [PluginFile]
    var version: String { files.map(\.version).first(where: { !$0.isEmpty }) ?? "" }
}

struct CompanyGroup: Identifiable {
    var id: String { name.lowercased() }
    let name: String
    var plugins: [PluginItem]
}

struct MovedItem {
    let original: URL
    let trashed: URL
}

struct Leftover: Identifiable, Hashable {
    var id: String { url.path }
    let url: URL
    let reason: String
}

// MARK: - Buscar plugins

enum PluginScanner {
    static let home = FileManager.default.homeDirectoryForCurrentUser.path

    static var locations: [(dir: String, ext: String, format: String, userOnly: Bool)] {
        var l: [(dir: String, ext: String, format: String, userOnly: Bool)] = []
        for (base, user) in [("/Library/Audio/Plug-Ins", false), (home + "/Library/Audio/Plug-Ins", true)] {
            l.append((base + "/VST3", "vst3", "VST3", user))
            l.append((base + "/Components", "component", "AU", user))
            l.append((base + "/VST", "vst", "VST2", user))
            l.append((base + "/CLAP", "clap", "CLAP", user))
        }
        l.append(("/Library/Application Support/Avid/Audio/Plug-Ins", "aaxplugin", "AAX", false))
        return l
    }

    static let genericIDParts: Set<String> = ["com", "net", "org", "de", "fr", "uk", "co", "io", "at", "ch", "se", "nl",
        "it", "es", "dk", "no", "fi", "pl", "ru", "jp", "be", "au", "ca", "us", "audio", "audiounit", "plugin",
        "plugins", "vst", "vst2", "vst3", "aax", "clap", "component", "components", "www", "juce", "yourcompany"]

    /// Devuelve (compañía, confianza). 2 = nombre oficial del fabricante, 1 = adivinado.
    static func company(of url: URL, info: [String: Any]) -> (String, Int) {
        if let comps = info["AudioComponents"] as? [[String: Any]],
           let n = comps.first?["name"] as? String, let r = n.range(of: ":") {
            let c = n[..<r.lowerBound].trimmingCharacters(in: .whitespaces)
            if !c.isEmpty { return (c, 2) }
        }
        let mi = url.appendingPathComponent("Contents/Resources/moduleinfo.json")
        if let d = try? Data(contentsOf: mi),
           let j = try? JSONSerialization.jsonObject(with: d, options: [.json5Allowed]) as? [String: Any],
           let f = j["Factory Info"] as? [String: Any],
           let v = (f["Vendor"] as? String)?.trimmingCharacters(in: .whitespaces), !v.isEmpty {
            return (v, 2)
        }
        if let bid = info["CFBundleIdentifier"] as? String {
            let parts = bid.split(separator: ".").map(String.init)
            if let p = parts.dropLast().first(where: { !genericIDParts.contains($0.lowercased()) && $0.count > 1 }) {
                let pretty = p.replacingOccurrences(of: "-", with: " ").replacingOccurrences(of: "_", with: " ")
                return (pretty.prefix(1).uppercased() + pretty.dropFirst(), 1)
            }
        }
        return ("Sin compañía", 0)
    }

    static func scan() -> [CompanyGroup] {
        let fm = FileManager.default
        var items: [String: PluginItem] = [:]
        var itemRank: [String: Int] = [:]

        for loc in locations {
            let root = URL(fileURLWithPath: loc.dir)
            guard fm.fileExists(atPath: root.path),
                  let en = fm.enumerator(at: root, includingPropertiesForKeys: nil,
                                         options: [.skipsHiddenFiles, .skipsPackageDescendants]) else { continue }
            for case let u as URL in en {
                guard u.pathExtension.lowercased() == loc.ext else { continue }
                en.skipDescendants()
                let info = (NSDictionary(contentsOf: u.appendingPathComponent("Contents/Info.plist")) as? [String: Any]) ?? [:]
                let version = (info["CFBundleShortVersionString"] as? String) ?? ""
                let bid = (info["CFBundleIdentifier"] as? String) ?? ""
                let file = PluginFile(url: u, format: loc.format, userOnly: loc.userOnly, bundleID: bid, version: version)
                let name = u.deletingPathExtension().lastPathComponent
                let key = name.lowercased()
                let (comp, rank) = company(of: u, info: info)
                if items[key] == nil {
                    items[key] = PluginItem(key: key, name: name, company: comp, files: [file])
                    itemRank[key] = rank
                } else {
                    items[key]!.files.append(file)
                    if rank > (itemRank[key] ?? 0) { items[key]!.company = comp; itemRank[key] = rank }
                }
            }
        }

        // Agrupar por compañía (sin importar mayúsculas), usando el nombre mejor escrito.
        var groups: [String: CompanyGroup] = [:]
        var groupRank: [String: Int] = [:]
        for (key, item) in items {
            let gk = item.company.lowercased()
            let r = itemRank[key] ?? 0
            if groups[gk] == nil {
                groups[gk] = CompanyGroup(name: item.company, plugins: [])
                groupRank[gk] = r
            } else if r > (groupRank[gk] ?? 0) {
                groups[gk] = CompanyGroup(name: item.company, plugins: groups[gk]!.plugins)
                groupRank[gk] = r
            }
            groups[gk]!.plugins.append(item)
        }
        let order = ["VST3": 0, "AU": 1, "VST2": 2, "CLAP": 3, "AAX": 4]
        return groups.values.map { g in
            var g = g
            g.plugins = g.plugins.map { p in
                var p = p
                p.files.sort { (order[$0.format] ?? 9) < (order[$1.format] ?? 9) }
                return p
            }.sorted { $0.name.localizedCaseInsensitiveCompare($1.name) == .orderedAscending }
            return g
        }.sorted { a, b in
            if (a.name == "Sin compañía") != (b.name == "Sin compañía") { return b.name == "Sin compañía" }
            return a.name.localizedCaseInsensitiveCompare(b.name) == .orderedAscending
        }
    }
}

// MARK: - Mover a la Papelera (y devolver)

enum Mover {
    static let fm = FileManager.default
    static let staging = URL(fileURLWithPath: "/Users/Shared/.LACH-Desinstalador")

    static func q(_ s: String) -> String { "'" + s.replacingOccurrences(of: "'", with: "'\\''") + "'" }

    /// Ejecuta comandos como administrador (macOS pide la contraseña una vez).
    static func runAsAdmin(_ commands: [String]) -> Bool {
        let script = commands.joined(separator: " && ")
        let escaped = script.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
        let source = "do shell script \"\(escaped)\" with administrator privileges"
        var err: NSDictionary?
        _ = NSAppleScript(source: source)?.executeAndReturnError(&err)
        return err == nil
    }

    static func uniqueURL(in dir: URL, name: String) -> URL {
        var u = dir.appendingPathComponent(name)
        var n = 2
        while fm.fileExists(atPath: u.path) {
            let base = (name as NSString).deletingPathExtension
            let ext = (name as NSString).pathExtension
            u = dir.appendingPathComponent(ext.isEmpty ? "\(base) \(n)" : "\(base) \(n).\(ext)")
            n += 1
        }
        return u
    }

    /// Mueve a la Papelera. Lo que esté en carpetas protegidas se mueve primero (con tu contraseña)
    /// a una carpeta temporal tuya y desde ahí a la Papelera.
    static func trash(_ urls: [URL]) -> (moved: [MovedItem], failed: [URL]) {
        var moved: [MovedItem] = []
        var needAdmin: [URL] = []
        for u in urls {
            var res: NSURL?
            do {
                try fm.trashItem(at: u, resultingItemURL: &res)
                moved.append(MovedItem(original: u, trashed: (res as URL?) ?? u))
            } catch {
                needAdmin.append(u)
            }
        }
        guard !needAdmin.isEmpty else { return (moved, []) }

        let batch = staging.appendingPathComponent(UUID().uuidString)
        var cmds = ["/bin/mkdir -p \(q(batch.path))"]
        var pairs: [(URL, URL)] = []
        for (i, u) in needAdmin.enumerated() {
            let sub = batch.appendingPathComponent("\(i)")
            let dst = sub.appendingPathComponent(u.lastPathComponent)
            cmds.append("/bin/mkdir -p \(q(sub.path))")
            cmds.append("/bin/mv \(q(u.path)) \(q(dst.path))")
            pairs.append((u, dst))
        }
        cmds.append("/usr/sbin/chown -R \(getuid()) \(q(staging.path))")
        _ = runAsAdmin(cmds)

        var failed: [URL] = []
        for (orig, dst) in pairs {
            guard fm.fileExists(atPath: dst.path), !fm.fileExists(atPath: orig.path) else { failed.append(orig); continue }
            var res: NSURL?
            if (try? fm.trashItem(at: dst, resultingItemURL: &res)) != nil {
                moved.append(MovedItem(original: orig, trashed: (res as URL?) ?? dst))
            } else {
                // Se queda en la carpeta temporal: igual ya no está instalado y se puede devolver.
                moved.append(MovedItem(original: orig, trashed: dst))
            }
        }
        try? fm.removeItem(at: batch)
        return (moved, failed)
    }

    /// Devuelve los plugins a su carpeta original. Devuelve los que no se pudieron devolver.
    static func restore(_ items: [MovedItem]) -> [MovedItem] {
        var needAdmin: [(MovedItem, URL)] = []
        var failed: [MovedItem] = []
        for it in items {
            if fm.fileExists(atPath: it.original.path) { continue }
            do {
                try fm.createDirectory(at: it.original.deletingLastPathComponent(), withIntermediateDirectories: true)
                try fm.moveItem(at: it.trashed, to: it.original)
                continue
            } catch {}
            // Sacarlo de la Papelera a una carpeta temporal y moverlo con contraseña.
            let tmp = staging.appendingPathComponent(UUID().uuidString)
            do {
                try fm.createDirectory(at: tmp, withIntermediateDirectories: true)
                let dst = tmp.appendingPathComponent(it.trashed.lastPathComponent)
                if it.trashed.path != dst.path { try fm.moveItem(at: it.trashed, to: dst) }
                needAdmin.append((it, dst))
            } catch {
                failed.append(it)
            }
        }
        if !needAdmin.isEmpty {
            var cmds: [String] = []
            for (it, src) in needAdmin {
                cmds.append("/bin/mkdir -p \(q(it.original.deletingLastPathComponent().path))")
                cmds.append("/bin/mv \(q(src.path)) \(q(it.original.path))")
            }
            _ = runAsAdmin(cmds)
            for (it, src) in needAdmin where !fm.fileExists(atPath: it.original.path) {
                failed.append(MovedItem(original: it.original, trashed: src))
            }
        }
        return failed
    }

    /// Restos (presets, ajustes) que el plugin pudo dejar. Solo se ofrecen; nunca se borran solos.
    static func findLeftovers(removed: [PluginItem], remaining: [CompanyGroup]) -> [Leftover] {
        let home = PluginScanner.home
        let supportDirs = [home + "/Library/Application Support", "/Library/Application Support",
                           home + "/Library/Audio/Presets", "/Library/Audio/Presets"]
        let remainingCompanies = Set(remaining.filter { !$0.plugins.isEmpty }.map { $0.name.lowercased() })
        var found: [String: Leftover] = [:]

        func children(_ dir: String) -> [String] { (try? fm.contentsOfDirectory(atPath: dir)) ?? [] }

        for p in removed {
            let pname = p.name.lowercased()
            let cname = p.company.lowercased()
            let companyGone = !remainingCompanies.contains(cname) && p.company != "Sin compañía"
            for dir in supportDirs {
                for child in children(dir) {
                    let lc = child.lowercased()
                    let path = dir + "/" + child
                    if lc == pname {
                        found[path] = Leftover(url: URL(fileURLWithPath: path), reason: "Carpeta de \(p.name)")
                    } else if companyGone && lc == cname {
                        found[path] = Leftover(url: URL(fileURLWithPath: path), reason: "Carpeta de \(p.company) (ya no te quedan plugins suyos)")
                    } else if lc == cname {
                        // Carpeta de la compañía: buscar dentro una subcarpeta con el nombre del plugin.
                        for sub in children(path) where sub.lowercased() == pname {
                            let sp = path + "/" + sub
                            found[sp] = Leftover(url: URL(fileURLWithPath: sp), reason: "Carpeta de \(p.name)")
                        }
                    }
                }
            }
            // Archivos de ajustes (preferencias) con el identificador del plugin.
            let prefs = home + "/Library/Preferences"
            for f in p.files where !f.bundleID.isEmpty {
                for child in children(prefs) where child.hasPrefix(f.bundleID) {
                    let path = prefs + "/" + child
                    found[path] = Leftover(url: URL(fileURLWithPath: path), reason: "Ajustes de \(p.name)")
                }
            }
        }
        return found.values.sorted { $0.url.path < $1.url.path }
    }
}

// MARK: - Estado de la app

final class Model: ObservableObject {
    @Published var groups: [CompanyGroup] = []
    @Published var selected: Set<String> = []
    @Published var search = ""
    @Published var busy = false
    @Published var notice: String?
    @Published var runningDAWs: [String] = []
    @Published var leftovers: [Leftover] = []
    @Published var leftoverSelected: Set<String> = []
    @Published var showLeftovers = false
    @Published private(set) var undoStack: [[MovedItem]] = []
    @Published private(set) var redoStack: [[URL]] = []

    static let dawNames = ["Ableton Live", "Live", "Logic Pro", "Logic Pro X", "Pro Tools", "FL Studio", "Cubase",
                           "Nuendo", "REAPER", "Studio One", "Bitwig Studio", "GarageBand", "Reason", "MainStage", "Luna"]

    init() { refresh() }

    func refresh() {
        groups = PluginScanner.scan()
        let all = Set(groups.flatMap { $0.plugins.flatMap { $0.files.map(\.id) } })
        selected = selected.intersection(all)
        checkDAWs()
    }

    func checkDAWs() {
        let names = NSWorkspace.shared.runningApplications.compactMap { $0.localizedName }
        runningDAWs = Array(Set(names.filter { n in Model.dawNames.contains { n == $0 || n.hasPrefix($0 + " ") } })).sorted()
    }

    var filtered: [CompanyGroup] {
        let s = search.trimmingCharacters(in: .whitespaces).lowercased()
        guard !s.isEmpty else { return groups }
        return groups.compactMap { g in
            if g.name.lowercased().contains(s) { return g }
            let ps = g.plugins.filter { $0.name.lowercased().contains(s) }
            return ps.isEmpty ? nil : CompanyGroup(name: g.name, plugins: ps)
        }
    }

    var totalPlugins: Int { groups.reduce(0) { $0 + $1.plugins.count } }

    var selectedPlugins: [PluginItem] {
        groups.flatMap { $0.plugins }.filter { p in p.files.contains { selected.contains($0.id) } }
    }

    func isOn(_ p: PluginItem) -> Bool { p.files.allSatisfy { selected.contains($0.id) } }
    func set(_ p: PluginItem, _ on: Bool) {
        for f in p.files { if on { selected.insert(f.id) } else { selected.remove(f.id) } }
    }
    func isOn(_ g: CompanyGroup) -> Bool { g.plugins.allSatisfy(isOn) }
    func set(_ g: CompanyGroup, _ on: Bool) { g.plugins.forEach { set($0, on) } }
    func toggle(_ f: PluginFile) {
        if selected.contains(f.id) { selected.remove(f.id) } else { selected.insert(f.id) }
    }

    func uninstallSelected() { perform(Array(selected).map { URL(fileURLWithPath: $0) }, clearRedo: true) }

    private func perform(_ urls: [URL], clearRedo: Bool) {
        guard !urls.isEmpty else { return }
        let removedItems = selectedPlugins
        busy = true
        DispatchQueue.global(qos: .userInitiated).async {
            let r = Mover.trash(urls)
            DispatchQueue.main.async {
                self.busy = false
                if !r.moved.isEmpty {
                    self.undoStack.append(r.moved)
                    if clearRedo { self.redoStack.removeAll() }
                }
                self.selected.removeAll()
                self.refresh()
                if r.failed.isEmpty {
                    self.notice = "Listo: \(r.moved.count) archivo(s) en la Papelera. Si te equivocaste, toca Deshacer."
                } else {
                    self.notice = "\(r.failed.count) no se pudieron quitar (¿cancelaste la contraseña?). Lo demás está en la Papelera."
                }
                let removedNow = removedItems.filter { p in p.files.allSatisfy { f in !FileManager.default.fileExists(atPath: f.id) } }
                if clearRedo && !removedNow.isEmpty {
                    let lo = Mover.findLeftovers(removed: removedNow, remaining: self.groups)
                    if !lo.isEmpty {
                        self.leftovers = lo
                        self.leftoverSelected = []
                        self.showLeftovers = true
                    }
                }
            }
        }
    }

    func undo() {
        guard let last = undoStack.popLast() else { return }
        busy = true
        DispatchQueue.global(qos: .userInitiated).async {
            let failed = Mover.restore(last)
            DispatchQueue.main.async {
                self.busy = false
                self.redoStack.append(last.map(\.original))
                self.refresh()
                self.notice = failed.isEmpty
                    ? "Devueltos \(last.count) archivo(s) a su lugar."
                    : "\(failed.count) no se pudieron devolver. Ábrelos en la Papelera, clic derecho > Devolver."
            }
        }
    }

    func redo() {
        guard let urls = redoStack.popLast() else { return }
        perform(urls.filter { FileManager.default.fileExists(atPath: $0.path) }, clearRedo: false)
    }

    func trashLeftovers() {
        let urls = leftovers.filter { leftoverSelected.contains($0.id) }.map(\.url)
        showLeftovers = false
        guard !urls.isEmpty else { return }
        busy = true
        DispatchQueue.global(qos: .userInitiated).async {
            let r = Mover.trash(urls)
            DispatchQueue.main.async {
                self.busy = false
                if !r.moved.isEmpty { self.undoStack.append(r.moved); self.redoStack.removeAll() }
                self.notice = "Restos: \(r.moved.count) en la Papelera."
            }
        }
    }
}

// MARK: - Interfaz

extension Color {
    static let lachBG = Color(red: 0.07, green: 0.07, blue: 0.08)
    static let lachPanel = Color(red: 0.12, green: 0.12, blue: 0.14)
    static let lachRow = Color(red: 0.15, green: 0.15, blue: 0.17)
    static let lachGold = Color(red: 0.98, green: 0.76, blue: 0.18)
    static let lachRed = Color(red: 0.90, green: 0.25, blue: 0.22)
}

struct HeaderButton: View {
    let symbol: String
    let label: String
    let enabled: Bool
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            HStack(spacing: 4) { Image(systemName: symbol); Text(label) }
                .font(.system(size: 12, weight: .semibold))
                .padding(.horizontal, 10).padding(.vertical, 5)
                .background(Color.lachRow).cornerRadius(6)
                .foregroundColor(enabled ? .white : .gray)
        }
        .buttonStyle(.plain)
        .disabled(!enabled)
    }
}

struct FormatChip: View {
    let file: PluginFile
    let on: Bool
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            HStack(spacing: 3) {
                if file.userOnly { Image(systemName: "person.fill").font(.system(size: 8)) }
                Text(file.format)
            }
            .font(.system(size: 10, weight: .bold, design: .monospaced))
            .padding(.horizontal, 7).padding(.vertical, 3)
            .background(on ? Color.lachGold : Color.lachBG)
            .foregroundColor(on ? .black : .gray)
            .cornerRadius(4)
        }
        .buttonStyle(.plain)
        .help(file.url.path + (file.userOnly ? "\n(solo tu usuario)" : ""))
        .contextMenu {
            Button("Mostrar en Finder") { NSWorkspace.shared.activateFileViewerSelecting([file.url]) }
        }
    }
}

struct ContentView: View {
    @StateObject var m = Model()
    @State var confirm = false

    var body: some View {
        VStack(spacing: 0) {
            header
            if !m.runningDAWs.isEmpty {
                HStack {
                    Image(systemName: "exclamationmark.triangle.fill")
                    Text("Cierra \(m.runningDAWs.joined(separator: ", ")) antes de desinstalar.")
                    Spacer()
                    Button("Ya lo cerré") { m.checkDAWs() }.buttonStyle(.plain)
                }
                .font(.system(size: 12, weight: .semibold))
                .padding(.horizontal, 16).padding(.vertical, 8)
                .background(Color.lachGold).foregroundColor(.black)
            }
            searchBar
            list
            footer
        }
        .background(Color.lachBG)
        .preferredColorScheme(.dark)
        .alert("¿Mover \(m.selectedPlugins.count) plugin(s) a la Papelera?", isPresented: $confirm) {
            Button("Mover a la Papelera", role: .destructive) { m.uninstallSelected() }
            Button("Cancelar", role: .cancel) {}
        } message: {
            Text(confirmText)
        }
        .sheet(isPresented: $m.showLeftovers) { leftoverSheet }
    }

    var confirmText: String {
        let names = m.selectedPlugins.map(\.name)
        let list = names.prefix(12).joined(separator: ", ") + (names.count > 12 ? " y \(names.count - 12) más" : "")
        return list + "\n\nSe van a la Papelera, así que puedes recuperarlos (o tocar Deshacer). "
            + "Si alguno está en una carpeta protegida, el Mac te pedirá tu contraseña."
    }

    var header: some View {
        HStack(spacing: 12) {
            if let img = NSImage(named: "lach_logo") {
                Image(nsImage: img).resizable().scaledToFit().frame(height: 26)
            } else {
                Text("LACH").font(.system(size: 20, weight: .black)).foregroundColor(.lachGold)
            }
            Text("DESINSTALADOR").font(.system(size: 13, weight: .heavy)).tracking(3).foregroundColor(.lachGold)
            Spacer()
            HeaderButton(symbol: "arrow.uturn.backward", label: "Deshacer", enabled: !m.undoStack.isEmpty && !m.busy) { m.undo() }
            HeaderButton(symbol: "arrow.uturn.forward", label: "Rehacer", enabled: !m.redoStack.isEmpty && !m.busy) { m.redo() }
            HeaderButton(symbol: "arrow.clockwise", label: "Actualizar", enabled: !m.busy) { m.refresh() }
        }
        .padding(.horizontal, 16).padding(.vertical, 12)
        .background(Color.lachPanel)
    }

    var searchBar: some View {
        HStack {
            Image(systemName: "magnifyingglass").foregroundColor(.gray)
            TextField("Buscar plugin o compañía…", text: $m.search).textFieldStyle(.plain)
            if !m.search.isEmpty {
                Button { m.search = "" } label: { Image(systemName: "xmark.circle.fill") }
                    .buttonStyle(.plain).foregroundColor(.gray)
            }
            Text("\(m.totalPlugins) plugins · \(m.groups.count) compañías").font(.system(size: 11)).foregroundColor(.gray)
        }
        .padding(10).background(Color.lachRow).cornerRadius(8)
        .padding(.horizontal, 16).padding(.vertical, 10)
    }

    var list: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 10) {
                if m.groups.isEmpty {
                    Text("No encontré plugins instalados.").foregroundColor(.gray).padding(30)
                }
                ForEach(m.filtered) { g in
                    VStack(alignment: .leading, spacing: 2) {
                        HStack {
                            Toggle("", isOn: Binding(get: { m.isOn(g) }, set: { m.set(g, $0) }))
                                .toggleStyle(.checkbox).labelsHidden()
                            Text(g.name.uppercased()).font(.system(size: 12, weight: .heavy)).tracking(1.5)
                                .foregroundColor(.lachGold)
                            Text("\(g.plugins.count)").font(.system(size: 11)).foregroundColor(.gray)
                            Spacer()
                        }
                        .padding(.horizontal, 10).padding(.vertical, 6)
                        ForEach(g.plugins) { p in
                            HStack(spacing: 8) {
                                Toggle("", isOn: Binding(get: { m.isOn(p) }, set: { m.set(p, $0) }))
                                    .toggleStyle(.checkbox).labelsHidden()
                                Text(p.name).font(.system(size: 13, weight: .medium)).foregroundColor(.white)
                                if !p.version.isEmpty {
                                    Text("v\(p.version)").font(.system(size: 10)).foregroundColor(.gray)
                                }
                                Spacer()
                                ForEach(p.files) { f in
                                    FormatChip(file: f, on: m.selected.contains(f.id)) { m.toggle(f) }
                                }
                            }
                            .padding(.horizontal, 10).padding(.vertical, 5)
                            .background(Color.lachRow).cornerRadius(5)
                            .padding(.leading, 22)
                        }
                    }
                    .padding(6).background(Color.lachPanel).cornerRadius(8)
                }
            }
            .padding(.horizontal, 16).padding(.bottom, 10)
        }
    }

    var footer: some View {
        HStack(spacing: 12) {
            if m.busy { ProgressView().scaleEffect(0.6).frame(width: 18, height: 18) }
            Text(m.notice ?? "Marca los plugins que quieres quitar. Toca un formato (VST3, AU…) para elegir solo ese.")
                .font(.system(size: 11)).foregroundColor(.gray).lineLimit(2)
            Spacer()
            Button {
                m.checkDAWs()
                confirm = true
            } label: {
                HStack { Image(systemName: "trash.fill"); Text("Desinstalar (\(m.selectedPlugins.count))") }
                    .font(.system(size: 13, weight: .bold))
                    .padding(.horizontal, 16).padding(.vertical, 8)
                    .background(m.selected.isEmpty || m.busy ? Color.lachRow : Color.lachRed)
                    .foregroundColor(m.selected.isEmpty || m.busy ? .gray : .white)
                    .cornerRadius(7)
            }
            .buttonStyle(.plain)
            .disabled(m.selected.isEmpty || m.busy)
        }
        .padding(.horizontal, 16).padding(.vertical, 12)
        .background(Color.lachPanel)
    }

    var leftoverSheet: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Encontré restos que estos plugins dejaron").font(.system(size: 15, weight: .bold))
            Text("Presets, ajustes o carpetas de soporte. Solo se quitan los que marques (también van a la Papelera). Si no estás seguro, déjalos.")
                .font(.system(size: 12)).foregroundColor(.gray).fixedSize(horizontal: false, vertical: true)
            ScrollView {
                VStack(alignment: .leading, spacing: 6) {
                    ForEach(m.leftovers) { lo in
                        HStack(alignment: .top) {
                            Toggle("", isOn: Binding(
                                get: { m.leftoverSelected.contains(lo.id) },
                                set: { if $0 { m.leftoverSelected.insert(lo.id) } else { m.leftoverSelected.remove(lo.id) } }))
                                .toggleStyle(.checkbox).labelsHidden()
                            VStack(alignment: .leading, spacing: 1) {
                                Text(lo.reason).font(.system(size: 12, weight: .semibold))
                                Text(lo.url.path).font(.system(size: 10)).foregroundColor(.gray)
                            }
                        }
                    }
                }
            }
            .frame(minHeight: 120, maxHeight: 300)
            HStack {
                Spacer()
                Button("Dejarlos") { m.showLeftovers = false }
                Button("Mover marcados a la Papelera") { m.trashLeftovers() }
                    .disabled(m.leftoverSelected.isEmpty)
            }
        }
        .padding(20)
        .frame(width: 560)
    }
}

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
}

@main
struct LACHDesinstaladorApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) var delegate

    init() {
        // Modo prueba para la compilación: imprime lo que encuentra y sale.
        if CommandLine.arguments.contains("--listar") {
            for g in PluginScanner.scan() {
                print("[\(g.name)]")
                for p in g.plugins { print("  \(p.name)  " + p.files.map(\.format).joined(separator: " ")) }
            }
            exit(0)
        }
    }

    var body: some Scene {
        WindowGroup("LACH Desinstalador") {
            ContentView().frame(minWidth: 680, minHeight: 480)
        }
    }
}
