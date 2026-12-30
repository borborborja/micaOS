package cat.micaos.pocket;

import android.app.*;
import android.content.Intent;
import android.view.*;
import android.widget.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicInteger;
import static cat.micaos.pocket.CalendarCheck.require;

/** Drive the actual USB screen and confirmation with an inert callback.
 * The test never requests a device, permission, or a USB transfer. */
final class UsbInstallCheck {
  private final Instrumentation test;
  private final AtomicInteger accepted=new AtomicInteger();
  private UsbInstall page;
  UsbInstallCheck(Instrumentation runner){test=runner;}

  private <T> T ui(Callable<T> code)throws Exception{
    FutureTask<T> call=new FutureTask<>(code);
    test.runOnMainSync(call);
    return call.get(10,TimeUnit.SECONDS);
  }
  private static <T extends TextView> T find(View root,Class<T> cls,String prefix){
    if(cls.isInstance(root) && cls.cast(root).getText().toString().startsWith(prefix))return cls.cast(root);
    if(root instanceof ViewGroup){
      ViewGroup parent=(ViewGroup)root;
      for(int i=0;i<parent.getChildCount();i++){
        T found=find(parent.getChildAt(i),cls,prefix);
        if(found!=null)return found;
      }
    }
    return null;
  }
  private void updates()throws Exception{
    UpdateActivity hub=(UpdateActivity)test.startActivitySync(new Intent(test.getTargetContext(),UpdateActivity.class)
        .setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
    try{
      boolean signed=java.util.Arrays.asList(hub.getAssets().list("")).contains("pocket.header");
      View root=ui(()->hub.getWindow().getDecorView());
      ui(()->{
        require(find(root,Button.class,"Actualitza per USB")!=null &&
            find(root,Button.class,"Per Wi-Fi des del rellotge")!=null,"Update hub offers USB and Wi-Fi");
        find(root,Button.class,"Opcions de formatatge").performClick();
        require(find(root,Button.class,"Crea una còpia")!=null &&
            find(root,Button.class,"Obre el formatatge USB")!=null && !UsbService.busy(),"Format is a separate choice");
        hub.back();
        find(root,Button.class,"Actualitza per OTA").performClick();
        require(find(root,Button.class,"Tria un fitxer .mica")!=null &&
            find(root,Button.class,"Cerca a internet")!=null,"Signed OTA sources");
        Button check=find(root,Button.class,"Comprova la versió inclosa");
        require((check!=null)==signed,"Bundled BLE requires proof");
        if(signed)check.performClick();
        return null;
      });
      if(signed){
        for(int i=0;i<150 && ui(()->hub.working);i++)Thread.sleep(100);
        ui(()->{
          require(find(root,TextView.class,"Signatura verificada")!=null &&
              find(root,TextView.class,"Inclosa a Pocket · "+UsbFirmware.name(UsbFirmware.MINIMUM,UsbFirmware.BETA))!=null,
              "Offline verification of actual APK firmware");
          require(find(root,Button.class,"Envia per Bluetooth")==null && !UsbService.busy(),
              "No update without comparing to a connected watch");
          hub.back();
          require(find(root,Button.class,"Cerca a internet")!=null,"Return to OTA");
          return null;
        });
      }
    }finally{test.runOnMainSync(hub::finish);test.waitForIdleSync();}
  }
  void run()throws Exception{
    updates();
    if(java.util.Arrays.asList(test.getTargetContext().getAssets().list("")).contains("pocket.header")){
      UpdateActivity review=(UpdateActivity)test.startActivitySync(new Intent(test.getTargetContext(),UpdateActivity.class)
        .setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK).putExtra("checkIncluded",true));
      try{
        for(int i=0;i<150&&ui(()->review.working);i++)Thread.sleep(100);
        ui(()->{
          View root=review.getWindow().getDecorView();
          require(find(root,TextView.class,"Signatura verificada")!=null &&
            find(root,Button.class,"Envia per ")==null && !UsbService.busy(),
            "The dashboard shortcut must verify locally and never install by itself");
          return true;
        });
      }finally{test.runOnMainSync(review::finish);test.waitForIdleSync();}
    }
    page=(UsbInstall)test.startActivitySync(new Intent(test.getTargetContext(),UsbInstall.class)
        .setFlags(Intent.FLAG_ACTIVITY_NEW_TASK|Intent.FLAG_ACTIVITY_CLEAR_TASK));
    try{
      View root=ui(()->page.getWindow().getDecorView());
      RadioButton keep=ui(()->find(root,RadioButton.class,"Actualitza i conserva"));
      RadioButton format=ui(()->find(root,RadioButton.class,"Instal·la i formata"));
      for(int i=0;i<150 && !ui(format::isShown);i++)Thread.sleep(100);
      ui(()->{
        require(keep.isChecked() && format.isShown() && !format.isChecked(),"Safe initial mode");
        require(page.confirmFormat(accepted::incrementAndGet)==null,"No format from regular update");
        format.performClick();
        find(root,Button.class,"Altres opcions").performClick();
        CheckBox blank=find(root,CheckBox.class,"Primera instal·lació");
        blank.performClick();
        require(!format.isChecked() && !format.isShown(),"Fresh install must drop format");
        require(page.confirmFormat(accepted::incrementAndGet)==null,"No format on empty device");
        blank.performClick();
        find(root,Button.class,"Amaga les opcions").performClick();
        return null;
      });
      for(int attempt=0;attempt<3;attempt++){
        final int step=attempt;
        AlertDialog dialog=ui(()->{
          require(keep.isChecked() && !format.isChecked(),"New confirmation for each attempt");
          format.performClick();
          return page.confirmFormat(accepted::incrementAndGet);
        });
        test.waitForIdleSync();
        ui(()->{
          Button ok=dialog.getButton(AlertDialog.BUTTON_POSITIVE);
          EditText input=find(dialog.getWindow().getDecorView(),EditText.class,"");
          require(!ok.isEnabled() && input.length()==0 && !input.isSaveEnabled(),"No restored consent");
          input.setText("ESBORR");require(!ok.isEnabled(),"Partial confirmation");
          input.setText("ESBORRA");require(ok.isEnabled(),"Complete confirmation");
          input.setText("ESBORRA!");require(!ok.isEnabled(),"Edited confirmation");
          input.setText("esborra");
          if(step==0)dialog.getButton(AlertDialog.BUTTON_NEGATIVE).performClick();
          else if(step==1)page.onConfigurationChanged(page.getResources().getConfiguration());
          else {ok.performClick();ok.performClick();}
          return null;
        });
        test.waitForIdleSync();
        require(ui(()->!dialog.isShowing() && keep.isChecked() && !UsbService.busy()),"Dismissal resets selection");
        require(accepted.get()==(step==2?1:0),"Unexpected confirmation count");
      }
      ui(()->{
        UsbService.message="Espera el rellotge";
        UsbService.success=true;
        page.render();
        require(!keep.isShown() && !format.isShown(),"No second install during watch recovery");
        require(find(root,TextView.class,"Espera el rellotge").isShown(),"Watch instructions");
        require(!find(root,TextView.class,"Es conserven els ajustos").isShown(),"No conflicting data promise");
        find(root,Button.class,"Entesos").performClick();
        require(!UsbService.success && UsbService.message.isEmpty(),"Acknowledge completion");
        return null;
      });
    }finally{test.runOnMainSync(()->{UsbService.acknowledge();page.finish();});test.waitForIdleSync();}
  }
}
