package cat.micaos.pocket;

import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.Locale;
import org.json.JSONObject;

/** A short-lived, local projection of OpenClaw tool events. Never copy the
 * arguments, results, reasoning, paths or arbitrary display text to the UI. */
final class AgentActivity {
  // Keep the wire codes in sync with Node::Task.
  enum Task {
    WAIT("Esperant la resposta","Waiting for a reply","Esperando respuesta","Attendo risposta"),
    TOOL("Utilitzant una eina","Using a tool","Usando una herramienta","Uso uno strumento"),
    SEARCH("Cercant al web","Searching the web","Buscando en la web","Cerco sul web"),
    BROWSE("Consultant una pàgina","Reading a page","Consultando una página","Leggo una pagina"),
    READ("Llegint un fitxer","Reading a file","Leyendo un archivo","Leggo un file"),
    WRITE("Editant un fitxer","Editing a file","Editando un archivo","Modifico un file"),
    EXEC("Executant una ordre","Running a command","Ejecutando un comando","Eseguo un comando"),
    MEMORY("Consultant la memòria","Checking memory","Consultando la memoria","Consulto la memoria"),
    CALENDAR("Consultant el calendari","Checking the calendar","Consultando el calendario","Consulto il calendario"),
    MESSAGE("Gestionant missatges","Working with messages","Gestionando mensajes","Gestisco i messaggi"),
    AGENT("Consultant un altre agent","Asking another agent","Consultando a otro agente","Consulto un altro agente"),
    IMAGE("Processant imatges","Processing images","Procesando imágenes","Elaboro immagini"),
    TIMER("Gestionant tasques","Managing tasks","Gestionando tareas","Gestisco le attività"),
    ERROR("Ha fallat una eina","A tool failed","Ha fallado una herramienta","Uno strumento non è riuscito"),
    WORKSPACE("Preparant l’espai de treball","Preparing workspace","Preparando el espacio de trabajo","Preparo lo spazio di lavoro"),
    CONTEXT("Preparant el context","Preparing context","Preparando el contexto","Preparo il contesto"),
    MODEL("Iniciant el model","Starting the model","Iniciando el modelo","Avvio il modello");
    final String ca,en,es,it;
    Task(String ca,String en,String es,String it){this.ca=ca;this.en=en;this.es=es;this.it=it;}
    String label(String lang){
      return "en".equals(lang)?en:"es".equals(lang)?es:"it".equals(lang)?it:ca;
    }
    String title(){
      switch(this){
        case SEARCH:return "Cerca web";
        case BROWSE:return "Consulta d’una pàgina";
        case READ:return "Lectura d’un fitxer";
        case WRITE:return "Edició d’un fitxer";
        case EXEC:return "Execució d’una ordre";
        case MEMORY:return "Consulta de memòria";
        case CALENDAR:return "Consulta del calendari";
        case MESSAGE:return "Gestió de missatges";
        case AGENT:return "Consulta a un altre agent";
        case IMAGE:return "Tractament d’imatges";
        case TIMER:return "Gestió de tasques";
        case ERROR:return "Ha fallat una eina";
        default:return "Ús d’una eina";
      }
    }
    static Task named(String name){
      if(name.length()>80)return TOOL;
      switch(name.toLowerCase(Locale.ROOT)){
        case "web_search":return SEARCH;
        case "web_fetch":case "browser":return BROWSE;
        case "read":case "read_file":return READ;
        case "write":case "edit":case "apply_patch":case "write_file":return WRITE;
        case "exec":case "process":case "bash":return EXEC;
        case "memory_search":case "memory_get":return MEMORY;
        case "calendar":case "calendar_list":case "calendar_search":case "google_calendar_list_events":return CALENDAR;
        case "message":return MESSAGE;
        case "sessions_spawn":case "sessions_send":case "subagents":return AGENT;
        case "image":case "image_generate":return IMAGE;
        case "cron":return TIMER;
        default:return TOOL;
      }
    }
  }
  static final class Event {
    final String run,session,id;
    final Task task;
    final boolean done,error;
    private Event(String r,String s,String i,Task t,boolean d,boolean e){
      run=r;session=s;id=i;task=t;done=d;error=e;
    }
    static Event status(JSONObject p){
      if(p==null||!"status".equals(p.opt("state"))||!(p.opt("runId") instanceof String)||
          !(p.opt("sessionKey") instanceof String))return null;
      String run=p.optString("runId"),session=p.optString("sessionKey");
      if(run.isEmpty()||run.length()>64||session.isEmpty()||session.length()>64)return null;
      Task phase;
      switch(p.optString("phase")){
        case "preparing_workspace":phase=Task.WORKSPACE;break;
        case "preparing_context":phase=Task.CONTEXT;break;
        case "starting_model":phase=Task.MODEL;break;
        default:return null;
      }
      return new Event(run,session,null,phase,false,false);
    }
    static Event read(JSONObject p){
      if(p==null||!"tool".equals(p.opt("stream"))||!(p.opt("runId") instanceof String))return null;
      JSONObject d=p.optJSONObject("data");
      if(d==null)return null;
      String phase=d.optString("phase"),run=p.optString("runId");
      boolean done="result".equals(phase)||"end".equals(phase);
      if(!done&&!"start".equals(phase)&&!"update".equals(phase))return null;
      String session=p.has("sessionKey")?p.optString("sessionKey") : null;
      if(run.isEmpty()||run.length()>64||session!=null&&(session.isEmpty()||session.length()>64))return null;
      String id=d.optString("toolCallId","");
      if(id.length()>180)return null;
      return new Event(run,session,id,Task.named(d.optString("name","")),done,d.optBoolean("isError"));
    }
  }
  private final LinkedHashMap<String,Task> open=new LinkedHashMap<>();
  private final ArrayList<Task> recent=new ArrayList<>(3);
  // Only short, localised categories enter the reading copy. No gateway
  // metadata or tool arguments go into the chat, diary or model history.
  private final ArrayList<String> steps=new ArrayList<>(8);
  private boolean truncated;
  String summary(){
    return (truncated?"…\n":"")+String.join("\n",steps);
  }
  private void remember(Task task){
    if(steps.size()==8){steps.remove(0);truncated=true;}
    steps.add(task.title());
  }
  private Task current;
  Task current(){return current;}
  private boolean queued;
  private long nextUpdate;
  // Pocket renders immediately. The watch has a four-packet node inbox.
  // Coalesce bursts, without holding the final answer behind status frames.
  void relay(android.os.Handler handler,Runnable send){
    if(queued)return;
    long now=android.os.SystemClock.uptimeMillis();
    if(now>=nextUpdate){nextUpdate=now+250;send.run();return;}
    queued=true;
    handler.postAtTime(()->{
      queued=false;
      nextUpdate=android.os.SystemClock.uptimeMillis()+250;
      send.run();
    },nextUpdate);
  }
  boolean apply(Event e){
    if(e.id==null){
      if(current==e.task||!steps.isEmpty())return false;
      current=e.task;
      return true;
    }
    Task next;
    if(e.done){
      if(open.remove(e.id)==null)return false;
      if(e.error)remember(Task.ERROR);
      next=e.error?Task.ERROR:Task.WAIT;
      for(Task t:open.values())next=t;
    }else{
      if(open.containsKey(e.id))return false;
      if(open.size()>=8)open.remove(open.keySet().iterator().next());
      open.put(e.id,e.task);
      remember(e.task);
      next=e.task;
    }
    if(current==next)return false;
    current=next;
    if(next!=Task.WAIT&&(recent.isEmpty()||recent.get(recent.size()-1)!=next)){
      if(recent.size()==3)recent.remove(0);
      recent.add(next);
    }
    return true;
  }
  String display(){
    StringBuilder s=new StringBuilder();
    int count=recent.size()-(current==Task.WAIT?0:1);
    for(int i=Math.max(0,count-2);i<count;i++)s.append("·  ").append(recent.get(i).ca).append('\n');
    return s.append("›  ").append(current==null?"Pensant":current.ca).append('…').toString();
  }
}
