// LACH Uninstall — LACH Music
// Lista todos los plugins de audio instalados (VST3, AU, VST2, CLAP, AAX), agrupados por
// compañía, y los borra para siempre (después de confirmar).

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
            let gk = item.company.lowercased().filter { $0.isLetter || $0.isNumber }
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
// MARK: - Borrar para siempre

enum Mover {
    static let fm = FileManager.default

    static func q(_ s: String) -> String { "'" + s.replacingOccurrences(of: "'", with: "'\\''") + "'" }

    /// Ejecuta comandos como administrador (macOS pide la contraseña una vez).
    static func runAsAdmin(_ commands: [String]) -> Bool {
        let script = commands.joined(separator: " ; ")
        let escaped = script.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
        let source = "do shell script \"\(escaped)\" with administrator privileges"
        var err: NSDictionary?
        _ = NSAppleScript(source: source)?.executeAndReturnError(&err)
        return err == nil
    }

    /// Borra para siempre (no pasa por la Papelera). Lo que esté en carpetas protegidas
    /// se borra con tu contraseña. Devuelve (borrados, fallidos).
    static func delete(_ urls: [URL]) -> (deleted: [URL], failed: [URL]) {
        var deleted: [URL] = []
        var needAdmin: [URL] = []
        for u in urls {
            // Seguridad: solo rutas absolutas y nunca carpetas raíz del sistema.
            guard u.path.hasPrefix("/"), u.pathComponents.count > 3 else { continue }
            do { try fm.removeItem(at: u); deleted.append(u) } catch { needAdmin.append(u) }
        }
        guard !needAdmin.isEmpty else { return (deleted, []) }
        _ = runAsAdmin(needAdmin.map { "/bin/rm -rf \(q($0.path))" })
        var failed: [URL] = []
        for u in needAdmin {
            if fm.fileExists(atPath: u.path) { failed.append(u) } else { deleted.append(u) }
        }
        return (deleted, failed)
    }

