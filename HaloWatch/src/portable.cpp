#ifdef ARDUINO_ARCH_ESP32
#include "portable.h"
#include "portable_media.h"
#include "pocket_update.h"
#include "device.h"
#include "studio_store.h"
#include "catalogue.h"
#include "phone.h"
#include "backup.h"
#include "note_format.h"
#include <Halo.h>
#include <esp_partition.h>
#include <mbedtls/base64.h>
#include <mutex>
#include <new>

namespace Mica::Portable {
namespace {
using Studio::Files::Buffer;
using Studio::Files::allocate;
constexpr char temporary[]="/.restore";
constexpr unsigned configBytes=4096, mediaBytes=0x700000, recordingBytes=0xfe0000;
enum class Kind { None, Settings, Private, Record, Note, Music };
struct Store {
  Upgrade upgrade;
  Request request{};
  unsigned cursor=0,slot=0,index=0;
  bool reserved=false,staging=false;
  Kind kind=Kind::None;
  uint32_t length=0,position=0;
  char destination[24]{};
  Buffer content;
  File file;
  Library tracks;
  const esp_partition_t *music=nullptr;
  uint8_t scratch[4096]{};

  Code open(const Request &r){
    const auto radio=Mica::radio.load();
    if(locked || closing || otaPending)return Locked;
    if((r.panel()?radio!=Radio::Portal:radio!=Radio::Off && radio!=Radio::Phone && radio!=Radio::Sync) ||
       Catalogue::running() || VoiceBackup::running() || !Studio::portableReady())return Busy;
    if((r.flags&files) && recordings_state()!=RecordingState::Idle)return Busy;
    request=r;cursor=index=0;
    music=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_FAT,"ffat");
    if(music && music->size!=mediaBytes)music=nullptr;
    return Ok;
  }
  void release(){
    content.reset();
    if(file)file.close();
    if(staging)LittleFS.remove(temporary);
    if(reserved)recordings_unlock_files(staging);
    reserved=staging=false;length=position=0;kind=Kind::None;
    wipe(scratch,sizeof(scratch));
  }
  void close(){upgrade.close();release();request={};}
  bool reserve(){return reserved=recordings_lock_files();}
  bool privateAllowed()const{return request.flags&credentials;}
  Code getSettings(Item &item,bool secrets){
    auto buf=allocate(configBytes+8);
    if(!buf)return Space;
    auto *p=reinterpret_cast<char *>(buf.get());
    if(!settings(p,configBytes+8,secrets))return Storage;
    if(secrets && !strcmp(p,"{}"))return End;
    const auto n=strlen(p);
    if(n>configBytes)return Space;
    content=std::move(buf);
    kind=secrets?Kind::Private:Kind::Settings;
    strcpy(item.name,secrets?"private.json":"settings.json");
    item.size=length=uint32_t(n);
    return Ok;
  }
  Code getSlot(Item &item,unsigned i){
    if(!reserve())return Busy;
    Studio::Files::Record record;
    auto code=Studio::Files::load(i,record);
    recordings_unlock_files(false);reserved=false;
    if(code==Studio::Files::Missing)return End;
    if(code!=Studio::Files::Ok)return code==Studio::Files::Retry?Storage:Damaged;
    const auto *body=record.body.get();
    const bool home=i<Mini::slots && record.size>=5 && !memcmp(body,"MHA1\n",5);
    // Without an explicit grant only the Casa launcher is portable.
    const auto *bytes=home&&!privateAllowed()?reinterpret_cast<const uint8_t *>(Mini::homeManifest):body;
    const auto n=home&&!privateAllowed()?Mini::homeBytes:record.size;
    uint8_t h[Studio::Files::extended]{};
    Studio::Files::pack(h,i,bytes,n,home&&!privateAllowed()?Mini::State{}:record.saved);
    const auto size=Studio::Files::prefix(h);
    content=allocate(n+size);
    if(!content)return Space;
    memcpy(content.get(),h,size);memcpy(content.get()+size,bytes,n);
    snprintf(item.name,sizeof(item.name),"slot-%02u.mw",i);
    item.size=length=n+size;kind=Kind::Record;
    return Ok;
  }
  Code getNote(Item &item,VoiceClip clip){
    if(!clip.id || !reserve())return Busy;
    snprintf(destination,sizeof(destination),"/R%03lu.%s",(unsigned long)clip.id,clip.compact()?"mca":"pcm");
    file=LittleFS.open(destination,FILE_READ);
    if(!file || file.isDirectory() || !file.size() || file.size()>recordingBytes)return Storage;
    strcpy(item.name,destination+1);
    item.size=length=file.size();kind=Kind::Note;
    return Ok;
  }
  bool readMusic(uint32_t at,uint8_t *dest,unsigned n){
    return tracks.read([this](uint32_t start,uint8_t *p,unsigned count){
      return esp_partition_read(music,start,p,count)==ESP_OK;
    },at,dest,n);
  }
  Code library(){
    if(!music)return End;
    if(esp_partition_read(music,0,scratch,Library::headerBytes)!=ESP_OK)return Storage;
    if(memcmp(scratch,"HWM1",4))return End;
    return tracks.parse(scratch,Library::headerBytes,music->size)?Ok:Damaged;
  }
  Code next(Item &item){
    if(kind!=Kind::None)return Invalid;
    if(!cursor){++cursor;return getSettings(item,false);}
    if(cursor==1){
      ++cursor;
      if(privateAllowed()){auto s=getSettings(item,true);if(s!=End)return s;}
    }
    if(!(request.flags&files))return End;
    if(cursor==2 && !Studio::flush())return Storage;
    while(cursor<2+Studio::storageSlots){
      auto status=getSlot(item,cursor++-2);
      if(status!=End)return status;
    }
    if(index<recordings_count())return getNote(item,recordings_clip(recordings_count()-1-index++));
    if(cursor++==2+Studio::storageSlots){
      auto status=library();
      if(status!=Ok)return status;
      strcpy(item.name,"music.hwm");
      item.size=length=tracks.size;kind=Kind::Music;
      return Ok;
    }
    return End;
  }
  bool read(uint8_t *out,unsigned n){
    if(position>length || n>length-position)return false;
    if(content)memcpy(out,content.get()+position,n);
    else if(kind==Kind::Music){if(!readMusic(position,out,n))return false;}
    else if(!file || file.read(out,n)!=n)return false;
    position+=n;return true;
  }
  bool verify(File &src,uint32_t checksum){
    if(!src || src.size()!=length || !src.seek(0))return false;
    uint32_t crc=0;
    for(uint32_t i=0;i<length;){
      const size_t n=min(sizeof(scratch),size_t(length-i));
      if(src.read(scratch,n)!=n || locked || closing)return false;
      crc=update(crc,scratch,n);i+=n;
      if(!(i%131072u))delay(1);
    }
    return crc==checksum;
  }
  Code stage(){
    if(!reserved || length+8192u>recordings_free_bytes())return Space;
    file=LittleFS.open(temporary,FILE_WRITE);
    staging=bool(file);
    return staging?Ok:Storage;
  }
  Code newNote(uint32_t id,bool compact,uint32_t checksum){
    if(!reserve())return Busy;
    if(compact?(length<NoteFormat::headerSize+NoteFormat::stride):bool(length%4))return Invalid;
    // A repeated restore is a no-op, including after an ID collision.
    const auto replaced=recordings_find(id);
    for(unsigned i=0;i<recordings_count();++i){
      auto old=recordings_clip(i);
      if(old.compact()!=compact)continue;
      char candidate[24];
      snprintf(candidate,sizeof(candidate),"/R%03lu.%s",(unsigned long)old.id,compact?"mca":"pcm");
      auto check=LittleFS.open(candidate,FILE_READ);
      if(check && check.size()==length && verify(check,checksum))return Same;
    }
    if(recordings_count()>=VoiceBackup::limit)return Space;
    // IDs are local to the destination and are also used by voice receipts.
    const auto highest=recordings_last_id();
    if(replaced.id || id<=highest || id>highest+1000000u)id=highest+1;
    if(!id || id==UINT32_MAX)return Space;
    snprintf(destination,sizeof(destination),"/R%03lu.%s",(unsigned long)id,compact?"mca":"pcm");
    if(LittleFS.exists(destination))return Conflict;
    kind=Kind::Note;
    return stage();
  }
  Code newMusic(uint32_t checksum){
    if(!music || length<65536+256 || length>music->size)return Invalid;
    const auto current=library();
    if(current==Ok){
      if(tracks.size!=length)return Conflict;
      uint32_t crc=0;
      for(uint32_t i=0;i<length;){
        unsigned n=min(unsigned(sizeof(scratch)),unsigned(length-i));
        if(!readMusic(i,scratch,n) || locked || closing)return Storage;
        crc=update(crc,scratch,n);i+=n;
        if(!(i%131072u))delay(1);
      }
      return crc==checksum?Same:Conflict;
    }
    if(current!=End)return current;
    // Never overwrite an existing collection or an unfamiliar partition.
    for(unsigned i=0;i<Library::headerBytes;++i)if(scratch[i]!=255)return Conflict;
    if(!reserve())return Busy;
    kind=Kind::Music;
    return stage();
  }
  Code create(const Item &item,uint32_t checksum){
    if(kind!=Kind::None || !item.size)return Invalid;
    length=item.size;
    if(!strcmp(item.name,"settings.json"))kind=Kind::Settings;
    else if(!strcmp(item.name,"private.json") && privateAllowed())kind=Kind::Private;
    if(kind!=Kind::None){
      if(length>configBytes)return Invalid;
    }else{
      if(!(request.flags&files))return Denied;
      uint32_t id;bool compact;
      if(recordingName(item.name,id,compact) && length<=recordingBytes){
        auto code=newNote(id,compact,checksum);
        if(code!=Ok)release();
        return code;
      }
      if(!strcmp(item.name,"music.hwm")){
        auto code=newMusic(checksum);
        if(code!=Ok)release();
        return code;
      }
      for(slot=0;slot<Studio::storageSlots;++slot){
        char name[16];snprintf(name,sizeof(name),"slot-%02u.mw",slot);
        if(!strcmp(item.name,name))break;
      }
      if(slot>=Studio::storageSlots ||
          length>(slot==Studio::petSlot?Pet::maxBytes+Studio::Files::header:
                  Scene::maxBytes+Studio::Files::extended))return Invalid;
      kind=Kind::Record;
    }
    content=allocate(length+1);
    if(!content)return Space;
    content.get()[length]=0;
    return Ok;
  }
  bool append(const uint8_t *p,unsigned n){
    if(position>length || n>length-position)return false;
    if(content)memcpy(content.get()+position,p,n);
    else if(!file || file.write(p,n)!=n)return false;
    position+=n;return true;
  }
  Code commitMusic(File &src){
    if(!src.seek(0) || src.read(scratch,Library::headerBytes)!=Library::headerBytes ||
       !tracks.parse(scratch,Library::headerBytes,music->size) || tracks.size!=length)return Damaged;
    // The old collection, if present, was refused by newMusic. Program
    // tracks first and expose the player header only after verifying them.
    auto check=allocate(sizeof(scratch));
    if(!check)return Space;
    for(unsigned i=0;i<tracks.count;++i){
      auto segment=tracks.ranges[(i+1)%tracks.count];
      if(!src.seek(segment.begin))return Storage;
      for(uint32_t at=segment.begin;at<segment.end;at+=sizeof(scratch)){
        const size_t n=min(sizeof(scratch),size_t(segment.end-at));
        if(locked || closing || !request.id || src.read(scratch,n)!=n ||
           esp_partition_erase_range(music,at,sizeof(scratch))!=ESP_OK ||
           esp_partition_write(music,at,scratch,n)!=ESP_OK ||
           esp_partition_read(music,at,check.get(),n)!=ESP_OK || memcmp(scratch,check.get(),n))return Storage;
        delay(1);
      }
    }
    return Ok;
  }
  Code commitFile(uint32_t crc){
    file.flush();
    const bool ok=!file.getWriteError();
    file.close();
    if(!ok)return Storage;
    auto src=LittleFS.open(temporary,FILE_READ);
    if(!verify(src,crc))return Damaged;
    if(kind==Kind::Music)return commitMusic(src);
    const auto *extension=strrchr(destination,'.');
    if(extension && !strcmp(extension,".mca")){
      NoteFormat::Header h;
      if(!src.seek(0) || src.read(h.bytes,sizeof(h.bytes))!=sizeof(h.bytes) || !h.frames(length))return Damaged;
    }
    src.close();
    if(locked || closing || LittleFS.exists(destination) || !LittleFS.rename(temporary,destination))return Storage;
    staging=false;
    recordings_refresh_files();
    return Ok;
  }
  Code finish(uint32_t crc){
    if(position!=length)return Invalid;
    Code status=Ok;
    if(request.write){
      if(locked || closing || otaPending)return Locked;
      if(kind==Kind::Settings || kind==Kind::Private)
        status=configure(reinterpret_cast<const char *>(content.get()),length,kind==Kind::Private);
      else if(kind==Kind::Record)status=Studio::restoreRecord(slot,content.get(),length,privateAllowed());
      else if(staging)status=commitFile(crc);
      else status=Invalid;
    }
    release();
    return status;
  }
  Code complete(){return kind==Kind::None?Ok:Invalid;}
};

struct Worker {
  Session<Store> stream;
  Console console;
  uint8_t input[panelFrame]{},output[panelFrame]{};
  uint8_t encoded[4*((usb+2)/3)+1]{};
};
Worker *task=nullptr;
std::mutex guard;
struct Inbox {
  uint8_t data[bluetooth]{};
  uint32_t epoch=0;
  unsigned size=0;
} inbox;
// HTTP runs on a separate task. Keep filesystem access, decisions and
// session changes on the watch loop. Only one local request can be pending.
struct PanelBox {
  enum State {Idle,Queued,Running,Done} state=Idle;
  uint32_t ticket=0;
  unsigned count=0;
  uint8_t data[panelFrame]{};
  void reset(){
    ++ticket;state=Idle;wipe(data,count);count=0;
  }
};
PanelBox *box=nullptr;
std::atomic<uint32_t> panelEpoch{0};
Request review{};
bool allowed=false;
int vote=0;
std::atomic<bool> active{false};
bool allocateTask(){
  if(!task){
    void *p=ps_malloc(sizeof(Worker));
    if(!p)return false;
    task=new(p)Worker{};
  }
  return true;
}
bool available(const Request &r){
  if(locked || closing || otaPending)return false;
  if(r.panel())return Mica::radio==Radio::Portal&&r.epoch==panelEpoch.load();
  if(r.cable || !r.id)return true;
  uint8_t peer[7];
  return Phone::nodePeer(peer)==r.epoch;
}
void publish(){
  auto &stream=task->stream;
  std::lock_guard<std::mutex> hold(guard);
  active=stream.active() || stream.store.upgrade.restartAt;
  const Request next=stream.active() && (stream.pending || stream.approved)?stream.owner:Request{};
  if(!review.samePrompt(next))vote=0;
  review=next;
  allowed=stream.approved;
}
void advance(){
  auto &stream=task->stream;
  int answer;
  {
    std::lock_guard<std::mutex> hold(guard);
    answer=vote;vote=0;
  }
  const auto now=millis();
  stream.tick(now,available(stream.owner));
  if(answer && stream.active()){
    if(answer<0 && stream.approved)stream.clear();
    else stream.decide(stream.owner.id,answer>0,now);
  }
  publish();
}
void handle(const uint8_t *input,unsigned size,bool cable,uint32_t epoch){
  if(size<header || input[0]!='~')return;
  advance();
  auto &stream=task->stream;
  auto *out=task->output;
  unsigned n=0;
  if(locked || closing || otaPending || stream.store.upgrade.restartAt){
    memcpy(out,input,header);out[header]=Locked;n=prefix;
  }else if(cable || available({false,false,0,get(input+2),epoch,0})){
    n=stream.process(input,size,cable,epoch,millis(),out);
  }
  publish();
  if(n && cable){
    size_t written=0;
    if(!mbedtls_base64_encode(task->encoded,sizeof(task->encoded),&written,out,n)){
      halo_serial_binary(true);
      Serial.printf("MICA BK %s\n",reinterpret_cast<const char *>(task->encoded));
      halo_serial_binary(false);
      wipe(task->encoded,written);
    }
  }else if(n)Phone::nodeSend(out,n,epoch);
  wipe(out,n);
}
void pollPanel(){
  const uint32_t epoch=panelEpoch.load();
  if(!epoch)return;
  unsigned n;
  uint32_t ticket;
  {
    std::lock_guard<std::mutex> hold(guard);
    if(epoch!=panelEpoch || !box || box->state!=PanelBox::Queued)return;
    if(!allocateTask()){box->reset();return;}
    ticket=box->ticket;n=box->count;box->state=PanelBox::Running;
    memcpy(task->input,box->data,n);wipe(box->data,n);box->count=0;
  }
  auto &stream=task->stream;
  unsigned reply=0;
  if(epoch==panelEpoch && Mica::radio==Radio::Portal && !locked && !closing && !otaPending &&
     !stream.store.upgrade.restartAt)
    reply=stream.process(task->input,n,true,epoch,millis(),task->output);
  wipe(task->input,n);publish();
  std::lock_guard<std::mutex> hold(guard);
  if(ticket==box->ticket && epoch==panelEpoch){
    memcpy(box->data,task->output,reply);
    box->count=reply;box->state=PanelBox::Done;
  }
  wipe(task->output,reply);
}
}
void panelSession(uint32_t epoch){
  std::lock_guard<std::mutex> hold(guard);
  panelEpoch=epoch;
  if(box)box->reset();
}
unsigned panelExchange(uint8_t *frame,unsigned length){
  const uint32_t epoch=panelEpoch.load();
  if(!epoch||!frame||length<header||length>panelBlock+header||frame[0]!='~')return 0;
  uint32_t ticket;
  {
    std::lock_guard<std::mutex> hold(guard);
    if(epoch!=panelEpoch)return 0;
    if(!box){
      void *p=ps_malloc(sizeof(PanelBox));
      if(!p)return 0;
      box=new(p)PanelBox{};
    }
    if(box->state!=PanelBox::Idle)return 0;
    ticket=++box->ticket;
    memcpy(box->data,frame,length);box->count=length;box->state=PanelBox::Queued;
  }
  const auto start=millis();
  for(;;){
    delay(2);
    std::lock_guard<std::mutex> hold(guard);
    if(epoch!=panelEpoch || box->ticket!=ticket)return 0;
    if(box->state==PanelBox::Done){
      const unsigned n=box->count;
      memcpy(frame,box->data,n);box->reset();
      return n;
    }
    if(locked||closing||millis()-start>=35000){box->reset();return 0;}
  }
}
bool busy(){return active;}
bool announcement(char *text,size_t cap){
  uint8_t bytes[9];
  Upgrade::version(bytes);
  const int count=snprintf(text,cap,"S3%lu.%lu",(unsigned long)get(bytes),(unsigned long)get(bytes+4));
  return count>0 && size_t(count)<cap;
}
bool prompt(Request &request,bool &approved){
  std::lock_guard<std::mutex> hold(guard);
  request=review;approved=allowed;return review.id!=0;
}
void decide(const Request &shown,bool accept){
  std::lock_guard<std::mutex> hold(guard);
  if(shown.id && review.samePrompt(shown) && !allowed && !vote)vote=accept?1:-1;
}
void cancel(const Request &shown){
  std::lock_guard<std::mutex> hold(guard);
  if(shown.id && review.samePrompt(shown))vote=-1;
}
bool submit(const void *p,size_t n,uint32_t epoch){
  if(!p || n<header || n>bluetooth || !epoch)return false;
  std::lock_guard<std::mutex> hold(guard);
  if(inbox.size)return false;
  memcpy(inbox.data,p,n);inbox.size=n;inbox.epoch=epoch;
  return true;
}
void poll(){
  if(task){
    const uint32_t restart=task->stream.store.upgrade.restartAt;
    if(restart && due(millis(),restart))ESP.restart();
    task->console.expire(millis());
    if(task->stream.owner.id)advance();
  }
  pollPanel();
  unsigned n;
  uint32_t epoch;
  {
    std::lock_guard<std::mutex> hold(guard);
    n=inbox.size;epoch=inbox.epoch;
    if(!n)return;
    if(allocateTask())memcpy(task->input,inbox.data,n);
    wipe(inbox.data,n);inbox.size=0;
  }
  if(!task)return;
  handle(task->input,n,false,epoch);wipe(task->input,n);
}
void console(const char *arg){
  if(!allocateTask()){Serial.println("MICA ERR memory");return;}
  auto &rx=task->console;
  uint8_t part[36]{};
  size_t decoded=0;
  const auto len=strlen(arg);
  const bool ok=len>=7 && len<=51 && arg[0]>='0' && arg[0]<='9' && arg[1]>='0' && arg[1]<='9' &&
    (arg[2]=='+' || arg[2]=='=') &&
    !mbedtls_base64_decode(part,sizeof(part),&decoded,reinterpret_cast<const uint8_t *>(arg+3),len-3) &&
    rx.append((arg[0]-'0')*10+arg[1]-'0',arg[2]=='=',part,decoded,millis());
  wipe(part,sizeof(part));
  if(!ok){rx.reset();Serial.println("MICA ERR backup");return;}
  if(arg[2]=='='){handle(rx.bytes,rx.used,true,0);rx.reset();}
}
} // namespace Mica::Portable
#endif
