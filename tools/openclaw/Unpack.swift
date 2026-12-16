// Use the very same bounded Ogg parser and native Opus decoder as Mica Pocket.
import Foundation

@main struct Unpack {
    static func main() {
        let args=CommandLine.arguments
        guard args.count==3 else {exit(64)}
        let source=URL(fileURLWithPath:args[1])
        let target=URL(fileURLWithPath:args[2])
        guard target.pathExtension=="wav",!FileManager.default.fileExists(atPath:target.path) else { exit(73) }
        do {try Sound.unpack(source,to:target)}
        catch {
            try? FileManager.default.removeItem(at:target)
            exit(65)
        }
    }
}
