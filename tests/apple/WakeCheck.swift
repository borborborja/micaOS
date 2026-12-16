import Foundation

@MainActor private final class Peer:WakeChannel{
    var peer:UUID?=UUID()
    var sent=[String]()
    @discardableResult func sendWake(_ s:String)->Bool{sent.append(s);return true}
}

@main struct AppleWakeTests {
    @MainActor static func main()async throws{
        let spring=WakePlan("=2279159024,0,150,1,0,1774661400,0,0,0,0,0,0,0")!
        let fall=WakePlan("=3050948000,0,150,1,0,1792888200,0,0,0,0,0,0,0")!
        let values=[Int](repeating:0,count:8)
        let springDays=spring.events(now:1774661400,done:values,later:values)
        precondition(springDays.count==13 && spring.label(springDays[1].time)=="30/03 · 02:30")
        let autumnDays=fall.events(now:1792888200,done:values,later:values)
        precondition(autumnDays.count==14 && autumnDays[1].time==1792888200+90000)
        let fixture="=2343325674,1,420,1,2,1782975600,1782975900,0,0,0,0,0,0"
        precondition(WakePlan(fixture+",")==nil && WakePlan(fixture.replacingOccurrences(of:"420",with:"421"))==nil)
        precondition(WakeEvent("-1,1782975900")==nil && WakeEvent("9,1782975900")==nil)
        let suite="mica-wake-test-"+UUID().uuidString
        let config=UserDefaults(suiteName:suite)!
        defer{config.removePersistentDomain(forName:suite)}
        let peer=Peer(),approved=peer.peer
        var now=1782975560
        let client=WakeSync(peer,defaults:config,now:{now})
        client.packet(fixture)
        precondition(!client.paired)
        client.pair()
        let invitation=peer.sent.last!
        precondition(invitation.hasPrefix("U?") && invitation.utf8.count==18)
        client.packet("!confirm");client.packet(fixture)
        precondition(client.online && client.plan?.sound==2 && !client.busy)
        client.edit("~1",revision:9)
        precondition(peer.sent.count==1)
        client.edit("~1",revision:2343325674)
        precondition(peer.sent.last=="U~2343325674,1")
        client.packet("!changed");client.packet(fixture)
        now=1782975601
        let first=client.events.first!
        client.finish(first,later:true)
        try await Task.sleep(for:.milliseconds(20))
        precondition(peer.sent.last=="UZ0,1782975600,1782975901")
        client.packet("Z0,1782975600,1782975901")
        precondition(peer.sent.last=="UA0,1782975600")
        precondition(client.events.contains(WakeEvent(7,1782975901)))
        client.disconnect()
        let c=WakeSync(peer,defaults:config,now:{now})
        precondition(c.paired && c.events.contains(WakeEvent(7,1782975901)))
        peer.peer=UUID();c.connect()
        c.packet("!off");precondition(c.paired && !c.online)
        peer.peer=approved;c.connect()
        precondition(peer.sent.last=="U:"+invitation.dropFirst(2))
        c.packet(fixture)
        now=1782975902
        c.packet("S1,1782975600,0")
        precondition(c.events.contains(WakeEvent(1,1782975900)))
        c.packet("S1,1782975900,0")
        precondition(peer.sent.last=="UA1,1782975900" && !c.events.contains(WakeEvent(1,1782975900)))
        c.unlink()
        precondition(peer.sent.last=="U-"+invitation.dropFirst(2) && !c.paired && c.plan==nil)
        print("Apple · alarm schedule, daylight saving, pairing, replay, Snooze and Stop, restart and unlink OK")
    }
}
