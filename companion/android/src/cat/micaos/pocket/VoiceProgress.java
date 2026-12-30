package cat.micaos.pocket;

/** What Pocket has actually observed during the last wrist turn. No audio,
 * transcript, provider message, device identifier, or persistent storage. */
enum VoiceProgress {
  START("El rellotge ha obert el micròfon. Esperant l’àudio."),
  AUDIO("Pocket està rebent l’àudio."),
  RECEIVED("Pocket ha rebut l’àudio."),
  ANSWER("Pocket ha rebut l’àudio i té la resposta."),
  STOPPED("Conversa aturada. Revisa el xat abans de repetir una ordre."),
  WATCH("El rellotge ha interromput la gravació. Mira el missatge a la Mica i prova la gravadora.",true),
  SHORT("L’àudio és massa curt. Espera que digui «Escoltant» abans de parlar.",true),
  LOST("L’àudio ha arribat incomplet. Comprova l’enllaç amb la Mica.",true),
  BLOCKED("Pocket ha rebutjat la consulta. Revisa el perfil i el mode de veu amb l’app oberta.",true),
  HELP("L’àudio ha arribat. Revisa els permisos i el mode de veu. Al rellotge, toca «Llegeix» per veure’n els detalls.",true);

  final String description;
  final boolean warning;
  VoiceProgress(String text){this(text,false);}
  VoiceProgress(String text,boolean warning){description=text;this.warning=warning;}
}
