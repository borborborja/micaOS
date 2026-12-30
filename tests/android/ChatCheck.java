package cat.micaos.pocket;

import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Rect;
import android.view.*;
import android.widget.*;
import java.util.concurrent.*;
import static cat.micaos.pocket.CalendarCheck.require;

/** Exercise the actual activity, including recreation, with no network or microphone. */
final class ChatCheck {
  private final Instrumentation test;
  ChatCheck(Instrumentation runner){test=runner;}
  private <T> T ui(Callable<T> code)throws Exception{
    FutureTask<T> call=new FutureTask<>(code);test.runOnMainSync(call);return call.get(10,TimeUnit.SECONDS);
  }
  private View find(View v,String action){
    if(action==null?v instanceof EditText:action.contentEquals(v.getContentDescription()==null?"":v.getContentDescription()))return v;
    if(v instanceof ViewGroup){
      ViewGroup group=(ViewGroup)v;
      for(int i=0;i<group.getChildCount();i++){
        View hit=find(group.getChildAt(i),action);
        if(hit!=null)return hit;
      }
    }
    return null;
  }
  private void controls(Main m,String draft){
    View root=m.getWindow().getDecorView(),send=find(root,"Envia");
    EditText input=(EditText)find(root,null);
    require(send!=null && input!=null && input.getText().toString().equals(draft),"Missing composer or draft");
    require(send.isEnabled()!=draft.trim().isEmpty(),"Do not send empty prompts");
    Rect hit=new Rect(),box=new Rect();
    require(send.getGlobalVisibleRect(hit) && input.getGlobalVisibleRect(box) &&
      hit.width()>=m.dp(47) && hit.height()>=m.dp(47) && box.width()>=m.dp(80) &&
      !Rect.intersects(hit,box),"Composer must stay visible and separate from the send control");
    require(find(root,"Opcions del xat")!=null,"Missing chat options");
  }
  private void navigation(Main page){
    View root=page.getWindow().getDecorView();
    for(String name:Main.tabs){
      View item=find(root,name);
      require(item!=null && item.isFocusable() && item.isClickable() && item.isShown(),"Missing tab "+name);
      TextView text=DiagnosticCheck.find(item,name);
      require(item.getWidth()>=page.dp(47) && item.getHeight()>=page.dp(47) &&
          text!=null && text.getLineCount()==1 && text.getLayout().getEllipsisCount(0)==0,
          "Tab split, clipped or too small: "+name);
    }
    TextView title=(TextView)find(root,"Mica Pocket");
    require(title!=null && title.getLineCount()<=1,"App name must not push the dashboard offscreen");
    require(title.getPaint().measureText(title.getText().toString())<=title.getWidth(),"Clipped app name");
  }
  void run()throws Exception{
    Main page=(Main)test.startActivitySync(new Intent(test.getTargetContext(),Main.class)
      .setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
    test.waitForIdleSync();
    ui(()->{navigation(page);return true;});
    String draft="Pregunta pendent · 東京";
    test.runOnMainSync(page::openChat);
    test.waitForIdleSync();
    PocketChats keep=ui(()->{
      controls(page,"");
      EditText input=(EditText)find(page.getWindow().getDecorView(),null);
      input.setText("   ");controls(page,"   ");
      input.setText(draft);
      PocketChats book=page.link.chats;
      book.page(PocketChats.key(page.prefs,page.link.node)).append(new String[]{"On és el tren?","A la via dos"});
      page.openWatch();page.openChat();
      return book;
    });
    test.waitForIdleSync();
    ui(()->{controls(page,draft);return true;});
    Instrumentation.ActivityMonitor restart=test.addMonitor(Main.class.getName(),null,false);
    test.runOnMainSync(page::recreate);
    Main next=(Main)test.waitForMonitorWithTimeout(restart,9000);
    test.removeMonitor(restart);
    require(next!=null && page!=next,"Activity recreation");
    test.waitForIdleSync();
    ui(()->{
      controls(next,draft);
      require(keep==next.link.chats && DiagnosticCheck.find(next.getWindow().getDecorView(),"A la via dos")!=null,
          "History survived activity recreation");
      require(!next.prefs.getAll().containsValue(draft),"Draft must not be a preference");
      next.finish();return true;
    });
    test.waitForIdleSync();
  }
}
