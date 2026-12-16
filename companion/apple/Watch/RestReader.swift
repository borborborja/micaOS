import Combine
import Foundation
#if MICA_HEALTH
import HealthKit
#endif

/// Read-only, foreground-only. No network or persistent sample storage.
@MainActor final class RestReader:ObservableObject {
    @Published private(set) var cue=NightCue.neutral
    @Published private(set) var empty=false
    @Published private(set) var checking=false
    #if MICA_HEALTH
    private var store:HKHealthStore?
    private var query:HKSampleQuery?
    private var request:UUID?
    var available:Bool {HKHealthStore.isHealthDataAvailable()}
    func reset(){
        if let query {store?.stop(query)}
        query=nil
        request=nil
        cue = .neutral
        empty=false;checking=false
    }
    func refresh(ask:Bool){
        guard available,!checking,let sleep=HKCategoryType.categoryType(forIdentifier:.sleepAnalysis) else {return}
        let nonce=UUID()
        reset()
        request=nonce;checking=true
        let reader=HKHealthStore()
        store=reader
        Task {
            if ask {
                do {try await reader.requestAuthorization(toShare:[],read:[sleep])}
                catch {
                    if request==nonce {empty=true;checking=false}
                    return
                }
            }
            guard request==nonce else {return}
            let now=Date(),calendar=Calendar.current
            let start=calendar.date(byAdding:.day,value:-8,to:now) ?? now
            let predicate=HKQuery.predicateForSamples(withStart:start,end:now)
            let search=HKSampleQuery(sampleType:sleep,predicate:predicate,limit:HKObjectQueryNoLimit,sortDescriptors:nil) {
                [weak self] _,results,_ in
                let samples=(results as? [HKCategorySample] ?? []).compactMap { item -> DateInterval? in
                    guard let stage=HKCategoryValueSleepAnalysis(rawValue:item.value),
                          [.asleepUnspecified,.asleepCore,.asleepDeep,.asleepREM].contains(stage),
                          item.startDate<item.endDate else {return nil}
                    return DateInterval(start:item.startDate,end:item.endDate)
                }
                let cue=NightCue.make(samples,at:now,using:calendar)
                let empty=samples.isEmpty
                Task { @MainActor in
                    guard let self,self.request==nonce else {return}
                    self.cue=cue;self.empty=empty;self.query=nil;self.checking=false
                }
            }
            query=search
            reader.execute(search)
        }
    }
    #else
    var available:Bool {false}
    func reset(){}
    func refresh(ask:Bool){}
    #endif
}
