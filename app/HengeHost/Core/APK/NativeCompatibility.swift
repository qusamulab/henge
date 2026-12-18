import Foundation

extension APKPreparation {
    struct Symbol: Codable, Hashable, Sendable {
        let name: String
        let weak: Bool
        let type: UInt32

        enum Effect: String {
            case optional = "weak"
            case abort = "stops if called"
            case blocked = "blocks loading"
        }

        var effect: Effect {
            if weak { return .optional }
            return type == 2 ? .abort : .blocked // ELF STT_FUNC
        }

        var description: String { "\(name) (\(effect.rawValue))" }
    }

    struct Library: Codable, Identifiable, Sendable {
        let name: String
        var soname: String?
        var needed: [String] = []
        var imports: [Symbol] = []
        var exports: [String] = []
        var error: String?
        var digest: String?
        var id: String { name }
        var dylibName: String { String(name.dropLast(3)) + ".dylib" }
    }
}

/// Resolve the same dependency graph for the detail screen, exported report and launch checks.
struct NativeCompatibility: Sendable {
    struct Check: Identifiable, Sendable {
        let name: String
        let importCount: Int
        let unresolved: [APKPreparation.Symbol]
        let missing: [String]
        let error: String?
        var id: String { name }
        var summary: String { "\(importCount) imports, \(unresolved.count) unresolved" }

        var issues: [String] {
            if let error { return ["\(name): \(error)"] }
            let dependencies = missing.map { "\(name): missing library \($0)" }
            return dependencies + unresolved.filter { $0.effect == .blocked }.map {
                "\(name): unresolved data/unknown symbol \($0.name)"
            }
        }
    }

    let checks: [Check]
    var issues: [String] { checks.flatMap(\.issues) }

    init(_ libraries: [APKPreparation.Library]) {
        // Preserve archive order for duplicate SONAMEs and aliases.
        var index: [String: Int] = [:]
        for (i, library) in libraries.enumerated() {
            if index[library.name] == nil { index[library.name] = i }
            if let alias = library.soname, index[alias] == nil { index[alias] = i }
        }
        checks = libraries.enumerated().map { i, library in
            var queue = [i]
            var seen: Set<Int> = [i]
            var exports = Set<String>()
            var cursor = 0
            while cursor < queue.count {
                let dependency = libraries[queue[cursor]]
                cursor += 1
                exports.formUnion(dependency.exports)
                for name in dependency.needed {
                    if let next = index[name], seen.insert(next).inserted { queue.append(next) }
                }
            }
            let missing = library.needed.filter { index[$0] == nil && henge_is_system_library($0) == 0 }
            let unresolved = library.imports.filter { !exports.contains($0.name) && henge_shim_provides($0.name) == 0 }
            return Check(name: library.name, importCount: library.imports.count, unresolved: unresolved,
                         missing: missing, error: library.error)
        }
    }
}
