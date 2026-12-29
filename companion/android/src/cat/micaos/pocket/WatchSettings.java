package cat.micaos.pocket;

/** Versioned report from the watch. Missing on RC15 and earlier. */
final class WatchSettings {
  final boolean permanent,locked,ambient,quiet,economy;
  final int idle,dark,gestures,brightness,volume;
  final boolean hasSleep,sensor,raise,hasCover,cover;
  final int delay;
  static final String[] IDLE={"10 s","15 s","30 s","1 min","2 min"};
  static final String[] DARK={"Mai","1 min","5 min","15 min","1 h"};
  static final String[] GESTURES={"Dreceres i apps","Dreceres i notificacions","Notificacions i apps"};
  static final String[] DELAYS={"Immediat","5 min","10 min","15 min","20 min","30 min"};
  private WatchSettings(String s,String sleep,String coverReport){
    hasCover="S40".equals(coverReport)||"S41".equals(coverReport);
    cover="S41".equals(coverReport);
    hasSleep=sleep!=null && sleep.matches("S2[01]{2}[0-5-]");
    raise=hasSleep && sleep.charAt(2)=='1';
    sensor=hasSleep && sleep.charAt(3)=='1';
    delay=hasSleep && sleep.charAt(4)!='-'?sleep.charAt(4)-'0':-1;
    permanent=s.charAt(2)=='1';locked=s.charAt(3)=='1';ambient=s.charAt(4)=='1';
    idle=s.charAt(5)-48;dark=s.charAt(6)-48;quiet=s.charAt(7)=='1';economy=s.charAt(8)=='1';
    gestures=s.charAt(9)-48;brightness=s.charAt(10)-48;volume=Integer.parseInt(s.substring(11));
  }
  static WatchSettings parse(String s){
    return parse(s,null);
  }
  static WatchSettings parse(String s,String sleep){
    return parse(s,sleep,null);
  }
  static WatchSettings parse(String s,String sleep,String coverReport){
    if(!s.matches("S1[01]{3}[0-4]{2}[01]{2}[0-2][0-8](0[0-9]{2}|100)"))return null;
    return new WatchSettings(s,sleep,coverReport);
  }
  boolean matches(String packet){
    if(packet==null||packet.length()<3)return false;
    int n=Integer.parseInt(packet.substring(2));
    switch(packet.charAt(1)){
      case 'a':return (ambient?1:0)==n;
      case 'r':return hasSleep && sensor && (raise?1:0)==n;
      case 'c':return hasCover && (cover?1:0)==n;
      case 'q':return (quiet?1:0)==n;
      case 'e':return (economy?1:0)==n;
      case 'i':return idle==n;
      case 'd':return dark==n;
      case 'g':return gestures==n;
      case 'b':return brightness==n;
      case 'v':return volume==n;
      default:return false;
    }
  }
  String standby(){return economy?"Apagada · Estalvi de bateria":ambient?"Rellotge atenuat":"Pantalla apagada";}
  String lockLabel(){
    return !hasSleep?"PIN o patró al rellotge":delay<0?"Sense PIN ni patró":
        delay==0?"Bloqueig immediat":"Bloqueig al cap de "+DELAYS[delay];
  }
}
