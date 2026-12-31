# Recull un diagnòstic de la Mica i de Pocket

Amb **Mica Pocket 0.9.0-rc15.20** i **micaOS beta 20** pots revisar els registres dels dos dispositius en un sol fitxer de text. El registre ve desactivat. Si només has actualitzat l’app, pots recollir el registre d’Android i [actualitzar el rellotge per OTA o USB conservant les dades](pocket-copies-ota.md).

La secció **Notificacions** mostra si tens accés, quantes apps has seleccionat i quines opcions estan actives. El registre omet els noms de les apps, els missatges, les imatges i el text de les respostes.

## Si no veus la petició de vinculació

Activa el registre als dos dispositius abans d’[enviar el codi d’OpenClaw](openclaw-node.md). L’informe separa l’enviament, la recepció de la petició a la Mica, la confirmació al canell, la connexió al servidor i l’obertura del xat. Si s’interromp, busca **sense confirmació de recepció**, **cancel·lat al rellotge**, **bloqueig durant la vinculació** o **Bluetooth perdut durant la vinculació**. No comparteixis el codi ni el QR.

## Si prems la mascota i no et sent

Amb la beta 20, primer pots fer una prova sense activar els registres. Obre **Rellotge → Assistent i veu** a Pocket. Toca el micròfon a la Mica, espera **Escoltant**, fes una pregunta curta i toca **Envia**.

| Què veus | Què pots comprovar |
|---|---|
| **Micro sense senyal** a la Mica | El micro porta almenys un segon retornant només zeros. Grava una nota i prova de reproduir-la. |
| **No s’ha pogut gravar** | Llegeix-ne el motiu al canell. Si està transferint fitxers, espera que acabi i toca **Parla**. |
| **Últim intent** no canvia al mòbil | Comprova l’enllaç i el perfil actiu. Si el node parla directament amb el VPS per Wi-Fi, la consulta no passa per Pocket. |
| Pocket mostra la durada de l’àudio | El telèfon ha rebut la gravació. Revisa el mode de veu, els permisos i, si escau, la transcripció del servidor. |
| Pocket té la resposta però no la veus al canell | Revisa la connexió i el xat abans de repetir una ordre. |

**Últim intent** mostra l’estat de la consulta més recent, l’hora, la durada rebuda i si ha començat **En segon pla**. S’esborra en desconnectar, bloquejar el rellotge o canviar d’agent. Obrir el diagnòstic no activa els registres.

