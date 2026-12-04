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
            // LACH Music siempre de primero.
            let la = a.name.lowercased().hasPrefix("lach"), lb = b.name.lowercased().hasPrefix("lach")
            if la != lb { return la }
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

    init() {
        refresh()
        // Para pruebas: abrir con  -buscar texto
        if let q = UserDefaults.standard.string(forKey: "buscar") { search = q }
    }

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


// MARK: - Interfaz (limpia y clara, estilo Apple, acento verde)

extension Color {
    static let uBG = Color(red: 0.961, green: 0.961, blue: 0.969)      // #F5F5F7
    static let uCard = Color.white
    static let uText = Color(red: 0.114, green: 0.114, blue: 0.122)    // #1D1D1F
    static let uSub = Color(red: 0.431, green: 0.431, blue: 0.451)     // #6E6E73
    static let uLine = Color(red: 0.898, green: 0.898, blue: 0.918)
    static let uGreen = Color(red: 0.14, green: 0.70, blue: 0.36)
    static let uGreenSoft = Color(red: 0.14, green: 0.70, blue: 0.36).opacity(0.12)
    static let uRed = Color(red: 1.0, green: 0.23, blue: 0.19)         // #FF3B30
    static let uPill = Color(red: 0.925, green: 0.925, blue: 0.937)
}

/// Sombras suaves. Se apagan con LACH_NO_FX=1 (Macs sin tarjeta gráfica, como el de prueba).
let hudFX = ProcessInfo.processInfo.environment["LACH_NO_FX"] == nil

extension View {
    @ViewBuilder func softShadow(_ r: CGFloat = 12, y: CGFloat = 4, opacity: Double = 0.06) -> some View {
        if hudFX { self.shadow(color: Color.black.opacity(opacity), radius: r, x: 0, y: y) } else { self }
    }
    func card(_ radius: CGFloat = 18) -> some View {
        self
            .background(RoundedRectangle(cornerRadius: radius, style: .continuous).fill(Color.uCard))
            .overlay(RoundedRectangle(cornerRadius: radius, style: .continuous).stroke(Color.uLine, lineWidth: hudFX ? 0 : 1))
            .softShadow()
    }
}

/// Líneas finas horizontales (efecto de metal cepillado).
struct BrushLines: Shape {
    func path(in r: CGRect) -> Path {
        var p = Path()
        var y = r.minY + 1
        var i = 0
        while y < r.maxY {
            let inset = CGFloat((i * 37) % 23)
            p.move(to: CGPoint(x: r.minX + inset, y: y))
            p.addLine(to: CGPoint(x: r.maxX - CGFloat((i * 53) % 31), y: y))
            y += 2; i += 1
        }
        return p
    }
}

/// Tornillo plateado de cabeza plana con ranura.
struct Screw: View {
    var angle: Double
    var body: some View {
        ZStack {
            Circle().fill(Color.black.opacity(0.55)).frame(width: 11, height: 11).offset(y: 0.6)
            Circle().fill(RadialGradient(colors: [Color(white: 0.97), Color(white: 0.68), Color(white: 0.38)],
                                         center: UnitPoint(x: 0.35, y: 0.3), startRadius: 0, endRadius: 7))
                .frame(width: 10, height: 10)
            Circle().stroke(Color.black.opacity(0.35), lineWidth: 0.5).frame(width: 10, height: 10)
            Rectangle().fill(Color(white: 0.25)).frame(width: 7, height: 1.4).rotationEffect(.degrees(angle))
        }
    }
}

/// Placa de metal negro brillante, atornillada en las cuatro esquinas.
struct MetalPlate: View {
    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 10, style: .continuous)
        ZStack {
            shape.fill(LinearGradient(colors: [Color(white: 0.09), Color(white: 0.02), Color(white: 0.0), Color(white: 0.04)],
                                      startPoint: .top, endPoint: .bottom))
            BrushLines().stroke(Color.white.opacity(0.02), lineWidth: 0.6).clipShape(shape)
            // Brillo diagonal
            shape.fill(LinearGradient(stops: [
                .init(color: Color.white.opacity(0.0), location: 0.0),
                .init(color: Color.white.opacity(0.08), location: 0.42),
                .init(color: Color.white.opacity(0.015), location: 0.55),
                .init(color: Color.white.opacity(0.0), location: 1.0)],
                startPoint: .topLeading, endPoint: .bottomTrailing))
            // Reflejo superior
            VStack(spacing: 0) {
                shape.fill(LinearGradient(colors: [Color.white.opacity(0.07), Color.white.opacity(0.0)], startPoint: .top, endPoint: .bottom))
                    .frame(height: 22)
                Spacer(minLength: 0)
            }
            .clipShape(shape)
            // Bisel: borde claro arriba, oscuro abajo
            shape.stroke(LinearGradient(colors: [Color.white.opacity(0.32), Color.white.opacity(0.04), Color.black.opacity(0.7)],
                                        startPoint: .top, endPoint: .bottom), lineWidth: 1.2)
            shape.inset(by: 3).stroke(Color.black.opacity(0.5), lineWidth: 0.6)
            VStack {
                HStack { Screw(angle: 35); Spacer(); Screw(angle: -20) }
                Spacer()
                HStack { Screw(angle: 110); Spacer(); Screw(angle: 60) }
            }
            .padding(8)
        }
    }
}

