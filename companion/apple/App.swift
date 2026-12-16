import SwiftUI

@main
struct PocketApp:App {
    @StateObject private var store=Pocket()
    #if os(iOS)
    @StateObject private var companion=WristLink.shared
    #endif
    var body:some Scene {
        #if os(macOS)
        Window("Mica Pocket",id:"main") {
            PocketView(store:store)
                .frame(minWidth:380,minHeight:560)
                .onReceive(NotificationCenter.default.publisher(for:NSApplication.willTerminateNotification)) { _ in
                    store.save()
                    store.cancel()
                    store.watch.disconnect()
                }
        }
        .defaultSize(width:930,height:780)
        .windowResizability(.contentMinSize)
        #else
        WindowGroup { PocketView(store:store).environmentObject(companion) }
        #endif
    }
}
