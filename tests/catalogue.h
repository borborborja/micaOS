// Shared repository, Pocket and watch validation without a network or flash.
namespace RepositoryTests {
namespace N=Mica::Catalogue;
using Phase=N::Phase;
static string readFile(const string &path){
  std::ifstream input(path,std::ios::binary);
  assert(input);
  return string(std::istreambuf_iterator<char>(input),{});
}
static void run(){
  const auto saved=Mica::prefs;
  const auto initial=Fixture::bytes();
  N::Index repo{};
  const auto bundled=readFile("catalogue/index.micarepo");
  const auto parse=[&](string text){return N::parse(text.data(),text.size(),repo);};
  assert(N::address(N::builtin.url));
  char url[N::maxUrl+1],file[N::maxUrl+80];
  assert(N::complete("Example.org/Team/Repo",url) && !strcmp(url,"https://example.org/Team/Repo/index.micarepo"));
  assert(N::complete("https://example.org:8443/path/index.micarepo",url));
  for(auto bad:{"","http://host/t","https://example.net:0/x.micarepo","https://@example.net",
       "repo.org/../a","repo.org/./","//repo.org","https://bad-.name/a","https://host?q",
       "https://x/%00", "example.org/path#x","ex ample.org", "https://host:65536"}){
    assert(!N::complete(bad,url) && !N::address(bad));
  }
  assert(!N::complete(string(N::maxUrl,'x').c_str(),url));
  assert(parse(bundled) && repo.count==26 && !strcmp(repo.name,"micaOS"));
  const string first=bundled.substr(0,bundled.find('\n',bundled.find('\n')+1)+1);
  assert(parse(first) && parse(first.substr(0,first.size()-1)));
  string dos;
  for(char c:first){if(c=='\n')dos+='\r';dos+=c;}
  assert(parse(dos) && !parse(first+first.substr(first.find('\n')+1)) &&
         !parse(first+"\n") && !parse(first+string(1,'\0')) && !parse("MICA-REPO|1|Test\n"));
  for(auto invalid:std::vector<std::pair<string,string>>{
      {"REPO|1","REPO|0"},{"|micaOS","| "},{"face|","elf|"},{"aire_litoral","../x"},
      {"|1|11694|","|65536|11694|"},{"|11694|","|12289|"},{"|11694|","|0|"},
      {"|791c1826|","|g91c1826|"},{"cb6c1","1234"},{"|2|Aire","|5|Aire"},
      {"Aire · Litoral","Hello\nworld"},{"Aire · Litoral",string(23,'X')},{"Mar turquesa","bad|field"}}){
    auto broken=first;
    const auto where=broken.find(invalid.first);
    assert(where!=string::npos);
    broken.replace(where,invalid.first.size(),invalid.second);
    assert(!parse(broken));
  }
  assert(!parse(string(N::maxIndex+1,'A')));
  string many="MICA-REPO|1|Extra\n";
  for(unsigned i=0;i<65;i++){
    many+="app|a"+std::to_string(i)+"|1|123|adbeefe1|"+string(64,'0')+"|1|Test||-|-\n";
    assert(parse(many)==(i<64));
  }
  assert(parse(bundled));
  N::Sources sources{};
  assert(!strcmp(sources.change(N::builtin,false),"!repoexists"));
  assert(!strcmp(sources.change(N::builtin,true),"!stale"));
  N::Source external{};
  const string address="R1|Esferes|https://example.org/index.micarepo";
  assert(N::source(reinterpret_cast<const uint8_t *>(address.data()),address.size(),external));
  for(unsigned i=0;i<=N::maxSources;++i){
    external.url[8]=char('a'+i);
    auto error=sources.change(external,false);
    if(i<N::maxSources)assert(!error);
    else assert(error && !strcmp(error,"!repofull"));
  }
  const auto one=sources.saved[1];
  assert(!sources.change(one,true) && sources.find(one.url)==-1 && sources.count==3);
  assert(!sources.change(external,false) && sources.count==4);

  linkType=Link::Panel;
  assert(!send(announce(address,'R')));
  linkType=Link::Phone;
  transfer(address,'R',true);assert(next()=="!format");
  transfer("R1|Prova|http://example.org/index.micarepo",'R');assert(next()=="!format");
  transfer(address,'R');auto offer=request();
  assert(offer.kind==Kind::Repository && !strcmp(offer.host,"example.org"));
  assert(decide(offer.token,false) && next()=="!declined" && N::sourceCount()==1);
  transfer(address,'R');approve();assert(N::sourceCount()==2);
  transfer(address,'R');assert(next()=="!repoexists");
  assert(N::readSource(1,external) && !strcmp(external.name,"Esferes"));
  N::removeSource(external);assert(N::sourceCount()==1);
  N::cancel();
  linkType=Link::Catalogue;
  assert(!send(announce(readApp("aigua"))) && !send("@?deadbeef"));
  unsigned hits[3]{};
  for(unsigned i=0;i<repo.count;i++){
    auto item=repo.items[i];
    hits[unsigned(item.kind)]++;
    assert(N::resource(N::builtin.url,item,file));
    const auto filename=string("data/")+item.digest+".bin";
    assert(string(file)==string(N::builtin.url).substr(0,string(N::builtin.url).rfind('/')+1)+filename);
    auto body=readFile("catalogue/"+filename);
    auto raw=reinterpret_cast<const uint8_t *>(body.data());
    assert(body.size()==item.bytes && checksum(raw,body.size())==item.crc);
    assert(!submit(item,raw,body.size()-1,0xdeadbeef));
    auto mismatch=item;
    mismatch.title[0]='?';
    assert(submit(mismatch,raw,body.size(),0xdeadbeef) && next()=="!format" && Fixture::bytes()==initial);
    body.back()^=1;
    assert(submit(item,raw,body.size(),0xdeadbeef) && next()=="!crc" && Fixture::bytes()==initial);
    body.back()^=1;
    assert(submit(item,raw,body.size(),0xdeadbeef));approve("!declined",false);
    assert(Fixture::bytes()==initial);
    assert(submit(item,raw,body.size(),0xdeadbeef));
    assert(!submit(item,raw,body.size(),0xdeadbeef));
    auto ticket=request();
    assert(ticket.local && ticket.crc==item.crc && ticket.bytes==item.bytes && !strcmp(ticket.title,item.title));
    assert(decide(ticket.token,true) && next()=="+");
    Fixture::reboot();
    auto state=all();
    const auto slot=ticket.slot;
    assert(slot<storageSlots && slot!=menuSlot);
    if(isFace(slot)){
      assert(state.faces[slot-firstFace].crc==item.crc && Mica::prefs.face==4+slot-firstFace);
      Mica::prefs.face=0;
      N::manage(slot,item.crc,true);poll();N::poll();
      assert(pending(ticket) && ticket.local && ticket.kind==Kind::Select);
      hostms+=500;assert(decide(ticket.token,true));
      poll();N::poll();assert(N::view().phase==Phase::Done && Mica::prefs.face==4+slot-firstFace);
    }else if(slot==petSlot)assert(state.pet.crc==item.crc && !strcmp(Mica::prefs.name,item.title));
    else assert(state.apps[slot].crc==item.crc);
    const auto used=Fixture::bytes();
    assert(used>initial);
    N::manage(slot,item.crc^1,false);poll();N::poll();
    assert(N::view().phase==Phase::Changed && Fixture::bytes()==used);
    N::manage(slot,item.crc,false);poll();N::poll();
    assert(pending(ticket) && ticket.local && ticket.kind==(slot==petSlot?Kind::Restore:Kind::Remove));
    hostms+=500;assert(decide(ticket.token,false));poll();N::poll();
    assert(N::view().phase==Phase::Cancelled && Fixture::bytes()==used);
    N::manage(slot,item.crc,false);poll();N::poll();N::cancel();poll();
    assert(!pending(ticket) && Fixture::bytes()==used);
    N::manage(slot,item.crc,false);poll();N::poll();assert(pending(ticket));
    hostms+=500;assert(decide(ticket.token,true));poll();N::poll();
    assert(N::view().phase==Phase::Done);
    Fixture::reboot();assert(Fixture::bytes()==initial);
    if(isFace(slot))assert(Mica::prefs.face<4);
    if(slot==petSlot)assert(!all().pet.bytes && !strcmp(Mica::prefs.name,"Mica"));
    N::cancel();
  }
  assert(hits[0]==9 && hits[1]==3 && hits[2]==14);
  linkType=Link::Phone;Mica::prefs=saved;
  puts("Repositories: Pocket consent, HTTPS addresses, 26 packages, stale removals, activation, refusal, reboot and uninstall OK");
}
} // namespace RepositoryTests
