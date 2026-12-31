package cat.micaos.pocket;

// Decoder for HaloWatch/src/diagnosis.h v1. Strings are local constants,
// never supplied by the device. Unknown values stay numeric.
final class WatchDiagnostics {
  static String pick(int n,String... labels){return n>=0&&n<labels.length?labels[n]:"#"+n;}
  static String yes(boolean flag){return flag?"sí":"no";}
  static String bits(int n,String... labels){
    StringBuilder s=new StringBuilder();
    for(int i=0;i<labels.length;i++){
      if(i!=0)s.append(", ");
      s.append(labels[i]).append('=').append(yes((n&(1<<i))!=0));
    }
    return s.toString();
  }
  static String route(int v){return pick(v,"cap","Pocket · Bluetooth","Mica Pont · Wi-Fi","Node OpenClaw · Wi-Fi");}
  static String action(int v){return pick(v,"assistent","gravadora","avui","rellotges","veu","temps","música","òrbita",
    "telèfon","panell","ajustos","menú","esfera","silenci","estalvi","cap","app");}
  static String node(int v){return pick(v,"buit","revisió","pausa","espera","connectant","pendent d’aprovació","en línia",
    "sense xat","sense xarxa","hora","certificat","accés denegat","memòria","interromput","caducat","error");}
  static String voice(int v){return pick(v,"inactiva","gravant","dictant","pensant","sintetitzant","reproduint",
    "error de micròfon","sense veu","sense transcripció","resposta de text","interrompuda",
    "cal el mòbil","nota sense resposta","error de Realtime","enviant àudio","preparant el micròfon");}
  static String bridge(int v){return pick(v,"configuració","inactiu","connectant a Wi-Fi","TLS","enllaç","escoltant",
    "pensant","parlant","acabant","error Wi-Fi","error TLS","vinculació","autenticació","ocupat","error de passarel·la",
    "error Talk","error d’àudio","error d’hora","límit de peticions","sense transcripció","temps esgotat");}
  static String describe(int id,int v){
    switch(id){
      case 1:return v==1?"Registre reprès en arrencar":"Registre activat";
      case 2:return "Motiu de reinici ESP · "+v;
      case 3:return "★ MARCA DE L’ERROR";
      case 4:return "Ràdio · "+pick(v,"apagada","sincronització","portal","veu","mòbil","proximitat","inici","cerca","prova","còpia","actualització","catàleg");
      case 5:return "Sincronització · "+pick(v,"esperant","connectant","hora","previsió","llesta","error Wi-Fi","sense hora","error del temps");
      case 6:return "Bloquejada="+yes(v!=0);
      case 7:return "Wi-Fi connectada="+yes(v!=0);
      case 8:return bits(v,"error d’emmagatzematge","OTA pendent","error desant el diagnòstic");
      case 9:return "Pantalla · "+pick(v,"activa","atenuant","ambient","apagada","gravació");
      case 10:return "Bluetooth · "+pick(v,"apagat","arrencant","anunciant","connectat","ocupat","error");
      case 11:return "Connexió BLE · estat "+v;
      case 12:return "Seguretat BLE · "+(v==-1?"sense autenticar":v==-2?"un altre mòbil":"estat "+v);
      case 13:return "Notificacions GATT="+yes(v!=0);
      case 14:return "Desconnexió BLE · motiu "+v;
      case 15:return "Petició de PIN Bluetooth";
      case 16:return "Temps esgotat verificant l’enllaç";
      case 17:return "Vinculació desada · autorització="+yes(v!=0);
      case 18:return "Error iniciant la seguretat BLE · "+v;
      case 19:return "Permís · "+v;
      case 20:return "Assistent obert";
      case 21:return "Pulsació de veu";
      case 22:return "Ruta de veu · "+route(v);
      case 23:return "Veu bloquejada · "+pick(v,"desconegut","gravadora ocupada","cal confirmar Wi-Fi","ajustos oberts","lectura d’una resposta",
        "pendent d’aprovació","node ocupat","transferència en curs","MTU insuficient","sense tasca de veu","gest BOOT caducat",
        "node sense xat","cap connexió d’assistent preparada","pulsació acabada abans d’iniciar la captura");
      case 24:return "Pulsació acabada · "+v+" ms";
      case 25:return v==1?"Captura iniciada":"No s’ha iniciat la captura";
      case 26:return "Error de captura · "+pick(v,"desconegut","cancel·lada","altaveu ocupat","sense memòria per reproduir",
        "no es pot iniciar el micròfon","no es pot enviar l’inici BLE","lectura del micròfon","enviament BLE",
        "inicialització d’àudio","micròfon ocupat","gravadora reservada","dispositiu I²C","registres ES7210","inici I²S","sense memòria per gravar","bloqueig intern","micròfon sense senyal");
      case 27:return "Mostres per canal · "+v;
      case 28:case 29:case 30:return "Pic "+pick(id-28,"esquerre","dret","mono")+" · "+v+"/32768";
      case 31:return "Paquets de veu enviats · "+v;
      case 32:case 33:return (id==32?"Fi d’enviament":"Fi de resposta")+" · "+
        pick(v,"desconegut",id==32?"final enviat":"rebuda","desconnexió","bloqueig","cancel·lació",
          id==32?"final anticipat":"nova pulsació","error","temps esgotat");
      case 34:return "Node OpenClaw · "+node(v);
      case 35:return "Veu del node · "+voice(v);
      case 36:return "Ruta del node · "+pick(v,"sense connexió","Pocket","Wi-Fi");
      case 37:return "Torn de veu tramès al node="+yes(v!=0);
      case 38:return "Mica Pont · "+bridge(v);
      case 39:return "Gravadora · "+pick(v,"carregant","lliure","arrencant","gravant","desant","reproduint","esborrant","exportant","no disponible","inicialitzant");
      case 40:return "Hora vàlida="+yes(v!=0);
      case 41:return "Catàleg · "+pick(v,"inactiu","consultant","preparat","descarregant","a punt","revisió","fet","afegint","traient","desant","cancel·lat",
        "ocupat","Wi-Fi","hora","inaccessible","invàlid","canviat","emmagatzematge","espai","ple","duplicat","antic","actiu","demo");
      case 42:return bits(v,"taller","còpia de veu","Wi-Fi pendent","canvi de xarxa");
      case 43:return "Ajustos · "+v;
      case 44:return "Bateria · "+(v>100?"desconeguda":v+" %");
      case 45:return "Resposta="+((v&1)!=0?"només text":"veu i text")+", Mica Pont per Wi-Fi="+((v&2)!=0?"prem per parlar":"continu");
      case 46:return "Prioritat · "+pick(v,"manual","Bluetooth","Wi-Fi");
      case 47:return "Lectures buides · "+v;
      case 48:return "Gest · "+pick(v,"cap","toc BOOT","BOOT mantingut","silenci o interrupció del pont","micròfon de l’inici");
      case 49:return bits(v,"assistent visible","Wi-Fi forçada","premut","prem per parlar")+", ruta="+route(v>>4);
      case 50:return bits(v,"xat del node","node actiu","node per Pocket","pont vinculat","Bluetooth permanent");
      case 51:return "Toc a Assistent · "+pick(v,"mascota","gest ja capturat","ajustos","resposta","aprovació","diàleg Wi-Fi","fora de la mascota");
      case 52:return "Protecció de pantalla="+yes(v!=0);
      case 53:return "Mostres mono amb amplitud ≥128 · "+v+" ‰";
      case 54:return "Reproducció al rellotge · "+pick(v,"sol·licitada","volum a zero","no es pot obrir la nota",
        "falta memòria","Opus","estèreo","no es pot saltar","error de descodificació","error d’altaveu",
        "aturada","temps de sortida exhaurit","senyal gairebé nul","completada","àudio en ús","sortida no disponible");
      case 55:return "Pic de la nota · "+v+"/32768";
      case 56:return "Mostres acceptades per I2S · "+v;
      case 57:return "Pantalla coberta · "+pick(v,"cap","palmell","dos dits");
      case 58:return "Sortida d’àudio · "+pick(v,"correcta","amplificador","volum del còdec","error I2S","escriptura parcial","sense confirmació");
      case 59:return "Veu pendent a Pocket · "+pick(v,"desconegut","preparada","revisa OpenClaw","aprova el xat al VPS",
        "configura el dictat","autoritza la veu del rellotge","permet el micròfon del mòbil","recupera el xat a Pocket","obre Mica Pocket");
      case 60:return "Inici d’àudio · "+pick(v,"correcte","ES8311 absent","GPIO de l’amplificador","reserva I2S","bus I2S","registres ES8311","tasca d’àudio","bloqueig intern");
      case 61:return "Memòria interna abans d’iniciar l’àudio · "+v+" B";
      case 62:return "Bloc intern més gran per a l’àudio · "+v+" B";
      case 63:return "Resposta només de text · "+pick(v,"desconegut","altaveu ocupat","sense memòria per reproduir","sortida no disponible");
      case 64:return "Entrada de veu · "+pick(v,"desconeguda","amb sortida","només micròfon");
      case 65:return "Error del controlador de micròfon I2S · "+v;
      case 66:return "Interrupcions de captura · "+v;
      case 67:return "Veu del node · "+pick(v,"configuració anterior","nota de veu","dictat Talk","dictat local Android","Realtime");
      default:return "Esdeveniment desconegut #"+id;
    }
  }
  static String config(byte[] b,long at){
    int[] s=new int[b.length];
    for(int i=0;i<s.length;++i)s[i]=b[i]&255;
    StringBuilder out=new StringBuilder("micaOS").append(s[0]>0?" · USB beta "+s[0]:"").append(" · ").append(pick(s[1],"en","es","ca","it"))
      .append(" · comptador d’activitat de 32 bits ").append(at).append(" ms\n");
    int[][] fields={{4,2},{5,3},{40,33},{7,5},{46,6},{10,7},{6,4},{52,30},{9,19},{44,17},{45,9},{49,25},{50,26},{39,13},{34,11},{35,12},{38,16},{41,31},{42,32},{8,18}};
    for(int[] f:fields)out.append(describe(f[0],s[f[1]])).append('\n');
    return out.append("BLE · ").append(bits(s[8],"permanent","reprenent","error en desar","flux de veu","transferint","responent","parlant","escoltant"))
      .append("\nNode · ").append(bits(s[14],"vinculat","actiu","per Pocket","xat","pensant","resposta"))
      .append("\nPont · ").append(bits(s[15],"vinculat","actiu","silenciat","prem per parlar"))
      .append("\nAlimentació=").append(pick(s[20]>>5,"sense dades","lectura pendent","bateria","carregant","càrrega completa","USB sense carregar","USB sense bateria"))
      .append("\nVolum=").append(s[10]).append(" % · ").append(bits(s[20]&31,"no molestis","estalvi","ambient","gest de canell","tapa per apagar"))
      .append("\nRepòs configurat=").append(pick(s[21],"10","15","30","60","120")).append(" s, bloqueig=").append(s[22])
      .append(" min, brillantor=").append(s[23]).append(", esfera=").append(s[29])
      .append("\nBOOT · doble=").append(action(s[27])).append(", triple=").append(action(s[28])).append(", mantingut=").append(action(s[24]))
      .append("\nMemòria lliure=").append(s[34]+256*s[35]).append(" KiB, mínim=").append(s[36]+256*s[37])
      .append(" KiB, PSRAM lliure=").append(s[38]+256*s[39]).append(" KiB\n").toString();
  }
}
