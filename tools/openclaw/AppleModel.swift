// Optional on-device macOS engine. No network service, persistence or tools.
import Foundation
import FoundationModels

struct Request: Decodable {
    let instructions: String
    let language: String
    let prompt: String
}

@main
struct MicaAppleModel {
    static func fail(_ message: String) -> Never {
        FileHandle.standardError.write(Data((message + "\n").utf8))
        exit(1)
    }
    static func main() async {
        guard #available(macOS 26, *) else { fail("macOS 26 required") }
        let model = SystemLanguageModel.default
        if case .unavailable(let reason) = model.availability {
            fail("Apple Intelligence is unavailable (\(reason))")
        }
        if CommandLine.arguments.dropFirst().first == "--check" {
            print("Apple Intelligence available")
            for code in ["ca","en","es","it"] {
                print("\(code): \(model.supportsLocale(Locale(identifier: code)))")
            }
            return
        }
        do {
            let input = try JSONDecoder().decode(Request.self, from: FileHandle.standardInput.readDataToEndOfFile())
            guard model.supportsLocale(Locale(identifier: input.language)) else { fail("Unsupported language") }
            let session = LanguageModelSession(model: model, instructions: input.instructions)
            let answer = try await session.respond(to: input.prompt, options: GenerationOptions(maximumResponseTokens: 260))
            print(answer.content)
        } catch { fail("Local answer unavailable. Check the language, prompt length and model status.") }
    }
}