struct RoundCheck: View {
    let on: Bool
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            ZStack {
                Circle().fill(on ? Color.uGreen : Color.white)
                Circle().stroke(on ? Color.uGreen : Color(white: 0.78), lineWidth: 1.5)
                if on {
                    Image(systemName: "checkmark").font(.system(size: 9, weight: .bold)).foregroundColor(.white)
                }
            }
            .frame(width: 18, height: 18)
            .contentShape(Circle())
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
            HStack(spacing: 5) { Image(systemName: symbol); Text(label) }
                .font(.system(size: 12, weight: .medium))
                .padding(.horizontal, 13).padding(.vertical, 6)
                .foregroundColor(enabled ? .uText : Color(white: 0.7))
                .background(Capsule().fill(Color.uPill))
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
            .font(.system(size: 10, weight: .semibold))
            .padding(.horizontal, 9).padding(.vertical, 4)
            .foregroundColor(on ? .white : .uSub)
            .background(Capsule().fill(on ? Color.uGreen : Color.uPill))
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
                HStack(spacing: 8) {
                    Image(systemName: "exclamationmark.circle.fill").foregroundColor(.orange)
                    Text("Cierra \(m.runningDAWs.joined(separator: ", ")) antes de desinstalar.")
                        .foregroundColor(.uText)
                    Spacer()
                    Button("Ya lo cerré") { m.checkDAWs() }.buttonStyle(.plain).foregroundColor(.uGreen)
                }
                .font(.system(size: 12, weight: .medium))
                .padding(.horizontal, 16).padding(.vertical, 10)
                .card(12)
                .padding(.horizontal, 24).padding(.bottom, 8)
            }
            searchBar
            list
            footer
        }
        .background(Color.uBG)
        .preferredColorScheme(.light)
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
        HStack(alignment: .center, spacing: 14) {
            HStack(spacing: 14) {
                if let img = NSImage(named: "lach_logo") {
                    Image(nsImage: img).resizable().interpolation(.high).scaledToFit().frame(height: 30)
                } else {
                    Text("LACH").font(.system(size: 22, weight: .black)).foregroundColor(.white)
                }
                Rectangle().fill(Color.white.opacity(0.25)).frame(width: 1, height: 26)
                Text("Uninstall").font(.system(size: 22, weight: .semibold)).foregroundColor(.white)
            }
            .padding(.horizontal, 34).padding(.vertical, 14)
            .background(MetalPlate())
            .softShadow(8, y: 4, opacity: 0.30)
            Spacer()
            HeaderButton(symbol: "arrow.uturn.backward", label: "Deshacer", enabled: !m.undoStack.isEmpty && !m.busy) { m.undo() }
            HeaderButton(symbol: "arrow.uturn.forward", label: "Rehacer", enabled: !m.redoStack.isEmpty && !m.busy) { m.redo() }
            HeaderButton(symbol: "arrow.clockwise", label: "Actualizar", enabled: !m.busy) { m.refresh() }
        }
        .padding(.horizontal, 24).padding(.top, 20).padding(.bottom, 16)
    }

    var searchBar: some View {
        HStack(spacing: 8) {
            Image(systemName: "magnifyingglass").foregroundColor(.uSub)
            TextField("Buscar plugin o compañía", text: $m.search).textFieldStyle(.plain)
                .font(.system(size: 13)).foregroundColor(.uText)
            if !m.search.isEmpty {
                Button { m.search = "" } label: { Image(systemName: "xmark.circle.fill") }
                    .buttonStyle(.plain).foregroundColor(Color(white: 0.7))
            }
            Text("\(m.totalPlugins) plugins · \(m.groups.count) compañías")
                .font(.system(size: 11)).foregroundColor(.uSub)
        }
        .padding(.horizontal, 14).padding(.vertical, 10)
        .background(RoundedRectangle(cornerRadius: 10, style: .continuous).fill(Color.uPill))
        .padding(.horizontal, 24).padding(.bottom, 14)
    }

    var list: some View {
        ScrollView {
            LazyVStack(alignment: .leading, spacing: 16) {
                if m.groups.isEmpty {
                    Text("No encontré plugins instalados.").foregroundColor(.uSub).padding(30)
                } else if m.filtered.isEmpty {
                    Text("Nada coincide con “\(m.search)”.").foregroundColor(.uSub).padding(30)
                }
                ForEach(m.filtered) { g in
                    VStack(alignment: .leading, spacing: 0) {
                        HStack(spacing: 12) {
                            RoundCheck(on: m.isOn(g)) { m.set(g, !m.isOn(g)) }
                            Text(g.name).font(.system(size: 15, weight: .semibold)).foregroundColor(.uText)
                            Text("\(g.plugins.count)")
                                .font(.system(size: 11, weight: .semibold)).foregroundColor(.uGreen)
                                .padding(.horizontal, 7).padding(.vertical, 2)
                                .background(Capsule().fill(Color.uGreenSoft))
                            Spacer()
                        }
                        .padding(.horizontal, 18).padding(.vertical, 14)
                        ForEach(Array(g.plugins.enumerated()), id: \.element.id) { _, p in
                            Rectangle().fill(Color.uLine).frame(height: 1).padding(.leading, 48)
                            HStack(spacing: 12) {
                                RoundCheck(on: m.isOn(p)) { m.set(p, !m.isOn(p)) }
                                Text(p.name).font(.system(size: 13)).foregroundColor(.uText)
                                if !p.version.isEmpty {
                                    Text(p.version).font(.system(size: 11)).foregroundColor(.uSub)
                                }
                                Spacer()
                                ForEach(p.files) { f in
                                    FormatChip(file: f, on: m.selected.contains(f.id)) { m.toggle(f) }
                                }
                            }
                            .padding(.leading, 48).padding(.trailing, 18).padding(.vertical, 10)
                            .background(m.isOn(p) ? Color.uGreenSoft.opacity(0.5) : Color.clear)
                        }
                        Spacer().frame(height: 4)
                    }
                    .clipShape(RoundedRectangle(cornerRadius: 18, style: .continuous))
                    .card()
                }
            }
            .padding(.horizontal, 24).padding(.top, 2).padding(.bottom, 16)
        }
        // Al buscar, la lista vuelve arriba (antes se quedaba abajo y parecía vacía).
        .id(m.search.trimmingCharacters(in: .whitespaces).lowercased())
    }

    var footer: some View {
        let active = !m.selected.isEmpty && !m.busy
        return HStack(spacing: 14) {
            if m.busy { ProgressView().scaleEffect(0.6).frame(width: 16, height: 16) }
            Text(m.notice ?? "Marca los plugins que quieres borrar. Toca VST3, AU… para elegir solo ese formato.")
                .font(.system(size: 12)).foregroundColor(.uSub).lineLimit(2)
            Spacer()
            Button {
                m.checkDAWs()
                confirm = true
            } label: {
                Text(m.selectedPlugins.isEmpty ? "Desinstalar" : "Desinstalar \(m.selectedPlugins.count)")
                    .font(.system(size: 14, weight: .semibold))
                    .padding(.horizontal, 26).padding(.vertical, 10)
                    .foregroundColor(active ? .white : Color(white: 0.65))
                    .background(Capsule().fill(active ? Color.uRed : Color.uPill))
            }
            .buttonStyle(.plain)
            .disabled(!active)
        }
        .padding(.horizontal, 24).padding(.vertical, 14)
        .background(Color.white.opacity(0.85))
        .overlay(Rectangle().fill(Color.uLine).frame(height: 1), alignment: .top)
    }

    var leftoverSheet: some View {
        VStack(alignment: .leading, spacing: 12) {
            Text("Restos que dejaron estos plugins").font(.system(size: 17, weight: .semibold)).foregroundColor(.uText)
            Text("Presets, ajustes o carpetas de soporte. Solo se borran los que marques, y se borran para siempre. Si no estás seguro, déjalos.")
                .font(.system(size: 12)).foregroundColor(.uSub).fixedSize(horizontal: false, vertical: true)
            ScrollView {
                VStack(alignment: .leading, spacing: 10) {
                    ForEach(m.leftovers) { lo in
                        HStack(alignment: .top, spacing: 10) {
                            RoundCheck(on: m.leftoverSelected.contains(lo.id)) {
                                if m.leftoverSelected.contains(lo.id) { m.leftoverSelected.remove(lo.id) } else { m.leftoverSelected.insert(lo.id) }
                            }
                            VStack(alignment: .leading, spacing: 1) {
                                Text(lo.reason).font(.system(size: 12, weight: .medium)).foregroundColor(.uText)
                                Text(lo.url.path).font(.system(size: 10)).foregroundColor(.uSub)
                            }
                        }
                    }
                }
            }
            .frame(minHeight: 120, maxHeight: 300)
            HStack {
                Spacer()
                HeaderButton(symbol: "xmark", label: "Dejarlos", enabled: true) { m.showLeftovers = false }
                Button { m.deleteLeftovers() } label: {
                    Text("Borrar marcados").font(.system(size: 12, weight: .semibold))
                        .padding(.horizontal, 14).padding(.vertical, 6)
                        .foregroundColor(.white)
                        .background(Capsule().fill(m.leftoverSelected.isEmpty ? Color(white: 0.8) : Color.uRed))
                }
                .buttonStyle(.plain).disabled(m.leftoverSelected.isEmpty)
            }
        }
        .padding(24)
        .frame(width: 580)
        .background(Color.uBG)
        .preferredColorScheme(.light)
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
