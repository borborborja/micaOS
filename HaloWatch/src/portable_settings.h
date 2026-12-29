// Included from device.cpp. The NVS namespaces, pairing identities, PIN,
// automatic backup destinations and node tokens never cross this interface.
namespace Portable {
namespace {
constexpr const char *names[]={"name","city","lang","zone","lat","lon","weather","face","color","pixel",
  "brightness","idle","dark","shortcut","triple","hold","volume","dnd","aod","speech","swipes","daily",
  "alarm","lightTone","lightLevel","alarmSound","economy","doubleApp","tripleApp","holdApp","pages",
  "raise","order","lockMinutes","wifiEnabled","cover"};
bool scalar(const char *name){
  for(const char *key:names)if(!strcmp(key,name))return true;
  return false;
}
bool slotKey(const char *name,const char *pattern,unsigned limit){
  const auto n=strlen(pattern);
  return !strncmp(name,pattern,n) && name[n]>='0' && name[n]<'0'+int(limit) && !name[n+1];
}
bool addFields(cJSON *json){
  const auto o=options();
  const char *strings[]={o.name,o.city,o.targets[0],o.targets[1],o.targets[2],o.home.pages};
  const int values[]={int(watch_language()),o.zone,o.latE4,o.lonE4,o.useWeather,o.face,o.color,o.pixel,
    int(brightness.load()),o.idle,o.dark,o.shortcut,o.triple,o.hold,o.volume,o.dnd,o.aod,o.speech,o.swipes,
    o.daily,o.alarm,o.lightTone,o.lightLevel,Wake::shared.sound(),o.economy};
  const int other[]={int(Screen::raiseToWake.load()),int(Connections::order.load()),Screen::lockMinutes.load(),
    int(Wireless::read().enabled),int(Screen::coverToSleep.load())};
  static_assert(sizeof(names)/sizeof(*names)==sizeof(strings)/sizeof(*strings)+
                sizeof(values)/sizeof(*values)+sizeof(other)/sizeof(*other));
  unsigned k=0;
  for(unsigned i=0;i<2;++i)if(!cJSON_AddStringToObject(json,names[k++],strings[i]))return false;
  for(int value:values)if(!cJSON_AddNumberToObject(json,names[k++],value))return false;
  for(unsigned i=2;i<6;++i)if(!cJSON_AddStringToObject(json,names[k++],strings[i]))return false;
  for(int value:other)if(!cJSON_AddNumberToObject(json,names[k++],value))return false;
  for(unsigned i=1;i<Catalogue::sourceCount();++i){
    Catalogue::Source entry;
    if(!Catalogue::readSource(i,entry))return false;
    char field[]="repo0";field[4]=char('0'+i-1);
    auto *repo=cJSON_AddObjectToObject(json,field);
    if(!repo || !cJSON_AddStringToObject(repo,"name",entry.name) ||
       !cJSON_AddStringToObject(repo,"url",entry.url))return false;
  }
  for(unsigned i=0;i<Reminders::capacity;++i){
    const auto item=reminders.read(i);
    if(!item.utc || item.past() || item.utc<=time(nullptr))continue;
    char field[]="bell0";field[4]=char('0'+i);
    auto *bell=cJSON_AddObjectToObject(json,field);
    if(!bell || !cJSON_AddStringToObject(bell,"label",item.label) ||
       !cJSON_AddNumberToObject(bell,"utc",item.utc) || !cJSON_AddNumberToObject(bell,"alarm",item.alarm()))return false;
  }
  return true;
}
bool addWifi(cJSON *json){
  Wireless::Draft draft{Mica::get(known)};
  for(unsigned i=0;i<draft.table.count;++i){
    char field[]="wifi0";field[4]=char('0'+i);
    auto *wifi=cJSON_AddObjectToObject(json,field);
    auto &entry=draft.table.rows[i];
    if(!wifi || !cJSON_AddStringToObject(wifi,"ssid",entry.ssid) ||
       !cJSON_AddStringToObject(wifi,"password",entry.password))return false;
  }
  return true;
}
Code restoreWifi(cJSON *json){
  std::lock_guard<std::mutex> hold(preferenceWrite);
  Wireless::Draft next{known};
  for(auto *key=json->child;key;key=key->next){
    if(!slotKey(key->string,"wifi",Wireless::limit) || !cJSON_IsObject(key) ||
       cJSON_GetObjectItemCaseSensitive(json,key->string)!=key)return Invalid;
  }
  for(int i=Wireless::limit-1;i>=0;--i){
    char field[]="wifi0";field[4]=char('0'+i);
    auto *wifi=cJSON_GetObjectItemCaseSensitive(json,field);
    if(!wifi)continue;
    Wifi entry;
    const bool valid=cJSON_GetArraySize(wifi)==2 && cJSON_HasObjectItem(wifi,"password") &&
      strField(wifi,"ssid",entry.ssid,sizeof(entry.ssid)) &&
      strField(wifi,"password",entry.password,sizeof(entry.password)) && Wireless::valid(entry);
    const bool added=valid && next.table.prefer(entry);
    wipe(&entry,sizeof(entry));
    if(!added)return valid?Space:Invalid;
  }
  next.table.enabled=known.enabled;
  return !locked && Wireless::persist(next.table)?Ok:Storage;
}
Code restoreFields(cJSON *json){
  long raise=Screen::raiseToWake,cover=Screen::coverToSleep,order=long(Connections::order.load()),minutes=Screen::lockMinutes;
  long enabled=Wireless::read().enabled;
  if(!intField(json,"raise",0,1,raise) || !intField(json,"cover",0,1,cover) || !intField(json,"order",0,2,order) ||
     !intField(json,"wifiEnabled",0,1,enabled) || !intField(json,"lockMinutes",0,30,minutes) ||
     minutes!=Screen::validDelay(minutes))return Invalid;
  unsigned newSources=0,added=0;
  const auto now=time(nullptr);
  // Only short-lived, still active reminders. Shared alarms belong to their
  // paired handset and are not portable. Existing reminders are left intact.
  for(int pass=0;pass<2;++pass){
    for(auto *field=json->child;field;field=field->next){
      const char *name=field->string;
      if(!name || cJSON_GetObjectItemCaseSensitive(json,name)!=field)return Invalid;
      if(scalar(name))continue;
      if(!cJSON_IsObject(field))return Invalid;
      if(slotKey(name,"repo",Catalogue::maxSources)){
        Catalogue::Source repo{};
        if(cJSON_GetArraySize(field)!=2 || !strField(field,"name",repo.name,sizeof(repo.name)) ||
           !strField(field,"url",repo.url,sizeof(repo.url)) || !repo.name[0] || !repo.url[0])return Invalid;
        auto error=Catalogue::registerSource(repo,pass!=0);
        if(error && !strcmp(error,"!repoexists"))continue;
        if(error)return !strcmp(error,"!repofull")?Space:Invalid;
        if(!pass && ++newSources+Catalogue::sourceCount()>Catalogue::maxSources+1)return Space;
      }else if(slotKey(name,"bell",Reminders::capacity)){
        long alarm=0;
        auto *utc=cJSON_GetObjectItemCaseSensitive(field,"utc");
        char label[sizeof(Reminder::label)]{};
        if(cJSON_GetArraySize(field)!=3 || !intField(field,"alarm",0,1,alarm) ||
           !strField(field,"label",label,sizeof(label)) || !cJSON_IsNumber(utc) ||
           utc->valuedouble<1704067200. || utc->valuedouble>=4102444800. ||
           utc->valuedouble!=trunc(utc->valuedouble))return Invalid;
        const auto due=time_t(utc->valuedouble);
        if(due<=now)continue;
        if(!validTime(now) || due-now>26*3600 || !watchText(label,strlen(label)))return Invalid;
        bool found=false;
        for(unsigned j=0;j<Reminders::capacity;++j){
          auto item=reminders.read(j);
          if(item.utc==due && item.alarm()==bool(alarm) && !strcmp(item.label,label))found=true;
        }
        if(found)continue;
        if(!pass && ++added+reminders.count()>Reminders::capacity)return Space;
        if(pass && !reminders.at(now,due,label,alarm))return Storage;
      }else return Invalid;
    }
    if(!pass){
      if(!applyConfig(json))return storageError?Storage:Invalid;
      if(cJSON_HasObjectItem(json,"wifiEnabled")){
        std::lock_guard<std::mutex> hold(preferenceWrite);
        Wireless::Draft next{known};
        next.table.enabled=uint8_t(enabled);
        if(!Wireless::persist(next.table))return Storage;
      }
      if(cJSON_HasObjectItem(json,"raise"))Screen::raiseToWake=raise!=0;
      if(cJSON_HasObjectItem(json,"cover"))Screen::coverToSleep=cover!=0;
      if(cJSON_HasObjectItem(json,"lockMinutes"))Screen::lockMinutes=uint8_t(minutes);
      if(cJSON_HasObjectItem(json,"order"))Connections::order=Connections::decode(uint8_t(order));
    }
  }
  return Ok;
}
}
bool settings(char *dest,size_t cap,bool secrets){
  cJSON *root=cJSON_CreateObject();
  const bool ok=root && (secrets?addWifi(root):addFields(root)) &&
    cJSON_PrintPreallocated(root,dest,int(cap),false);
  clearConfig(root);
  return ok;
}
Code configure(const char *text,size_t size,bool secrets){
  if(locked || closing || otaPending)return Locked;
  auto *json=parseConfig(text,size);
  auto code=json && json->child?(secrets?restoreWifi(json):restoreFields(json)):Invalid;
  clearConfig(json);
  return code;
}
} // namespace Portable