    /// Restos (presets, ajustes) que el plugin pudo dejar. Solo se ofrecen; nunca se borran solos.
    static func findLeftovers(removed: [PluginItem], remaining: [CompanyGroup]) -> [Leftover] {
        let home = PluginScanner.home
        let supportDirs = [home + "/Library/Application Support", "/Library/Application Support",
                           home + "/Library/Audio/Presets", "/Library/Audio/Presets"]
        let remainingCompanies = Set(remaining.filter { !$0.plugins.isEmpty }.map { $0.name.lowercased().filter { $0.isLetter || $0.isNumber } })
        var found: [String: Leftover] = [:]

        func children(_ dir: String) -> [String] { (try? fm.contentsOfDirectory(atPath: dir)) ?? [] }

        for p in removed {
            let pname = p.name.lowercased()
            let cname = p.company.lowercased()
            let companyGone = !remainingCompanies.contains(cname.filter { $0.isLetter || $0.isNumber }) && p.company != "Sin compañía"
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
    @Published var selected: Set<String> = [] {
        didSet {
            if !applyingHistory && oldValue != selected {
                undoStack.append(oldValue)
                if undoStack.count > 200 { undoStack.removeFirst() }
                redoStack.removeAll()
            }
        }
    }
    @Published var search = ""
    @Published var busy = false
    @Published var notice: String?
    @Published var runningDAWs: [String] = []
    @Published var leftovers: [Leftover] = []
    @Published var leftoverSelected: Set<String> = []
    @Published var showLeftovers = false
    // Deshacer / Rehacer cambian lo que tienes marcado (lo borrado ya no se puede recuperar).
    @Published private(set) var undoStack: [Set<String>] = []
    @Published private(set) var redoStack: [Set<String>] = []
    private var applyingHistory = false

    static let dawNames = ["Ableton Live", "Live", "Logic Pro", "Logic Pro X", "Pro Tools", "FL Studio", "Cubase",
                           "Nuendo", "REAPER", "Studio One", "Bitwig Studio", "GarageBand", "Reason", "MainStage", "Luna"]

    init() { refresh() }

    private func setSelectionSilently(_ s: Set<String>) {
        applyingHistory = true
        selected = s
        applyingHistory = false
    }

    func refresh() {
        groups = PluginScanner.scan()
        let all = Set(groups.flatMap { $0.plugins.flatMap { $0.files.map(\.id) } })
        setSelectionSilently(selected.intersection(all))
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
        var s = selected
        for f in p.files { if on { s.insert(f.id) } else { s.remove(f.id) } }
        selected = s
    }
    func isOn(_ g: CompanyGroup) -> Bool { g.plugins.allSatisfy(isOn) }
    func set(_ g: CompanyGroup, _ on: Bool) {
        var s = selected
        for p in g.plugins { for f in p.files { if on { s.insert(f.id) } else { s.remove(f.id) } } }
        selected = s
    }
    func toggle(_ f: PluginFile) {
        if selected.contains(f.id) { selected.remove(f.id) } else { selected.insert(f.id) }
    }

    func undo() {
        guard let prev = undoStack.popLast() else { return }
        redoStack.append(selected)
        setSelectionSilently(prev)
    }

    func redo() {
        guard let next = redoStack.popLast() else { return }
        undoStack.append(selected)
        setSelectionSilently(next)
    }

    func deleteSelected() {
        let urls = Array(selected).map { URL(fileURLWithPath: $0) }
        guard !urls.isEmpty else { return }
        let removedItems = selectedPlugins
        busy = true
        DispatchQueue.global(qos: .userInitiated).async {
            let r = Mover.delete(urls)
            DispatchQueue.main.async {
                self.busy = false
                self.setSelectionSilently([])
                self.undoStack.removeAll(); self.redoStack.removeAll()
                self.refresh()
                self.notice = r.failed.isEmpty
                    ? "Listo: \(r.deleted.count) archivo(s) borrados para siempre."
                    : "\(r.failed.count) no se pudieron borrar (¿cancelaste la contraseña?). Lo demás se borró."
                let removedNow = removedItems.filter { p in p.files.allSatisfy { f in !FileManager.default.fileExists(atPath: f.id) } }
                if !removedNow.isEmpty {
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

    func deleteLeftovers() {
        let urls = leftovers.filter { leftoverSelected.contains($0.id) }.map(\.url)
        showLeftovers = false
        guard !urls.isEmpty else { return }
        busy = true
        DispatchQueue.global(qos: .userInitiated).async {
            let r = Mover.delete(urls)
            DispatchQueue.main.async {
                self.busy = false
                self.notice = "Restos: \(r.deleted.count) borrados para siempre."
            }
        }
    }
}


// MARK: - Interfaz (estética HUD de LACH Background, en verde)

extension Color {
    static let hudBG1 = Color(red: 0.012, green: 0.055, blue: 0.040)
    static let hudBG2 = Color(red: 0.020, green: 0.090, blue: 0.060)
    static let hudPanel = Color(red: 0.020, green: 0.075, blue: 0.050).opacity(0.85)
    static let hudRow = Color(red: 0.030, green: 0.110, blue: 0.075).opacity(0.75)
    static let hudLine = Color(red: 0.10, green: 0.42, blue: 0.27)
    static let hudGreen = Color(red: 0.20, green: 1.00, blue: 0.55)
    static let hudDim = Color(red: 0.45, green: 0.66, blue: 0.56)
    static let hudRed = Color(red: 1.00, green: 0.30, blue: 0.38)
}

/// Rectángulo con dos esquinas cortadas (arriba-izquierda y abajo-derecha), como en LACH Background.
struct Chamfer: Shape {
    var cut: CGFloat = 12
    func path(in r: CGRect) -> Path {
        var p = Path()
        let c = min(cut, r.width / 3, r.height / 3)
        p.move(to: CGPoint(x: r.minX + c, y: r.minY))
        p.addLine(to: CGPoint(x: r.maxX, y: r.minY))
        p.addLine(to: CGPoint(x: r.maxX, y: r.maxY - c))
        p.addLine(to: CGPoint(x: r.maxX - c, y: r.maxY))
        p.addLine(to: CGPoint(x: r.minX, y: r.maxY))
        p.addLine(to: CGPoint(x: r.minX, y: r.minY + c))
        p.closeSubpath()
        return p
    }
}

/// Trazos brillantes en las esquinas cortadas.
struct CornerGlow: Shape {
    var cut: CGFloat = 12
    var len: CGFloat = 70
    func path(in r: CGRect) -> Path {
        var p = Path()
        let c = min(cut, r.width / 3, r.height / 3)
        let l = min(len, r.width / 3, r.height / 2)
        p.move(to: CGPoint(x: r.minX, y: r.minY + c + l * 0.5))
        p.addLine(to: CGPoint(x: r.minX, y: r.minY + c))
        p.addLine(to: CGPoint(x: r.minX + c, y: r.minY))
        p.addLine(to: CGPoint(x: r.minX + c + l, y: r.minY))
        p.move(to: CGPoint(x: r.maxX, y: r.maxY - c - l * 0.5))
        p.addLine(to: CGPoint(x: r.maxX, y: r.maxY - c))
        p.addLine(to: CGPoint(x: r.maxX - c, y: r.maxY))
        p.addLine(to: CGPoint(x: r.maxX - c - l, y: r.maxY))
        return p
    }
}

extension View {
    func hudPanel(cut: CGFloat = 14, fill: Color = .hudPanel, glow: Bool = true) -> some View {
        self
            .background(Chamfer(cut: cut).fill(fill))
            .overlay(Chamfer(cut: cut).stroke(Color.hudLine.opacity(0.8), lineWidth: 1))
            .overlay(Group {
                if glow {
                    CornerGlow(cut: cut).stroke(Color.hudGreen, lineWidth: 2)
                        .glow(.hudGreen.opacity(0.8), 4)
                }
            })
    }
}

/// Efectos de brillo (sombras). Se apagan con LACH_NO_FX=1 (Macs sin tarjeta gráfica, como el de prueba).
let hudFX = ProcessInfo.processInfo.environment["LACH_NO_FX"] == nil

extension View {
    @ViewBuilder func glow(_ c: Color, _ r: CGFloat) -> some View {
        if hudFX { self.shadow(color: c, radius: r) } else { self }
    }
}

struct GridLines: Shape {
    func path(in r: CGRect) -> Path {
        var p = Path()
        let step: CGFloat = 28
        var x = r.minX
        while x < r.maxX { p.move(to: CGPoint(x: x, y: r.minY)); p.addLine(to: CGPoint(x: x, y: r.maxY)); x += step }
        var y = r.minY
        while y < r.maxY { p.move(to: CGPoint(x: r.minX, y: y)); p.addLine(to: CGPoint(x: r.maxX, y: y)); y += step }
        return p
    }
}

struct HUDBackground: View {
    var body: some View {
        ZStack {
            LinearGradient(colors: [.hudBG2, .hudBG1], startPoint: .top, endPoint: .bottom)
            GridLines().stroke(Color.hudGreen.opacity(0.035), lineWidth: 1)
        }
        .ignoresSafeArea()
    }
}

struct HUDCheck: View {
    let on: Bool
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            ZStack {
                RoundedRectangle(cornerRadius: 2).stroke(on ? Color.hudGreen : Color.hudLine, lineWidth: 1.5)
                if on {
                    RoundedRectangle(cornerRadius: 1).fill(Color.hudGreen).padding(3)
                        .glow(.hudGreen, 3)
                }
            }
            .frame(width: 15, height: 15)
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
    }
}

struct HeaderButton: View {
    let symbol: String
    let label: String
    let enabled: Bool
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            HStack(spacing: 5) { Image(systemName: symbol); Text(label.uppercased()).tracking(2) }
                .font(.system(size: 11, weight: .bold))
                .padding(.horizontal, 12).padding(.vertical, 7)
                .foregroundColor(enabled ? .hudGreen : .hudLine)
                .background(Chamfer(cut: 7).fill(Color.hudBG1))
                .overlay(Chamfer(cut: 7).stroke(enabled ? Color.hudGreen.opacity(0.7) : Color.hudLine.opacity(0.6), lineWidth: 1))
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
            .padding(.horizontal, 8).padding(.vertical, 3)
            .foregroundColor(on ? .black : .hudGreen)
            .background(Chamfer(cut: 4).fill(on ? Color.hudGreen : Color.hudBG1))
            .overlay(Chamfer(cut: 4).stroke(Color.hudGreen.opacity(on ? 1 : 0.45), lineWidth: 1))
            .glow(on ? .hudGreen.opacity(0.7) : .clear, 4)
        }
        .buttonStyle(.plain)
        .help(file.url.path + (file.userOnly ? "\n(solo tu usuario)" : ""))
        .contextMenu {
            Button("Mostrar en Finder") { NSWorkspace.shared.activateFileViewerSelecting([file.url]) }
        }
    }
}

struct SectionTitle: View {
    let text: String
    var body: some View {
        HStack(spacing: 8) {
            Rectangle().fill(Color.hudGreen).frame(width: 7, height: 2)
            Text(text.uppercased()).font(.system(size: 12, weight: .heavy)).tracking(3.5).foregroundColor(.white)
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
                    Text("CIERRA \(m.runningDAWs.joined(separator: ", ").uppercased()) ANTES DE DESINSTALAR").tracking(1.5)
                    Spacer()
                    Button("YA LO CERRÉ") { m.checkDAWs() }.buttonStyle(.plain)
                }
                .font(.system(size: 11, weight: .bold))
                .padding(.horizontal, 14).padding(.vertical, 8)
                .foregroundColor(.hudRed)
                .overlay(Chamfer(cut: 8).stroke(Color.hudRed, lineWidth: 1))
                .padding(.horizontal, 18).padding(.top, 10)
            }
            searchBar
            list
            footer
        }
        .background(HUDBackground())
        .preferredColorScheme(.dark)
        .alert("¿Borrar \(m.selectedPlugins.count) plugin(s) para siempre?", isPresented: $confirm) {
            Button("Borrar para siempre", role: .destructive) { m.deleteSelected() }
            Button("Cancelar", role: .cancel) {}
        } message: {
            Text(confirmText)
        }
        .sheet(isPresented: $m.showLeftovers) { leftoverSheet }
    }

    var confirmText: String {
        let names = m.selectedPlugins.map(\.name)
        let list = names.prefix(12).joined(separator: ", ") + (names.count > 12 ? " y \(names.count - 12) más" : "")
        return list + "\n\nSe borrarán para siempre: NO van a la Papelera y no se puede deshacer. "
            + "Si alguno está en una carpeta protegida, el Mac te pedirá tu contraseña."
    }

    var header: some View {
        VStack(spacing: 0) {
            HStack(spacing: 16) {
                if let img = NSImage(named: "lach_logo") {
                    Image(nsImage: img).resizable().scaledToFit().frame(height: 34)
                } else {
                    Text("LACH").font(.system(size: 24, weight: .black)).foregroundColor(.white)
                }
                Rectangle().fill(Color.hudLine).frame(width: 1, height: 38)
                VStack(alignment: .leading, spacing: 5) {
                    Text("UNINSTALL").font(.system(size: 24, weight: .bold)).tracking(6).foregroundColor(.white)
                    Text("DESINSTALADOR DE PLUGINS").font(.system(size: 10, weight: .bold)).tracking(4).foregroundColor(.hudGreen)
                }
                Spacer()
                HeaderButton(symbol: "arrow.uturn.backward", label: "Deshacer", enabled: !m.undoStack.isEmpty && !m.busy) { m.undo() }
                HeaderButton(symbol: "arrow.uturn.forward", label: "Rehacer", enabled: !m.redoStack.isEmpty && !m.busy) { m.redo() }
                HeaderButton(symbol: "arrow.clockwise", label: "Actualizar", enabled: !m.busy) { m.refresh() }
            }
            .padding(.horizontal, 20).padding(.top, 14).padding(.bottom, 12)
            Rectangle().fill(Color.hudLine.opacity(0.8)).frame(height: 1).padding(.horizontal, 18)
        }
    }

    var searchBar: some View {
        HStack {
            Image(systemName: "magnifyingglass").foregroundColor(.hudGreen)
            TextField("Buscar plugin o compañía…", text: $m.search).textFieldStyle(.plain)
                .font(.system(size: 13)).foregroundColor(.white)
            if !m.search.isEmpty {
                Button { m.search = "" } label: { Image(systemName: "xmark.circle.fill") }
                    .buttonStyle(.plain).foregroundColor(.hudDim)
            }
            Text("\(m.totalPlugins) PLUGINS · \(m.groups.count) COMPAÑÍAS")
                .font(.system(size: 10, weight: .bold)).tracking(2).foregroundColor(.hudDim)
        }
        .padding(.horizontal, 14).padding(.vertical, 10)
        .hudPanel(cut: 10, fill: Color.hudBG1.opacity(0.9), glow: false)
        .padding(.horizontal, 18).padding(.vertical, 12)
    }

    var list: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 14) {
                if m.groups.isEmpty {
                    Text("NO ENCONTRÉ PLUGINS INSTALADOS").tracking(2).foregroundColor(.hudDim).padding(30)
                }
                ForEach(m.filtered) { g in
                    VStack(alignment: .leading, spacing: 4) {
                        HStack(spacing: 10) {
                            HUDCheck(on: m.isOn(g)) { m.set(g, !m.isOn(g)) }
                            SectionTitle(text: g.name)
                            Text("\(g.plugins.count)").font(.system(size: 11, weight: .bold, design: .monospaced)).foregroundColor(.hudGreen)
                            Rectangle().fill(Color.hudLine.opacity(0.6)).frame(height: 1)
                        }
                        .padding(.horizontal, 12).padding(.top, 10).padding(.bottom, 6)
                        ForEach(g.plugins) { p in
                            HStack(spacing: 10) {
                                HUDCheck(on: m.isOn(p)) { m.set(p, !m.isOn(p)) }
                                Text(p.name).font(.system(size: 13, weight: .semibold)).foregroundColor(.white)
                                if !p.version.isEmpty {
                                    Text("v\(p.version)").font(.system(size: 10, design: .monospaced)).foregroundColor(.hudDim)
                                }
                                Spacer()
                                ForEach(p.files) { f in
                                    FormatChip(file: f, on: m.selected.contains(f.id)) { m.toggle(f) }
                                }
                            }
                            .padding(.horizontal, 12).padding(.vertical, 6)
                            .background(Rectangle().fill(Color.hudRow))
                            .overlay(Rectangle().stroke(Color.hudLine.opacity(m.isOn(p) ? 0.9 : 0.25), lineWidth: 1))
                            .padding(.leading, 26).padding(.trailing, 10)
                        }
                        Spacer().frame(height: 6)
                    }
                    .hudPanel()
                }
            }
            .padding(.horizontal, 18).padding(.top, 2).padding(.bottom, 12)
        }
    }

    var footer: some View {
        let active = !m.selected.isEmpty && !m.busy
        return HStack(spacing: 14) {
            VStack(alignment: .leading, spacing: 4) {
                Text("ESTADO").font(.system(size: 9, weight: .bold)).tracking(3).foregroundColor(.hudDim)
                HStack(spacing: 8) {
                    if m.busy { ProgressView().scaleEffect(0.5).frame(width: 14, height: 14) }
                    Text((m.notice ?? "Marca los plugins que quieres borrar. Toca VST3, AU… para elegir solo ese formato.").uppercased())
                        .font(.system(size: 11, weight: .semibold, design: .monospaced))
                        .foregroundColor(.hudGreen).lineLimit(2)
                }
            }
            .padding(.horizontal, 14).padding(.vertical, 8)
            .frame(maxWidth: .infinity, alignment: .leading)
            .hudPanel(cut: 10, fill: Color.hudBG1.opacity(0.9), glow: false)
            Button {
                m.checkDAWs()
                confirm = true
            } label: {
                HStack(spacing: 8) { Image(systemName: "trash.fill"); Text("DESINSTALAR (\(m.selectedPlugins.count))").tracking(3) }
                    .font(.system(size: 13, weight: .heavy))
                    .padding(.horizontal, 20).padding(.vertical, 14)
                    .foregroundColor(active ? .hudRed : .hudLine)
                    .background(Chamfer(cut: 10).fill(active ? Color.hudRed.opacity(0.12) : Color.hudBG1))
                    .overlay(Chamfer(cut: 10).stroke(active ? Color.hudRed : Color.hudLine, lineWidth: 1.5))
                    .glow(active ? .hudRed.opacity(0.6) : .clear, 6)
            }
            .buttonStyle(.plain)
            .disabled(!active)
        }
        .padding(.horizontal, 18).padding(.vertical, 14)
    }

    var leftoverSheet: some View {
        VStack(alignment: .leading, spacing: 12) {
            SectionTitle(text: "Restos que dejaron estos plugins")
            Text("Presets, ajustes o carpetas de soporte. Solo se borran los que marques, y se borran para siempre. Si no estás seguro, déjalos.")
                .font(.system(size: 12)).foregroundColor(.hudDim).fixedSize(horizontal: false, vertical: true)
            ScrollView {
                VStack(alignment: .leading, spacing: 8) {
                    ForEach(m.leftovers) { lo in
                        HStack(alignment: .top, spacing: 10) {
                            HUDCheck(on: m.leftoverSelected.contains(lo.id)) {
                                if m.leftoverSelected.contains(lo.id) { m.leftoverSelected.remove(lo.id) } else { m.leftoverSelected.insert(lo.id) }
                            }
                            VStack(alignment: .leading, spacing: 1) {
                                Text(lo.reason).font(.system(size: 12, weight: .semibold)).foregroundColor(.white)
                                Text(lo.url.path).font(.system(size: 10, design: .monospaced)).foregroundColor(.hudDim)
                            }
                        }
                    }
                }
            }
            .frame(minHeight: 120, maxHeight: 300)
            HStack {
                Spacer()
                HeaderButton(symbol: "xmark", label: "Dejarlos", enabled: true) { m.showLeftovers = false }
                HeaderButton(symbol: "trash", label: "Borrar marcados", enabled: !m.leftoverSelected.isEmpty) { m.deleteLeftovers() }
            }
        }
        .padding(22)
        .frame(width: 580)
        .background(HUDBackground())
        .preferredColorScheme(.dark)
    }
}


final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
}

@main
struct LACHUninstallApp: App {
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
        WindowGroup("LACH Uninstall") {
            ContentView().frame(minWidth: 760, minHeight: 520)
        }
    }
}
