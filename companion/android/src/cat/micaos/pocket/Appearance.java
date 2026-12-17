package cat.micaos.pocket;

import java.text.Normalizer;
import static java.nio.charset.StandardCharsets.UTF_8;

final class Appearance {
  final int pixel,color,face,language;
  final String name;

  Appearance(int pixel,int color,int face,int language,String name) {
    this.pixel=pixel;this.color=color;this.face=face;this.language=language;
    this.name=Normalizer.normalize(name.trim(),Normalizer.Form.NFC);
  }
  String packet() {
    if(pixel<0 || pixel>1 || color<0 || color>4 || face<0 || face>9 || language<0 || language>3 ||
        name.getBytes(UTF_8).length>24 || !name.matches("[ -~ÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·]+"))return null;
    return "H"+pixel+color+face+language+":"+name;
  }
  static Appearance parse(String raw) {
    if(raw.length()<7||raw.length()>30||raw.charAt(0)!='H'||raw.charAt(5)!=':')return null;
    Appearance value=new Appearance(raw.charAt(1)-48,raw.charAt(2)-48,raw.charAt(3)-48,raw.charAt(4)-48,raw.substring(6));
    return raw.equals(value.packet())?value:null;
  }
}
