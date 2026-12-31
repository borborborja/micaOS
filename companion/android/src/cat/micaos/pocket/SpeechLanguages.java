package cat.micaos.pocket;

import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Build;
import android.speech.RecognizerIntent;
import java.util.ArrayList;
import java.util.Arrays;

/** Spoken languages are independent of the watch face and the phone locale.
 * The first language is also used by engines that only accept one code. */
final class SpeechLanguages {
  static final String SECOND="lang2";
  final int first,second;
  SpeechLanguages(int primary,int other){
    first=valid(primary)?primary:0;
    second=valid(other)&&other!=first?other:-1;
  }
  private static boolean valid(int i){return i>=0&&i<Main.languages.length;}
  static SpeechLanguages read(SharedPreferences prefs){
    return new SpeechLanguages(prefs.getInt("lang",0),prefs.getInt(SECOND,-1));
  }
  void save(SharedPreferences prefs){
    prefs.edit().putInt("lang",first).putInt(SECOND,second).apply();
  }
  String code(){return Main.languages[first];}
  String name(){return Main.languageNames[first];}
  String label(){return name()+(second>=0?" + "+Main.languageNames[second]:"");}
  String codes(){return code()+(second>=0?"+"+Main.languages[second]:"");}
  SpeechLanguages single(){return new SpeechLanguages(first,-1);}
  SpeechLanguages swap(){return second<0?this:new SpeechLanguages(second,first);}

  // S5 and Sl use 1..4 = ca, es, en, it. Zero means no second language.
  String wire(){return ""+(first+1)+(second+1);}
  static SpeechLanguages parse(String digits){
    if(digits.length()!=2)return null;
    int a=digits.charAt(0)-'1',b=digits.charAt(1)-'1';
    return valid(a)&&(b==-1||valid(b)&&a!=b)?new SpeechLanguages(a,b):null;
  }

  Intent intent(){return intent(Build.VERSION.SDK_INT);}
  Intent intent(int api){
    String tag=Spoken.locale(code()).toLanguageTag();
    Intent request=new Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH)
      .putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL,RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
      .putExtra(RecognizerIntent.EXTRA_LANGUAGE,tag)
      .putExtra(RecognizerIntent.EXTRA_PREFER_OFFLINE,true);
    if(second>=0&&api>=34){
      ArrayList<String> tags=new ArrayList<>(Arrays.asList(tag,Spoken.locale(Main.languages[second]).toLanguageTag()));
      request.putExtra(RecognizerIntent.EXTRA_ENABLE_LANGUAGE_DETECTION,true)
        .putStringArrayListExtra(RecognizerIntent.EXTRA_LANGUAGE_DETECTION_ALLOWED_LANGUAGES,tags)
        .putExtra(RecognizerIntent.EXTRA_ENABLE_LANGUAGE_SWITCH,RecognizerIntent.LANGUAGE_SWITCH_BALANCED)
        .putStringArrayListExtra(RecognizerIntent.EXTRA_LANGUAGE_SWITCH_ALLOWED_LANGUAGES,tags);
    }
    return request;
  }

  // chat.send accepts an attachment and text but has no per-file ASR setting.
  // Keep the request in the primary language and never ask for a translation.
  String quoteRequest(){
    String languages=name()+" ("+code()+")"+(second>=0?" / "+Main.languageNames[second]+" ("+Main.languages[second]+")":"");
    switch(first){
      case 1:return "Idiomas de esta nota de voz · "+languages+". Empieza con la transcripción literal entre [[q]] y [[/q]]. Conserva el idioma original sin traducir. Si falta, omite las etiquetas y no inventes palabras. Responde por escrito en el idioma de la pregunta.";
      case 2:return "Voice note languages · "+languages+". Start with the verbatim transcript between [[q]] and [[/q]] in the original language without translating. If missing, omit the tags and do not invent words. Reply in writing in the language of the question.";
      case 3:return "Lingue della nota vocale · "+languages+". Inizia con la trascrizione letterale tra [[q]] e [[/q]]. Mantieni la lingua originale senza tradurre. Se manca, ometti i marcatori e non inventare parole. Rispondi per iscritto nella lingua della domanda.";
      default:return "Idiomes de la nota de veu · "+languages+". Comença amb la transcripció literal entre [[q]] i [[/q]]. Mantén l’idioma original sense traduir. Si falta, omet les etiquetes i no inventis paraules. Respon per escrit en l’idioma de la pregunta.";
    }
  }
}