Si només falla amb la pantalla del mòbil apagada, revisa [**Amb el mòbil bloquejat**](pocket.md#parla-amb-la-mica-amb-el-mòbil-bloquejat). Amb els registres actius, l’informe indica si Android era en repòs profund, si Pocket tenia la bateria restringida i si el servei ha rebut la veu. La comprovació de l’estat del mòbil no desa àudio ni el contingut de la consulta.

| Àudio i resposta rebuts | Gravació interrompuda al rellotge |
|---|---|
| ![Pocket indica l’hora de la consulta i la durada de l’àudio rebut](previews/pocket-voice-report.png) | ![Pocket explica on comprovar la gravació i com obrir el diagnòstic](previews/pocket-voice-error.png) |

Les captures són d’una prova amb un rellotge emulat. A la dreta hem simulat una interrupció per comprovar el missatge.

Si el xat escrit d’OpenClaw respon, prova primer **Pocket → Rellotge → Assistent i veu → Mode → Nota de veu**. El mode també es tria a **Ajustos → Node OpenClaw → Veu** al rellotge. Revisa el proveïdor, el reconeixement de veu i el permís del rellotge. Pots consultar les [instruccions per a OpenClaw](openclaw-node.md#si-la-mica-no-recull-la-veu) sense haver d’exportar cap registre.

1. A la Mica, obre **Ajustos → Diagnòstic** i toca **Activa el registre**.
2. Al mòbil, obre **Pocket → Ajustos → Diagnòstic i registres** i activa **Recull registres**. Deixa Pocket obert durant la prova amb Bluetooth.
3. Al rellotge, obre **Assistent**, mantén premuda la mascota, parla durant dos o tres segons i deixa-la anar. Si falla, toca **Marca l’error** al mòbil o a la pantalla de diagnòstic de la Mica. Així serà fàcil trobar el moment exacte.
4. Torna a connectar la Mica per Bluetooth si cal. Desbloqueja-la i toca **Recull ara** al mòbil. Espera que aparegui **Registres de la Mica i Pocket recollits** i comprova l’hora de l’última lectura.
5. Toca **Revisa l’informe**. Pots triar **Desa .txt** per adjuntar-lo després o **Comparteix** per triar l’app de destinació.

No cal tornar a vincular, reiniciar ni formatar la Mica per fer aquesta prova. El diagnòstic no encén el micròfon ni canvia els permisos de veu. La consulta segueix la ruta normal de l’assistent que tinguis configurat.

## Càrrega i àudio

Des de la beta 12, **Wi-Fi amb USB** indica el llindar, si el rellotge està endollat, el nombre de xarxes autoritzades, si la xarxa activa permet l’enllaç i el canal utilitzat. Si el rellotge no respon, Pocket ho indica. Els esdeveniments distingeixen les dificultats de descoberta, connexió i verificació sense incloure SSID, adreces IP, certificats ni claus de l’enllaç.

Des de la beta 11, **Alimentació** indica si la Mica va amb bateria, carrega, ha completat la càrrega o rep alimentació per USB sense carregar. Si el controlador encara no respon, el registre ho indica. Els informes anteriors poden mostrar només el percentatge.

Per revisar una nota, activa els dos registres, obre-la a la gravadora i prem reproduir. Si la tens copiada, prova-la també a **Notes → Escolta** a Pocket. Marca el problema i recull l’informe. Hi trobaràs el nivell del senyal, els errors del còdec, les mostres acceptades per la sortida I²S i l’estat del reproductor d’Android. Les mostres acceptades indiquen que les dades han arribat al bus. No demostren per si soles que l’altaveu hagi sonat.

Per comprovar el dictat de Talk, tria **Dictat Talk** i toca **Rellotge → Assistent i veu → Comprova el dictat del VPS**. El diagnòstic diferencia la prova sense àudio d’una pregunta real. Inclou el resultat del servei i omet els missatges lliures del servidor, els codis de vinculació i les transcripcions.

## Què indica l’informe

Si el text surt en anglès, comprova a **Idiomes de veu** la tria del mòbil i la del canell. L’informe mostra els codis de llengua i el motor de transcripció. Amb **Whisper al mòbil**, OpenClaw rep la pregunta escrita i no hi haurà confirmació de recepció d’un àudio. [Com provar-ho amb una gravació](pocket.md#idiomes-de-veu).

A la beta 20, compara els esdeveniments d’un mateix intent en aquest ordre.

1. **Entrada de veu** indica si comparteix el circuit amb l’altaveu o funciona només amb el micròfon. Amb **només micròfon** pots rebre la resposta en text. Si la captura no comença, revisa l’error del micròfon, l’estat del controlador I2S i la memòria disponible.
2. **Mostres per canal**, amplitud i paquets indiquen si hi ha senyal i si el rellotge ha enviat àudio. Una interrupció aïllada es pot recuperar. Si hi ha paquets però Pocket no rep el final del torn, revisa l’enllaç.
3. En mode **Nota de veu**, **OpenClaw ha acceptat la nota de veu** indica que el servidor n’ha confirmat la recepció. Encara hi pot faltar la transcripció o la resposta de l’agent. Comprova el xat abans de repetir una ordre. En Wi-Fi directe, la Mica parla amb el servidor sense passar per Pocket i no hi haurà aquests esdeveniments al mòbil.

Si hi ha **Àudio rebut** i **Veu bloquejada** en el mateix intent, la veu ha arribat al telèfon. Mira el motiu del bloqueig abans de canviar res del Bluetooth. Si diu **veu del canell no autoritzada**, tria primer l’assistent i després autoritza la Mica connectada. **Sense enviament** significa que les consultes no s’envien a cap agent extern.

- El resum mostra els darrers indicis de veu de cada dispositiu. Compara les hores si hi ha més d’un intent.
- Al rellotge hi veuràs on ha caigut el toc, la durada de la pulsació, la ruta escollida, l’inici de captura, els errors del micròfon, els nivells agregats dels canals i els paquets enviats.
- Al mòbil hi veuràs les autoritzacions de veu, l’idioma, el tipus de dictat, la durada de l’àudio rebut, els errors de reconeixement i les fases de consulta i resposta.
- L’informe indica el proveïdor i si hi ha clau, adreça o model configurats. També recull versions, connexions, bloqueig, energia i esdeveniments d’altres funcions com l’agenda i la instal·lació per USB.
- Les hores de la pantalla de Pocket són locals. Al fitxer s’usen hores UTC. L’hora del rellotge s’estima des del mòbil amb el temps transcorregut des de cada esdeveniment. Dues accions molt seguides poden aparèixer en ordre diferent.

Si la Mica fa servir Wi-Fi directament, **pot registrar la prova sense mòbil**. Torna a connectar-la per Bluetooth per recollir el resultat. Si no ho aconsegueixes, desa igualment l’informe de Pocket. La capçalera indica si falten dades de la Mica o si són d’una lectura anterior.

## Límit i privacitat

La Mica conserva els últims 192 esdeveniments a la memòria RAM. El commutador es conserva després de reiniciar, però el registre del rellotge torna a començar. Pocket desa localment fins a 384 esdeveniments de cada dispositiu. Si se supera el límit, l’informe indica quants esdeveniments s’han perdut o sobreescrit.

El diagnòstic no guarda l’àudio, les transcripcions, les converses, el contingut de les notes o de l’agenda, les adreces dels servidors, els noms de les xarxes, els identificadors Bluetooth, els PIN ni les claus. Les hores i els ajustos tècnics poden revelar hàbits d’ús. Revisa el text abans de compartir-lo.

Quan acabis, toca **Atura i esborra** a la Mica i **Atura i esborra del mòbil** a Pocket. Desactivar només **Recull registres** deixa la còpia del mòbil disponible per revisar-la més tard. Els informes desats o enviats queden al destí que hagis triat.
