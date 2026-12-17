#include "ble/watch.h"
#include "../HaloWatch/src/backup.cpp"
#include <iostream>

namespace B=VoiceBackup;
namespace Mock=VoiceBackup::Platform;
const std::string key="ab0123456789ab0123456789ab012345";
static void configure(std::string body,bool accept=true){
  using namespace Studio;
  char header[64];
  snprintf(header,sizeof(header),"@+76543210Y%04x%08x",unsigned(body.size()),checksum(body.data(),body.size()));
  assert(body.size()<=158 && !command(header) && !command("@:765432100000"+body) && !command("@=76543210"));
  Ticket t;
  poll();Phone::poll();
  assert(value(writes.back())=="@76543210?" && pending(t) && t.kind==Kind::Backup && t.crc==0x76543210);
  hostms+=500;assert(decide(t.token,accept));
  auto pos=writes.size();poll();Phone::poll();
  assert(value(writes.at(pos))==(accept?"@76543210+":"@76543210!declined"));
  assert(!command("@Q76543210"));poll();Phone::poll();
  const auto status=value(writes.back());
  assert(status.find("@76543210Q|1|")==0 && status.find("secret")==std::string::npos && status.find(key)==std::string::npos);
  Phone::poll();assert(value(writes.back())=="@76543210=");
  writes.clear();
}
static void link(){
  Phone::enable(true);Phone::poll();
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);event(BLE_GAP_EVENT_ENC_CHANGE);
  Phone::poll();assert(!Phone::backupReady() && command("^L"));
  assert(!command("^H") && Phone::backupReady());writes.clear();
}
static std::string start(){
  hostms+=6100;
  B::poll();
  assert(B::busyPhone() && !scheduled);
  const auto s=value(writes.back());
  assert(s.size()==34 && s.substr(0,2)=="^?");
  return s.substr(2);
}
static std::string approve(const std::string &nonce){
  B::Digest proof;
  assert(B::challenge(key.c_str(),nonce.c_str(),proof));
  char hex[65];proof.print(hex);
  assert(!command("^+"+nonce+","+hex));
  B::poll();assert(scheduled && B::busyPhone());
  runJob();B::poll();
  const auto end=value(writes.back());
  assert(end.substr(0,34)=="^F"+nonce);
  return end.substr(end.size()-64);
}
static void rebootFixture(unsigned last){
  assert(!B::running());
  free(B::q);B::q=nullptr;B::ready=false;
  assert(B::mount()==last);
  B::poll();
}
static void server(){
  hostms+=6100;B::poll();
  if(!Mica::wifiPending){
    assert(value(writes.back())=="^W");hostms+=250;B::poll();
  }
  assert(B::running() && Mica::wifiPending);
  Phone::poll();B::poll();
  assert(scheduled && Mica::radio==Mica::Radio::Backup);
  runJob();B::poll();
  assert(!B::running() && !Mica::wifiPending && Mica::radio==Mica::Radio::Off);
}
static void rules(){
  B::Policy before,next;
  auto apply=[&](std::string body,bool phone=true){
    char host[81]{};bool include;
    return B::decode(reinterpret_cast<const uint8_t *>(body.data()),body.size(),before,phone,42,next,host,include);
  };
  assert(!apply("MAB10000000010\n"+key+"\n\n\n")&&next.floor==42);
  assert(apply("MAB10000000010\n"+key+"\n\n\n",false));
  assert(apply("MAB10000000100\n\n\n\n"));
  assert(apply("MAB10000000001\n\n\n\n"));
  assert(apply("MAB10000000010\n-\n\n\n"));
  const std::string prefix="MAB10000000023\n\n",suffix="\nlogin\nsecret";
  assert(!apply(prefix+"https://example.org:8443/f/My%20Music/"+suffix,false));
  assert(next.floor==0 && next.flags==B::reclaim);
  for(auto invalid:{"http://example.org/","https://u:pass@example.org/","https://example.org/a?x/",
      "https://example.org/a#/","https://example.org/../","https://ex.org/%2E%2e/",
      "https://ex.org/%2f/","https://ex.org/%00/","https://ex.org/%2/","https://a.com/%25/",
      "https://ex.org/a//b/","https://ex.org","https://invalid:70001/","https://ex.org./"}){
    assert(apply(prefix+invalid+suffix));
  }
  assert(apply(prefix+"https://example.org/\na:b\nsecret"));
  assert(apply(prefix+"https://example.org/\na\nsecret\ntrailing"));
  B::Ledger book;
  B::Digest d,other;other.data[31]=7;
  before.targets=3;before.flags=B::reclaim;before.revision=book.revision=12;
  for(unsigned i=1;i<=B::limit;++i){
    assert(book.confirm(before,i,B::dav,d)&&!book.mayRemove(before,i,d));
    assert(book.confirm(before,i,B::android,d)&&book.mayRemove(before,i,d));
    assert(!book.mayRemove(before,i,other));
  }
  assert(!book.confirm(before,100,B::dav,d) && book.validFor(before));
  book.prune([](uint32_t id){return id!=1;});
  assert(book.confirm(before,100,B::dav,d) && book.validFor(before));
  assert(book.confirm(before,100,B::android,other)&&book.saved(100)==1);
  assert(!book.mayRemove(before,100,other));
  ++before.generation;
  assert(!book.validFor(before)&&!book.mayRemove(before,2,d));
  B::Backoff b;b.fail(UINT32_MAX-4000);
  assert(!b.ready(23000) && b.ready(27000));b.reset();assert(b.ready(27000));
}
int main(){
  rules();
  printf("Voice backup storage · %zu-byte policy, %zu-byte ledger, %zu-byte queue in PSRAM\n",
         sizeof(B::Policy),sizeof(B::Ledger),sizeof(B::Queue));
  std::ifstream ogg("build/test.ogg",std::ios::binary);
  recordingData.assign(std::istreambuf_iterator<char>(ogg),std::istreambuf_iterator<char>());
  assert(!recordingData.empty());
  assert(!B::mount());
  assert(Studio::begin());Studio::poll();link();
  hostms+=8000;B::poll();assert(!B::running());
  const std::string first="MAB10000000015\n"+key+"\n\n\n";
  configure(first,false);assert(!B::view().targets && !Mock::policyWritten);
  configure(first);
  hostms+=6000;B::poll();assert(!B::view().pending[0] && !B::running());
  fixtureId=43;Mock::chargingFixture=false;hostms+=1400;B::poll();
  assert(B::view().pending[0]==1 && !B::running());
  Mock::chargingFixture=true;
  Mica::locked=true;B::poll();assert(!B::running() && command("^L") && command("^H"));Mica::locked=false;
  auto nonce=start();
  assert(command("^+"+nonce+"00") && !command("^+"+nonce+","+std::string(64,'4')));
  B::poll();assert(fixturePresent && !B::running() && !scheduled && !Phone::snapshot().access);
  B::action(B::Retry);nonce=start();
  const auto hash=approve(nonce);
  assert(command("^="+std::string(32,'b')+","+hash));
  assert(!command("^="+nonce+","+std::string(64,'0')));
  B::poll();assert(fixturePresent && !Mock::ledgerWritten);
  B::action(B::Retry);nonce=start();assert(hash==approve(nonce));
  event(BLE_GAP_EVENT_DISCONNECT);B::poll();
  assert(fixturePresent && !B::running() && command("^="+nonce+","+hash));
  link();
  B::action(B::Retry);nonce=start();assert(hash==approve(nonce));
  Mock::rejectWrite=true;assert(!command("^="+nonce+","+hash));
  B::poll();assert(fixturePresent && !Mock::ledgerWritten && !B::running());
  Mock::rejectWrite=false;
  B::action(B::Retry);nonce=start();assert(hash==approve(nonce));
  assert(!command("^="+nonce+","+hash));B::poll();
  assert(!fixturePresent && Mock::ledgerWritten && !B::running());
  rebootFixture(43);assert(!B::view().pending[0]);
  fixtureId=44;fixturePresent=true;
  configure("MAB10000000133\n-\nhttps://cloud.example/Mica/\nuser\nsecret");
  nonce=start();assert(hash==approve(nonce));
  assert(!command("^="+nonce+","+hash));B::poll();
  assert(fixturePresent && Mock::records.saved(44)==B::android);
  rebootFixture(44);
  assert(!B::view().pending[0] && B::view().pending[1]);
  Mock::simulated=B::Issue::Login;
  server();assert(fixturePresent && B::view().issues[1]==B::Issue::Login);
  B::action(B::Pause);B::poll();assert(B::view().paused);
  rebootFixture(44);assert(B::view().paused);
  B::action(B::Resume);B::poll();
  Mock::simulated=B::Issue::Ok;
  server();assert(!fixturePresent && Mock::records.saved(44)==B::all);
  // A rollback changed the content behind the same ID. A stale receipt
  // must not delete that recording even after a crash between save and unlink.
  fixturePresent=true;recordingData.back()^=1;rebootFixture(44);hostms+=6000;B::poll();
  assert(scheduled);runJob();B::poll();
  assert(fixturePresent && B::view().pending[0] && B::view().pending[1]);
  B::action(B::Disable);B::poll();
  assert(!B::view().targets && !Mock::kept.key[0] && !Mock::kept.password[0] && fixturePresent);
  link();
  configure("MAB1000000031a\n"+key+"\n\n\n");
  Mica::locked=true;rebootFixture(0);hostms+=6200;B::poll();
  assert(!B::running() && !B::background() && command("^L"));
  Mica::locked=false;B::poll();assert(B::running() && B::background());
  Mica::locked=true;
  const auto lockedNonce=value(writes.back()).substr(2);
  assert(command("L") && command("G44") && command("@Q00000001"));
  const auto lockedHash=approve(lockedNonce);
  assert(!command("^="+lockedNonce+","+lockedHash));B::poll();
  assert(Mock::records.saved(44)==B::android && fixturePresent && !B::view().pending[0]);
  event(BLE_GAP_EVENT_DISCONNECT);B::poll();
  event(BLE_GAP_EVENT_CONNECT);event(BLE_GAP_EVENT_SUBSCRIBE);event(BLE_GAP_EVENT_ENC_CHANGE);
  assert(!Phone::backupReady() && command("T1700123456") && command("^H") && !command("^L"));
  assert(Phone::backupReady() && command("L") && command("G44") && command("@Q00000001"));
  Mica::locked=false;
  Phone::eraseBonds();B::poll();assert(!B::view().targets && !B::background());
  Phone::poll();link();
  fixtureOlder=43;
  configure("MAB10000000513\n"+key+"\n\n\n");
  nonce=start();assert(B::view().clip==43 && B::view().pending[0]==2);
  assert(!command("^!"+nonce));B::poll();
  hostms+=32000;nonce=start();assert(B::view().clip==44);
  auto later=approve(nonce);
  fixtureDeleteFails=true;
  assert(!command("^="+nonce+","+later));B::poll();
  assert(fixturePresent && fixtureOlder && B::view().pending[0]==1);
  assert(B::view().issues[0]==B::Issue::Storage && !B::q->removeRetry.ready(hostms));
  hostms+=2000;B::poll();assert(B::busyPhone() && B::view().clip==43);
  nonce=value(writes.back()).substr(2);auto earlier=approve(nonce);
  assert(!command("^="+nonce+","+earlier));B::poll();
  assert(B::view().pending[0]==0 && B::view().issues[0]==B::Issue::Storage);
  hostms+=8000;B::poll();assert(!scheduled && !B::running());
  fixtureDeleteFails=false;
  B::action(B::Retry);B::poll();assert(scheduled);runJob();B::poll();
  hostms+=2000;B::poll();assert(scheduled);runJob();B::poll();
  assert(!fixtureOlder && !fixturePresent && B::view().issues[0]==B::Issue::Ok);
  puts("Backups · private approval, power, bad HMAC, stale ACK, SHA, disconnect, flash failure, two destinations, reboot, pause, lock, ID reuse, queue rotation and failed deletion OK");
}
