# Mica Pocket

Pots parlar des del canell amb un telèfon, transferir àudios, editar notes, triar quines notificacions vols veure i consultar el dia. També pots gravar i preguntar directament a l’aplicació, encara que no tinguis la placa. La interfície de Pocket és en català. L’idioma de la veu i del rellotge es pot canviar.

| Android | Notes | Gravació |
|---|---|---|
| ![Inici de Pocket](previews/pocket-home-android.png) | ![Detall de la nota](previews/phone-note.png) | ![Gravació en curs](previews/phone-recording.png) |

## Instal·la l’aplicació

- **Android 13 o posterior.** Instal·la la beta **Mica Pocket 0.9.0-rc15.20** des de [Borja · Apps](https://borborborja.github.io/fdroid/#cat.micaos.android) o amb [el mateix APK signat](https://github.com/borborborja/micaOS/releases/download/pocket-v0.9.0-rc15.20/Mica-Pocket-0.9.0-rc15.20.apk). El mateix paquet inclou el [gestor de notificacions](notificacions.md), les còpies i el firmware per USB i OTA. Si utilitzes la RC15 anterior, llegeix primer les instruccions de migració.
- **macOS 14 o posterior, Intel o Apple Silicon.** Descomprimeix [Pocket per a macOS](https://github.com/borborborja/micaOS/releases/download/micaOS-v0.9.0-rc15/Mica-Pocket-macOS.zip) i mou **Mica Pocket** a Aplicacions. La candidata té signatura local i no està notaritzada. Verifica la procedència i l’empremta del paquet. Si la teva política de seguretat exigeix una aplicació notaritzada, pots [compilar-la localment](desenvolupament.md). Mantén l’aplicació oberta per utilitzar l’enllaç.
- **iPhone amb iOS 17 o posterior.** Descarrega el [codi de la RC15](https://github.com/borborborja/micaOS/releases/tag/micaOS-v0.9.0-rc15). En un Mac amb Xcode 26, obre `companion/apple/MicaPocket.xcodeproj`. A **Project → Build Settings** canvia `MICA_APP_ID` per un identificador teu. Tria el teu equip a **Signing & Capabilities** dels dos objectius, **MicaPocket** i **MicaWrist**. Si no utilitzes HealthKit o el teu equip no el pot signar, posa `MICA_HEALTH=NO` al projecte. Selecciona l’esquema MicaPocket, l’iPhone autoritzat i **Product → Run**. Els dos projectes necessiten signatura de desenvolupament. No hi ha cap IPA ni distribució a TestFlight. L’entorn de preparació no disposava dels SDK d’iOS i watchOS.

![Aplicació de macOS](previews/apple-sm.png)

### Comprova la versió d’Android

Obre **Ajustos** al mòbil. A la part superior hi ha de dir **Mica Pocket · 0.9.0-rc15.20**. Si ja tens una beta de la 0.9.0-rc15.1 a la 0.9.0-rc15.19, actualitza-la directament. Conservaràs les dades del mòbil. Si F-Droid no ofereix la beta d’entrada, actualitza el catàleg **Borja · Apps**, obre la fitxa de Mica Pocket i selecciona **Versions → 0.9.0-rc15.20**.

També pots gestionar la Mica amb [Mica Web i el punt d’accés](mica-web.md), amb les mateixes cinc pestanyes que a Pocket.

Si et falla la veu o la connexió, obre **Ajustos → Diagnòstic i registres**. Pots [recollir els registres del mòbil i el rellotge en un sol fitxer](diagnostic.md).

## Passa de la RC15 a Mica Pocket

La clau de la RC15 d’Android es va generar en un altre equip. Aquesta edició té un identificador nou, `cat.micaos.android`, i un certificat propi. Si encara fas servir **Mica**, obre **Notes** i exporta l’àudio i el text que només tinguis al telèfon. Guarda també la informació de l’assistent que necessitis. Desinstal·la l’app anterior i instal·la **Mica Pocket**. Hauràs de tornar a concedir els permisos i triar els calendaris. El rellotge conserva les dades.

## Parla amb la Mica amb el mòbil bloquejat

Per llegir la resposta directament al [xat del rellotge](openclaw-node.md#xat-continu-al-canell), actualitza Pocket i després la Mica a la **beta 20**. Conserva la vinculació amb el mòbil i amb OpenClaw.

1. Amb la Mica connectada i desbloquejada, obre **Rellotge → Assistent i veu**. Per a OpenClaw, tria **Mode → Nota de veu · resposta escrita**, **Dictat Talk** o **Realtime**. Autoritza la veu per a aquesta Mica.
2. A **Amb el mòbil bloquejat**, toca **Activa Sempre connectada** si encara no ho has fet. Permet les notificacions. Pots aturar l’enllaç des de la notificació **Mica · Sempre connectada**.
3. Per rebre consultes després de molta estona de repòs, toca **Evita pauses d’Android** si apareix i confirma el canvi a Android. És opcional i pot augmentar el consum. Si surt **Revisa la bateria**, permet l’activitat en segon pla a la fitxa de Pocket.
4. Apaga la pantalla del mòbil. Desbloqueja només la Mica, toca el micròfon, espera **Escoltant**, parla i toca **Envia**. En tornar a Pocket, **Últim intent** indicarà **En segon pla** si el torn ha començat amb Pocket tancat o el mòbil bloquejat.

| Activa l’enllaç | Revisa la bateria | Parla des del canell |
|---|---|---|
| ![Activa Sempre connectada al bloc Amb el mòbil bloquejat](previews/pocket-lock-off.png) | ![Opció Evita pauses d’Android](previews/pocket-lock-enabled.png) | ![La Mica ja pot rebre respostes amb el mòbil bloquejat](previews/pocket-lock-allowed.png) |

El micròfon és el del rellotge. El dictat local d’Android requereix tenir Pocket obert. Amb [Mica Pont](openclaw.md) cal tenir activat el dictat al pont o la veu en temps real. Per a les ordres locals que necessiten confirmació, obre Pocket i torna a donar l’ordre.

Després de reiniciar Android, desbloqueja’l una vegada. Pocket intentarà reprendre l’enllaç amb la Mica autoritzada. Si has forçat l’aturada de Pocket, torna a obrir l’app. Si es talla la xarxa durant una consulta, comprova el xat abans de repetir-la. Pocket no reenvia automàticament la pregunta.

## Què canvia a la beta 20

Actualitza Pocket i després la Mica a **Rellotge → Actualització i formatatge**. Si tens una beta de la 8 a la 19, connecta la Mica i desbloqueja-la. A la portada de **Rellotge**, toca **Comprova la beta 20 · OTA**. Revisa la versió, toca **Envia** i confirma el codi al canell. També pots instal·lar-la [amb un cable USB](#actualitza-amb-un-cable-des-dandroid) i conservar les dades.

### Idiomes de veu

Si parles en català i les notes et surten en anglès, comença amb **Català** com a idioma principal i **Cap · només Català** com a segon. Per alternar amb el castellà, posa **Castellano** al segon lloc. També pots triar **English** i **Italiano**. **Canvia l’ordre** intercanvia la prioritat. La llengua dels menús no canvia.

- **Notes → obre una gravació → Transcripció**. Tria els idiomes, toca **Desa** i torna a transcriure la nota. Pots comparar el resultat i conservar el text anterior. Canviar la tria no reescriu les notes desades.
- **Rellotge → Assistent i veu → Idiomes de veu**. Per deixar la mateixa tria als dos dispositius, connecta i desbloqueja la Mica, marca **Aplica-ho també a la Mica** i desa. Espera la confirmació del rellotge.
- **Al canell**, obre **Assistent → engranatge → Idiomes**, tria el principal i, si vols, un segon. Toca **Desa**. La tria del rellotge s’aplica a les preguntes del canell i es conserva quan el reinicies. Les notes del mòbil continuen fent servir els idiomes de Pocket.

| Idiomes a Pocket | Veu del canell amb Whisper |
|---|---|
| ![Selector de dos idiomes](previews/speech-pocket.png) | ![Transcripció al mòbil per a OpenClaw](previews/speech-whisper.png) |

| Engranatge de l’assistent | Configura la parella | Afegeix o treu el segon idioma |
|---|---|---|
| ![Idiomes a dalt](previews/speech-options.png) | ![Català primer i castellà segon](previews/speech-languages.png) | ![Tria Cap per fixar el català](previews/speech-second.png) |

**Transcriu amb Android** utilitza el reconeixedor local del telèfon. Obre **Comprova els idiomes d’Android** per saber si els tens instal·lats. Des d’Android 14, Pocket demana al servei que [alterni entre els dos idiomes](https://developer.android.com/reference/android/speech/RecognizerIntent#EXTRA_ENABLE_LANGUAGE_SWITCH). L’admissió depèn del servei i dels models instal·lats. Android 13 utilitza el principal.

**Transcriu amb Whisper** funciona al mòbil encara que Android no tingui el català. La primera vegada et demana permís per baixar [Small Q5](https://huggingface.co/ggerganov/whisper.cpp) de 190 MB. Després funciona sense xarxa. Amb dos idiomes tria un idioma per tram i dona preferència al principal en cas de dubte. Una sola llengua és més ràpida. Pots treure el model des del selector d’idiomes. Ni el rellotge ni les còpies de Pocket contenen aquests 190 MB.

Per transcriure al mòbil les preguntes del canell, selecciona **Mode → Nota de veu** a **Assistent i veu** i després **Transcripció · OpenClaw → Baixa i activa**. Si ja tens el model, toca **Activa**. Pocket envia únicament el text al xat de l’agent. [Què passa si el rellotge treballa sol per Wi-Fi](openclaw-node.md#idiomes-i-transcripció).

### Xat continu al canell · des de la beta 19

Quan deixes anar el nom de la mascota a l’esfera o la mascota dins d’**Assistent**, la Mica obre el xat. Hi veuràs la pregunta i la resposta tan bon punt arribin, encara que la veu continuï sonant. Toca **Parla** per continuar. **Atura la veu** interromp l’àudio i deixa el text visible.

| Vista de l’assistent | Resposta amb veu | Pregunta següent |
|---|---|---|
| ![Tria Xat continu](previews/chat-options.png) | ![Text disponible mentre sona la veu](previews/chat-playback.png) | ![Dos torns amb el mateix agent](previews/chat-thread.png) |

Toca l’engranatge de dalt i tria **Xat continu → Fet** per veure el fil o **Últim torn** per veure només la pregunta i la resposta més recents. Si hi ha torns anteriors, toca **Xat** a dalt a l’esquerra per recuperar-los. També pots triar la vista des d’**Ajustos → Historial del xat**. [Com funciona el xat al rellotge](openclaw-node.md#xat-continu-al-canell).

### Millores de la beta 18

- **[Agents i mascotes](openclaw-node.md#agents-i-perfils)** permet triar fins a tres agents del mateix servidor. A **Xat → ⋯ → Agents i mascotes**, toca **Afegeix un agent** per obrir la llista. Pots reservar el tercer perfil per a un altre assistent de Pocket.
- **[Taller → Mascotes](taller.md#porta-la-al-canell)** mostra a qui assignes la mascota. El rellotge en conserva fins a tres de diferents. Substituir-ne una manté les altres dues.
- **[Xat continu](openclaw-node.md#escriu-des-del-mòbil)** mostra els missatges seguits. Pots veure només l’última pregunta i resposta si ho prefereixes. Quan OpenClaw informa del que està fent, veuràs la tasca al mòbil i al canell. A Pocket, desplega **Activitat de l’agent** sota la resposta per consultar els passos.

### Millores de la beta 17

- **Bluetooth.** Si encara no tens connexió, toca **Ajuda amb el PIN i l’enllaç**. Si ja havies vinculat la Mica, prova **Reconnecta** abans d’esborrar cap enllaç. A **Ja estava vinculada** trobaràs els passos per [recuperar la connexió](#si-no-surt-el-pin-o-la-connexió-queda-a-mitges).
- **Panell web.** Quan el PIN és incorrecte, el panell indica quants intents et queden. Al cinquè error, la Mica tanca la xarxa temporal. Prem **Obre** per generar un altre PIN o **Bluetooth** per tornar a Pocket.
- **Estabilitat.** El rellotge reserva més memòria per tancar el panell i les connexions de xarxa, també quan cancel·les una instal·lació i tornes al catàleg.

### Millores de la beta 16

- **El micròfon al canell.** Espera **Escoltant** abans de parlar. Al costat de la mascota veuràs el nivell d’àudio i els segons que queden fins a l’enviament automàtic. Si hi ha una transferència en curs, espera que acabi i torna a tocar **Parla**.
- **Últim intent.** A **Rellotge → Assistent i veu** pots comprovar si l’àudio ha arribat al mòbil i si Pocket té resposta. Si falla, toca **Obre el diagnòstic** per [localitzar el problema](diagnostic.md#si-prems-la-mascota-i-no-et-sent).
- **Text gran.** Pocket dona més espai a les pestanyes llargues. En pantalles petites, la portada reserva l’espai de la il·lustració per als botons d’USB i OTA.

### Millores de la beta 15

- **Dues maneres de parlar.** A l’esfera de la mascota, mantén premut el nom i deixa’l anar per enviar la pregunta. Si prefereixes tenir la mà lliure, toca un cop la icona del micròfon, espera **Escoltant** i toca **Envia** al final. La creu cancel·la el torn. Un toc curt al nom obre la conversa.
- **Xat de Pocket.** Canvia d’agent a la capçalera. Cada agent manté el seu esborrany i les seves respostes. Pots girar el telèfon mentre escrius. Toca el micròfon per dictar i revisar el text o per parlar i enviar-lo directament.
- **[Envia contingut per USB](cataleg.md#envia-per-cable).** Quan Android detecta el cable, pots obrir el catàleg directament des de **Rellotge**. Des de la beta 15 pots mantenir l’enllaç amb Pocket si està lliure.
- **Perfil del mòbil.** Si l’assistent triat depèn del telèfon i no hi ha connexió, la Mica et deixa tornar al primer agent d’OpenClaw. Tria’l abans de parlar.

| Connectes un cable de dades | Hi ha una OTA disponible | Tries els agents | Continues el xat |
|---|---|---|---|
| ![Envia contingut per USB](previews/pocket-usb.png) | ![Comprova la versió inclosa](previews/pocket-ota.png) | ![Edita els perfils](previews/pocket-agents.png) | ![Conversa i canvi d’agent](previews/pocket-chat.png) |

### Millores de la beta 14

- **Parla des de l’inici.** A l’esfera de la mascota, mantén premut el botó amb el nom i el micròfon. Espera que digui **Escoltant**, parla i deixa’l anar. Continua amb el micròfon del xat. El botó del perfil permet canviar d’agent.
- **[Agents i mascotes](openclaw-node.md#agents-i-perfils).** Pots combinar agents del mateix servidor amb un assistent de Pocket. A la Mica, toca una mascota lateral per canviar de perfil abans de parlar.
- **[Historial del xat](openclaw-node.md#historial-al-rellotge).** Per defecte el text dura fins que reiniciïs. A **Ajustos → Historial del xat** del rellotge pots conservar-lo o esborrar-lo.
- **[Contingut per USB](cataleg.md#envia-per-cable).** Connecta el mòbil a la Mica, obre el Catàleg o el Taller i toca **USB**. Les transferències per Bluetooth també envien més dades entre confirmacions.
- **Desbloqueig.** En acabar el patró, la Mica inicia la verificació de seguida. Es mantenen la comprovació del codi i els temps d’espera després d’intents incorrectes.

### Millores de la beta 13

- **[Veu amb OpenClaw](openclaw-node.md#parla-des-del-canell)** permet triar entre nota amb resposta escrita, Realtime, dictat Talk i dictat local d’Android. La tria es desa al rellotge. Pots canviar-la des del mòbil o des d’**Ajustos → Node OpenClaw → Veu** a la Mica.
- La captura pot començar encara que l’altaveu no estigui disponible. A **[Diagnòstic i registres](diagnostic.md)** veuràs per separat si ha arrencat el micròfon, si Pocket ha rebut l’àudio i si el servidor ha acceptat la nota.

### Millores de la beta 12

- **[Wi-Fi amb USB](connexions.md#pocket-a-la-wi-fi-de-casa)** manté la Wi-Fi mentre el rellotge està endollat i ha arribat al nivell que tries. Ve desactivada. La primera vegada, vincula el mòbil per Bluetooth i autoritza’l a **Rellotge → Wi-Fi amb USB**.
- A **Xarxes de la Mica**, marca una xarxa protegida com a **Casa** o **De confiança**. Les altres continuen amb **Només internet**. Mira la icona al costat de **Connectada** per saber si estàs utilitzant Wi-Fi o Bluetooth.

### Millores de la beta 11

- **[Assistent i veu](openclaw-node.md#recupera-el-xat-del-mateix-node)** separa la vinculació del node, l’accés al xat, el dictat i el permís del canell. Pots provar Talk sense gravar.
- **[Pantalla i bateria](gestos.md#càrrega-i-pantalla)** mostra la càrrega a l’esfera i permet apagar la pantalla amb el palmell o dos dits.
- **[Notes de veu](#notes-de-veu)** permet escoltar una còpia al mòbil i navegar per l’àudio. Al rellotge també pots regular el volum mentre escoltes una nota.

## Còpies, OTA i formatatge

A **Rellotge**, sota **Sistema**, trobaràs les dues eines. **Còpies i restauració** crea perfils JSON o còpies completes, permet xifrar-les i obre el diàleg de compartir d’Android. Quan recuperis una còpia pots triar els ajustos i els fitxers un a un.

**Actualització i formatatge** reuneix l’OTA per l’enllaç de Pocket, les indicacions per Wi-Fi, l’actualització per cable i el formatatge. Amb la beta 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 o 19 del rellotge, tria **Actualitza per OTA → Comprova la versió inclosa → Envia per Bluetooth**. Si tens la beta 7 o una versió anterior a la Mica, fes servir el cable una vegada per habilitar l’OTA de Pocket i les còpies del rellotge. [Guia pas a pas](pocket-copies-ota.md).

## Actualitza amb un cable des d’Android

Aquesta beta és per a la **Waveshare ESP32-S3 Touch AMOLED 1.75C de 32 MB**. El protocol s’ha provat amb la ROM de l’ESP32-S3 a QEMU. La connexió USB física amb un telèfon queda pendent de validar.

1. Acaba les gravacions i les transferències. Carrega el mòbil i el rellotge. Conserva una còpia dels fitxers importants.
2. Connecta la placa amb un **cable USB de dades**. El telèfon ha de fer d’amfitrió USB. Activa OTG si el mòbil ho demana.
3. Obre **Rellotge → Actualització i formatatge → Actualitza per USB**. El firmware **micaOS 0.9.0-rc15 · beta 20** està inclòs a l’APK i funciona sense internet ni Bluetooth.
4. Si vols actualitzar i mantenir les dades, deixa seleccionat **Actualitza i conserva les dades**. Toca **Comprova el cable**, accepta l’accés USB i confirma amb **Instal·la**. Espera que arrenqui el rellotge i deixa’l engegat almenys 15 segons. A **Ajustos → Sistema** veuràs **beta 20**.
5. Si el port no apareix, comprova el cable i el mode OTG. Amb la placa apagada, mantén premut **BOOT** mentre connectes el cable. Deixa anar BOOT quan aparegui el port i torna-ho a provar.

El mòbil verifica el model de xip, la capacitat, el carregador i les particions. Escriu a la partició d’aplicació inactiva i compara el resultat abans de seleccionar-la per a l’arrencada. Si el primer inici falla, el carregador pot recuperar la versió anterior.

**Altres opcions d’instal·lació** permet triar un fitxer `.mica` amb la signatura de publicació de micaOS. Treu el patró al rellotge abans de tornar a una versió que només admeti PIN. L’opció de primera instal·lació és exclusiva de plaques esborrades. Si encara tens el sistema de fàbrica o un mapa de particions diferent, fes la còpia i la primera instal·lació amb l’ordinador.

## Formata el rellotge

**El format és irreversible.** Esborra les gravacions i la música, les apps i els ajustos locals, les xarxes Wi-Fi, els enllaços Bluetooth i el PIN o patró. Conserva micaOS i les còpies que tinguis al mòbil o al núvol. Desa primer els fitxers importants.

### Des del rellotge

Amb la **beta 20** instal·lada, ves al final d’**Ajustos → Formata**. Acaba les gravacions i les transferències. Connecta l’USB o carrega la bateria almenys fins al 35 %. Toca **Continua** o verifica el PIN o patró actual. Mantén premut **Mantén 3 s** fins que la barra s’ompli. Si deixes anar el dit abans, encara pots cancel·lar. El rellotge conserva el sistema instal·lat.

| Avís | Confirmació | Progrés |
|---|---|---|
| ![Dades que es perdran](previews/format-ca.png) | ![Pulsació de tres segons](previews/format-hold.png) | ![Progrés del format](previews/format-progress.png) |

### Des del mòbil amb un cable USB

A **Rellotge → Actualització i formatatge → Opcions de formatatge**, fes una còpia i tria **Obre el formatatge USB**. Comprova que estigui marcada l’opció **Instal·la i formata el rellotge**. Toca **Comprova el cable**, accepta el permís USB, escriu **ESBORRA** i prem **Formata**. Pots tornar a instal·lar la mateixa versió. Només s’ofereix amb el firmware inclòs. Si cancel·les, es torna a marcar l’opció que conserva les dades.

[Veure la confirmació d’Android](previews/pocket-format-android.png)

La verificació al mòbil indica que el sistema s’ha escrit. El rellotge encara l’ha de validar abans de començar a esborrar. **Mantén-lo connectat fins que vegis «Rellotge formatat» i torni a aparèixer l’esfera.** Si s’interromp el format, connecta el rellotge a l’alimentació i deixa que acabi. Si no has vist la confirmació, comprova l’estat del rellotge abans de repetir l’operació.

Després del format, torna a configurar la Mica i vincula-la si vols utilitzar Bluetooth. Si el telèfon conserva l’enllaç antic i no connecta, oblida la Mica als ajustos Bluetooth d’Android abans de tornar-la a vincular.

## Configura el rellotge des de la butxaca

| Enllaç autoritzat | Patró de desbloqueig |
|---|---|
| ![Bluetooth permanent](previews/bluetooth-pocket.png) | ![Patró de nou punts](previews/pattern.png) |

- **Connexió habitual.** Obre **Bluetooth → Mostra el PIN Bluetooth** al rellotge i **Connecta per Bluetooth** a l’app. Escriu les sis xifres si Android les demana. El rellotge recordarà el darrer mòbil vinculat i en arrencar el buscarà durant tres minuts en el mode **Quan calgui**. Si tries una prioritat automàtica, el seguirà esperant mentre estigui vinculat. Obre l’app per recuperar la connexió.
- **Sempre connectada.** Activa l’interruptor homònim a l’app i permet les notificacions. Al rellotge connectat, toca **Bluetooth → Sempre actiu → Autoritza**. La notificació d’Android permet aturar l’enllaç. Aquest mode consumeix més bateria. Amb el rellotge bloquejat podràs canviar l’esfera, la pantalla, els gestos i el volum des del mòbil autoritzat. Les notes tenen permisos propis.
- **Repòs sense llum.** A l’app tria **Pantalla i repòs → Apagada**. També ho pots fer a **Ajustos → Pantalla** al rellotge. Prem **BOOT** per despertar-lo. La gravació activa conserva l’indicador de privacitat.
- **Patró.** Al rellotge, obre **Ajustos → Bloqueig → Crea un patró**. Uneix un mínim de quatre punts i repeteix el dibuix. Si ja hi ha un PIN, treu-lo primer amb el codi actual. Prem **BOOT** una vegada per obrir el patró. En versions anteriors, mantén premut **PWR**. Si oblides el patró caldrà esborrar les dades locals.
- **Sense mòbil vinculat.** Obre **Apps → Panell web** o **Bluetooth → Wi-Fi · Codi QR** amb Bluetooth desconnectat. El primer QR connecta el mòbil a la xarxa del rellotge. Toca el QR per veure el segon i el PIN del panell. També pots obrir [el panell local](http://192.168.4.1/). Per compartir internet del mòbil, activa un punt d’accés de 2,4 GHz i tria’l a **Ajustos → Wi-Fi**.

## Activa la pantalla i tria quan es bloqueja

Amb la **beta 20**, prem **BOOT** una vegada per activar la Mica. Si ja està bloquejada hi veuràs el PIN o el patró. Si no tens codi, s’obre directament.

| Pantalla | Espera abans del codi | Apagada |
|---|---|---|
| ![Repòs amb pantalla apagada i gest actiu](previews/raise-ca.png) | ![Tria entre sis terminis](previews/delay-options-ca.png) | ![Menú amb el control lliscant i dues dreceres](previews/power-menu.png) |

- **Aixeca per activar** ve activat. A la Mica, obre **Ajustos → Pantalla**. A Pocket, obre **Rellotge → Pantalla i repòs**. Desactiva el gest si la portes a la butxaca. Funciona amb el rellotge atenuat o la pantalla apagada. L’estalvi de bateria el posa en pausa.
- Deixa la Mica quieta un parell de segons. Aixeca-la, gira la pantalla cap a tu i atura el moviment un instant. Si està bloquejada, veuràs l’hora i un cadenat. El gest no allarga el temps disponible per entrar sense codi.
- Si tens PIN o patró, a la Mica obre **Ajustos → Bloqueig → Bloqueja en repòs**. Tria **Immediat** (valor inicial) o **5, 10, 15, 20 o 30 minuts**. El temps comença quan la pantalla entra sola en repòs. Fins que s’acabi, qualsevol persona pot obrir la Mica. El bloqueig manual i el reinici sempre demanen el codi. Pocket mostra el termini, que només es pot canviar al rellotge.
- Per apagar amb la Mica encesa, **mantén premuts BOOT i PWR alhora** i deixa’ls anar quan aparegui el menú. També pots tocar el botó vermell del panell de dreceres. Llisca cap a la dreta per apagar. Amb el rellotge desbloquejat també pots tocar **Bloqueja** o **Bluetooth**.

## El Taller des del Mac

El Taller de [Mica Web](mica-web.md) comparteix l’editor i els paquets amb Pocket. Pots provar les apps en una Mica virtual i connectar el dispositiu real al navegador per Bluetooth. Desconnecta Pocket abans de passar al navegador i allibera l’enllaç del navegador abans de tornar al mòbil. Per a l’agenda i les notificacions del mòbil en segon pla segueix els passos de Pocket.

## Enllaça el rellotge

1. Activa Bluetooth al telèfon o al Mac. Al rellotge surt del panell web, d’Òrbita i de qualsevol conversa per Wi-Fi. Obre **Apps → Bluetooth → Mostra el PIN Bluetooth**. A les versions anteriors, toca **Connecta**, sota **Configura per Wi-Fi**.
2. A Pocket, cerca la Mica i tria el dispositiu. Accepta el permís de dispositius pròxims. Quan el sistema ho demani, introdueix les sis xifres que mostra el rellotge. Aquest codi és independent del PIN de pantalla i del panell web.
3. Amb la connexió establerta comprova l’hora. Canvia el color o el nom a Pocket i espera el retorn de la Mica. Si falla l’enllaç, desconnecta els altres telèfons que el puguin estar utilitzant. Si has restaurat o reiniciat les dades del rellotge, oblida l’antic enllaç als ajustos del sistema i torna’l a crear.
4. Activa només les funcions que faràs servir. Mantén Pocket oberta durant les primeres proves. El sistema operatiu pot suspendre-la en segon pla. L’enllaç Bluetooth real encara s’ha de validar a la placa.

### Si no surt el PIN o la connexió queda a mitges

1. Desbloqueja la Mica i desconnecta qualsevol altra app que la faci servir. Si ets al QR del panell, toca **Bluetooth** a la part inferior. Des de l’esfera, llisca cap amunt des del centre per anar a **Apps → Bluetooth**.
2. Si Android ja té l’enllaç, tria **Reconnecta**. Amb un enllaç vigent pots entrar sense escriure cap PIN nou. Per a una vinculació nova, prem **Vincula** i mira també les notificacions d’Android.
3. Si l’enllaç falla, a Pocket obre **Ajuda amb el PIN i l’enllaç → Ja estava vinculada → Obre Bluetooth**. Oblida només **micaOS** al telèfon. Al rellotge obre **Bluetooth → Torna a vincular → Esborra i mostra el PIN**. En versions anteriors toca **Oblida dispositius → Confirma → Connecta**. Aquesta acció retira els enllaços Bluetooth del rellotge, desvincula les alarmes compartides i desactiva la configuració de còpies si inclou el mòbil. Les gravacions es conserven.
4. Torna a **Rellotge → Connecta per Bluetooth** i introdueix les sis xifres actuals del rellotge. Si fas servir les alarmes o les còpies automàtiques, torna a autoritzar-les. Pots fer tot això sense formatar.

<img src="previews/pocket-pin.png" width="270" alt="Ajuda del PIN Bluetooth a Pocket amb el botó Ja estava vinculada">

Amb lletra gran o en horitzontal, llisca el text cap amunt per veure l’acció de cada pas. **Tanca**, **Enrere** i **Cancel·la** es mantenen visibles a baix. Si gires el mòbil, Pocket conserva el pas de l’ajuda. Si el gires mentre et demana confirmar una Mica concreta, torna a tocar **Connecta per Bluetooth** per comprovar el dispositiu.

| Mostra el PIN | Recupera l’enllaç | Confirma el canvi |
|---|---|---|
| ![Entrada a Bluetooth](previews/bluetooth-start.png) | ![Torna a vincular mentre espera el mòbil](previews/bluetooth-return.png) | ![Avís abans de retirar els enllaços](previews/bluetooth-repair.png) |

## Prioritat de connexions

Amb la **beta 20** al rellotge, obre **Ajustos → Connexions** i tria **Bluetooth » Wi-Fi** per donar preferència al mòbil. L’ordre es desa al rellotge. Si vols que Android reprengui l’enllaç amb Pocket en segon pla, activa **Sempre connectada** a Pocket. Per configurar el rellotge bloquejat també cal acceptar **Sempre actiu** al canell. [Ordre invers, consum i límits de cada servei](connexions.md#tria-la-prioritat-al-rellotge).

## Xarxes Wi-Fi

Amb Pocket enllaçat, toca **Rellotge → Wi-Fi i punt d’accés → Xarxes de la Mica → Llegeix les xarxes**. Confirma la consulta a la Mica i veuràs els noms i l’estat de fins a cinc xarxes de 2,4 GHz. Utilitza les fletxes per establir la prioritat. Pots afegir-ne una, posar en pausa la connexió automàtica, canviar una clau o oblidar una xarxa. Acaba amb **Desa a la Mica** i accepta el canvi al canell. Les claus existents es queden al rellotge. Aquesta funció necessita micaOS RC12 o posterior.

Pocket utilitza el canal actiu per compartir dades amb la Mica. Per donar internet a la Mica, activa el punt d’accés Wi-Fi del mòbil o utilitza una xarxa coneguda. El punt d’accés funciona també amb Pocket tancat. [Connexions i Wi-Fi](connexions.md)

## Ordena l’inici

Amb la Mica connectada i desbloquejada, toca **Ordena l’inici** a la portada de Pocket. Prem **Afegeix**, tria **Esferes** o **Ginys** i arrossega un element al lloc que vulguis. Mou una pàgina pels sis punts o deixa-la anar a **Treu de l’inici**. Toca l’esfera que vols activar. Acaba amb **Sincronitza** i confirma-ho al canell. Necessites el firmware RC10 o posterior.

![L’editor compartit en una pantalla de mòbil amb Brisa seleccionada i canvis pendents a la prova virtual](previews/ordena-mobil.png)

Pocket comprova l’ordre que ha desat el rellotge. Si edites també des del canell, toca **Actualitza** per revisar els canvis. [Instruccions i alternatives a l’arrossegament](gestos.md).

## Catàleg i contingut instal·lat

A Android, ves a **Rellotge → Catàleg**. Pots explorar nou esferes, tres mascotes i catorze apps. Per obrir una app, una esfera o una mascota del mòbil, toca **Instal·la des d’un fitxer**. Connecta la Mica per Bluetooth per enviar-hi contingut. Obre **Instal·lats** per activar una altra esfera o desinstal·lar un element.

Amb la beta 20, al rellotge tens **Apps → Catàleg → Explora per Wi-Fi**. Pots instal·lar-hi contingut sense el mòbil. **Catàleg → Instal·lats** també permet desinstal·lar sense connexió. Revisa i confirma cada canvi a la Mica.

Consulta [com afegir o publicar un repositori](cataleg.md).

## Taller d’apps i mascotes

A Android pots importar [mascotes de ChatGPT Pets](taller.md#importa-una-mascota-de-chatgpt-pets) amb **Rellotge → Catàleg → Mascotes → Importa de ChatGPT Pets**. Tria el PNG o WebP transparent que conté tots els fotogrames. Sota la previsualització pots canviar entre **Píxel** i **Suau**. Per recuperar el detall d’una mascota que ja havies importat, torna a obrir el full original. Revisa els moviments, posa-li un nom i envia-la al rellotge o desa-la al mòbil. El fitxer original es llegeix en local.

Obre **Rellotge → Taller** per crear o editar. El [taller](taller.md) té dues pestanyes.

- **Mascotes** permet crear-ne una amb una descripció o una foto, editar-la, dibuixar a mà, importar animacions i exportar el fitxer animat. Pots desar fins a vuit mascotes. Per tenir-ne una a la portada del mòbil toca **A Pocket**. Per adoptar-la a la Mica, tria un perfil, toca **Assigna** i confirma el canvi al canell.
- **Esferes i apps** inclou quatre esferes i tres apps gràfiques de mostra. Crea un disseny o obre una font [MICA2](mica2.md). Toca **Edita les capes** per moure-les sobre la vista prèvia. **Revisa al catàleg** obre la fitxa per instal·lar el resultat.

A **Rellotge → Apps del rellotge** pots configurar [Casa](casa.md), gestionar Tasques i consultar l’espai. A **Inici, ginys i menú** pots ordenar les pàgines i [assignar les accions del botó BOOT](boto.md).

Amb **Crea-la en local** n’hi ha prou per començar. **Amb IA** només apareix si tens configurat un motor. Et demanarà permís per enviar-li la descripció. El resultat utilitza els mateixos píxels a Pocket i al canell.

## Pomodoro i Tasques

A **Catàleg → Apps**, pots instal·lar [Pomodoro i Tasques](pomodoro-tasques.md). Afegeix els ginys a **Inici, ginys i menú**. A **Tasques → Gestiona** confirma l’accés a la llista, edita-la i desa-la al canell. **Sincronitza amb CalDAV** permet comparar-la amb una subscripció de Calendari o triar un altre compte. La sincronització s’inicia quan tu la demanes.

## Alarmes compartides

1. Enllaça la Mica per Bluetooth. A Pocket obre **Alarmes compartides → Vincula les alarmes**. Comprova les sis xifres noves i toca **Vincula** al rellotge. Aquesta autorització és per a una sola instal·lació de Pocket.
2. A Android permet les notificacions. Si apareix l’avís d’alarmes exactes, prem **Obre els permisos d’Android** i habilita’ls per a Mica. A l’iPhone o el Mac tria una modalitat a **A Pocket** i accepta el permís corresponent. A Apple comença amb **Només al rellotge**.
3. Edita l’alarma diària o afegeix-ne una d’un sol ús. L’hora segueix la zona configurada a la Mica. El rellotge confirma cada canvi. Les alarmes d’un sol ús comparteixen sis places amb els recordatoris. Els textos dels recordatoris es queden al canell.
4. Si les dues còpies estan connectades, prem **Atura** o **+ 5 min** en qualsevol dels dos dispositius. Pots fer-ho amb la Mica bloquejada. Sense Bluetooth es manté l’última programació confirmada i cada dispositiu s’ha d’aturar per separat. En tornar a connectar, prevalen els horaris del rellotge.
5. Per retirar la còpia del mòbil toca **Desvincula les alarmes** a Pocket. També pots revocar l’autorització a **Rellotges → So**. Si ho fas al rellotge sense connexió, obre Pocket i torna a sincronitzar o desvincula-la també al mòbil.

![Aturada i ajornament en dues pantalles a la prova local](previews/alarmes.png)

### Com vols que sonin

| Dispositiu | Opcions |
|---|---|
| Mica | Campana, Albada, Pols o només pantalla. El control de volum és general. El [circuit de la 1.75C](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf) no documenta cap motor de vibració. |
| Android | Tria el to del sistema, so i vibració, només so, només vibració, avís visual o només al rellotge. El so depèn del volum d’alarmes d’Android. La vibració requereix un mòbil compatible. Per sincronitzar amb la pantalla apagada activa **Mantén l’enllaç en segon pla**. |
| iPhone | Amb iOS 26 o posterior, **Alarma de l’iPhone** utilitza [AlarmKit](https://developer.apple.com/documentation/alarmkit/alarmmanager). L’app Rellotge d’Apple manté les seves alarmes independents. |
| iPhone i Mac | Els avisos locals poden ser visuals o amb so i respecten la configuració de concentració del sistema. La programació anticipada cobreix catorze dies i es renova en obrir l’app i en sincronitzar. La vibració la gestiona el sistema. |

Prova el so i l’aturada en els dos sentits abans de confiar-hi. Una alarma no sonarà si l’aparell està apagat. La suspensió de Pocket, els permisos, el volum a zero i una gravació en curs poden impedir que se senti o s’aturi a l’altre dispositiu.

### Si ja fas servir una altra app de rellotge a Android

Programa-hi una alarma anterior a la propera de Pocket. A **Alarmes compartides → Altres alarmes d’Android**, prem **Tria l’app de la propera alarma**. Accepta l’accés d’Android a les notificacions si vols compartir-la. Revisa l’identificador de l’app i l’hora. Toca **Comparteix**. Pot funcionar encara que hagis desactivat les notificacions del mòbil al canell.

Android exposa [la propera alarma del sistema](https://developer.android.com/reference/android/app/AlarmManager.AlarmClockInfo). La Mica mostra l’hora a **Rellotges** mentre està connectada. Quan arriba la notificació compatible d’aquella app, veuràs **Atura-les** si hi ha una única acció d’aturada reconeguda i segura. El rellotge espera que l’app retiri l’avís. Si la notificació no és compatible, pot caldre gestionar l’alarma directament al mòbil. Pocket no canvia la programació d’altres apps.

### Prova sense maquinari

Obre `Prova-micaOS.html`, prem **Connecta → Mica Pocket** i introdueix les sis xifres de l’esfera. Tria **Alarmes → Prova-les**, vincula les alarmes, prem **Un cop** i després **Avança a l’alarma**. Prova **+ 5 min** al rellotge i **Atura** al telèfon. La prova és visual i no canvia les teves alarmes reals.

## Agenda del telèfon i notificacions al canell

1. A **Calendari i agenda**, prem **Tria calendaris**. Autoritza l’accés i marca només els calendaris que vols veure. A **Obre Calendari · iCal i CalDAV** pots afegir subscripcions i combinar-les amb el calendari del sistema. [Guia del Calendari](calendari.md).
2. Tria **Sincronitza automàticament amb aquesta Mica** per actualitzar l’agenda en connectar, quan es modifiqui una cita i quan desbloquegis la Mica. Pocket també la revisa cada deu minuts mentre el sistema li permet executar-se. Per enviar-la puntualment pots prémer **Sincronitza ara**.
3. Amb **Avís al canell**, tria 5, 10, 15 o 30 minuts abans, o deixa **Cap avís**. L’avís visual requereix que el rellotge continuï connectat i desbloquejat. Respecta **No molestis** i no apareix per als actes de tot el dia. Si canvia l’hora, es torna a calcular. Toca l’avís a l’esfera per veure la cita.
4. Desa la selecció i obre **Apps → Calendari** al canell. Hi caben **96 cites** de 90 dies amb hora, títol, color i lloc opcional. **Avui** en mostra deu de les pròximes 24 hores. Toca la cita i prem **Nota de reunió** per preparar la gravadora. El micròfon s’activa quan inicies la nota. **Retira l’agenda de la Mica** atura l’enviament automàtic i buida l’agenda del rellotge.

![Calendaris de prova i hora de la trobada al canell](previews/companion-sync.png)

**Prova sense placa.** Obre `Prova-micaOS.html` i prem **Connecta → Mica Pocket**. Escriu les sis xifres de l’esfera. Selecciona **Feina**, **Sincronització automàtica** i **Avisa’m 10 min abans**. Mou la reunió i comprova que canvia l’hora. Prem **Avança a l’avís** i toca’l al rellotge. Els calendaris i les notificacions d’aquesta prova són ficticis.

![Telèfon de mostra amb l’agenda sincronitzada i l’avís de reunió configurat](previews/demo-cue.png)

### Prepara una cita amb la veu

Prova «Afegeix un acte per demà a dos quarts de nou, Reunió amb la Júlia». La proposta ha de dir **08:30** i la data de demà. Una hora ambigua, passada o inexistent queda pendent de revisió manual. Comprova la zona horària del mòbil.

Acceptar la proposta al canell crea un esborrany a Pocket. Revisa’l al mòbil abans de desar-lo al calendari.

- A Android, obre **Mica**, tria l’esborrany i prem **Revisa la cita al calendari**. Confirma la creació a l’editor del sistema. També pots exportar un fitxer ICS i importar-lo al calendari que vulguis. Tria una de les dues vies per evitar duplicats. Elimina l’esborrany quan acabis.
- A iPhone o macOS, obre **Dia → Cita pendent**, revisa títol, dia i hora i prem **Desa la cita al calendari**. Si tens més d’una proposta, obre **Altres esborranys**.
- El fitxer ICS i la proposta d’Apple són de trenta minuts amb un avís deu minuts abans. Si també actives un avís del rellotge i les notificacions del calendari, pots rebre avisos duplicats. L’avís de la Mica es pot desactivar amb **Cap avís**.

### Notificacions i connexió en segon pla

A la Mica, llisca avall des de l’esfera i toca **Notificacions**. Per accedir-hi directament, tria **Inici, ginys i menú → Menú → Gestos de l’esfera** a Pocket. [Guia de gestos](gestos.md).

- **Android.** Obre **Rellotge → Notificacions del mòbil → Tria aplicacions** i desa la selecció. Dona accés a Android i prem **Envia les notificacions a aquesta Mica**. Amb la beta 20 al canell pots activar el text, veure imatges, respondre, retirar una notificació o esborrar-les totes. Per mantenir l’enllaç en segon pla activa **Sempre connectada**. [Configuració i límits de les notificacions](notificacions.md).
- **iPhone.** Permet compartir les notificacions del sistema als ajustos de Bluetooth de l’iPhone. A Pocket, tria les aplicacions, activa **Comparteix amb aquesta Mica** i escull si vols previsualitzacions i rebuig de trucades. El rellotge demana les notificacions a iOS per ANCS. Per rebutjar una trucada cal que iOS ofereixi l’acció. En segon pla, iOS decideix quan activa l’app. Cal comprovar-ho en un iPhone real.
- **macOS.** El client admet veu, notes, agenda i personalització. No reenvia les notificacions de les altres aplicacions.
- **Una Mica diferent.** Revisa els permisos de calendari automàtic, notificacions i veu quan canviïs de dispositiu. Cada autorització identifica el rellotge que tens connectat.

### Temps

Autoritza la previsió del lloc configurat a la Mica. Es fan servir les coordenades desades al rellotge per consultar [Open-Meteo](https://open-meteo.com/). No cal accés al GPS. La Mica deixa de mostrar les hores que ja han passat. La previsió necessita accés a internet des del telèfon o una connexió Wi-Fi de la placa.

## Veu i conversa

A **Rellotge → Assistent i veu** veuràs per separat el proveïdor, el sistema de dictat i l’autorització d’aquesta Mica. Prova primer una pregunta escrita i, quan funcioni, mantén premuda la mascota al rellotge. Si es bloqueja un torn per manca d’autorització, toca **Llegeix** al canell o toca el missatge a Pocket.

**OpenClaw en un VPS.** A Android, obre **Rellotge → Assistent i veu → Configura OpenClaw com a node**. Escaneja el QR temporal o enganxa el codi i toca **Envia al rellotge**. Quan la Mica mostri el domini, comprova’l i toca **Vincula**. Si tens el firmware beta 9, obre primer **Ajustos → Node OpenClaw** al rellotge. La [guia de vinculació](openclaw-node.md) explica com fer-ho amb un sol node per Bluetooth i Wi-Fi, quan activar la veu i com comprovar que funciona sense el mòbil. El botó **Vincula el pont** serveix per al sistema Mica Pont amb una invitació en fitxer.

**Si el xat escrit ja funciona**, ves a **Rellotge → Assistent i veu → Mode → Nota de veu · resposta escrita**. Confirma la tria i activa la veu en aquesta Mica. Si utilitzes **Transcripció · OpenClaw**, el servidor ha de poder transcriure fitxers d’àudio. També pots [transcriure al mòbil amb Whisper](#idiomes-de-veu). Consulta [els quatre modes](openclaw-node.md#parla-des-del-canell) per triar qui rep l’àudio i com torna la resposta.

Per [parlar amb el mòbil bloquejat](#parla-amb-la-mica-amb-el-mòbil-bloquejat), activa **Sempre connectada** i mantén la notificació de connexió.

Per utilitzar el dictat local, tria l’idioma i instal·la el reconeixement de veu local. Accepta el permís de micròfon quan te’l demani Android. Si el servei no admet àudio extern, pots enviar una nota de veu a OpenClaw, utilitzar el [pont amb Whisper](openclaw.md) o continuar amb el xat escrit.

A **Ajustos**, escull el proveïdor, el model i, quan calgui, la URL i la clau. Les credencials es guarden al dispositiu. Per a Apple Intelligence cal un equip i un idioma compatibles amb el model local i la funció activada. Si tries OpenClaw per HTTPS, necessites l’API de conversa activada i protegida en una xarxa privada. La clau de la passarel·la té permisos amplis. Per limitar permisos i revocar el dispositiu de forma independent, és preferible vincular la Mica com a node o utilitzar l’enllaç d’agent del pont.

- A **Xat** o **Conversa**, escriu o parla i envia la pregunta. Abans d’afegir una compra o guardar un record, revisa i accepta la proposta. Pots editar la memòria i decidir si vols incloure-la a les preguntes.
- Per parlar des del canell, activa **Activa la veu en aquesta Mica** a Android o **Envia el dictat d’aquesta Mica a l’assistent** a Apple i desa els ajustos. Obre **Assistent**, mantén premut per parlar i deixa anar abans de quinze segons. Espera la resposta. Amb Pocket per a Android i la beta 20, la nota de veu i la resposta apareixen juntes al xat. Toca **Parla** per continuar. Si l’ordre requereix una confirmació, la veuràs al rellotge.
- Prova «Afegeix llet a la llista de la compra» i després «Què tinc a la llista de la compra?». La llista es manté al dispositiu que ha processat l’ordre. Un recordatori sense hora queda a la llista. Els avisos amb compte enrere del rellotge necessiten l’hora configurada i la teva confirmació al canell.
- Pregunta «Quina és la pròxima cita?» o «Què tinc ara mateix?». Pocket llegeix l’última agenda confirmada. La cerca de cita actual o següent omet els actes de tot el dia. El lloc només es llegeix si el comparteixes. També pots preguntar per l’hora, el dia, la bateria i la previsió disponibles a la Mica.
- Si canvies de destí de la conversa, comprova el proveïdor abans d’enviar el missatge següent. El pont, el telèfon i l’agent tenen memòries separades.

### Vincula el pont de casa al mòbil

Amb el rellotge per Bluetooth, Pocket pot fer arribar la conversa al mateix OpenClaw que fas servir per Wi-Fi. També s’admeten els models locals d’Ollama i Apple Intelligence del pont. Cal que el telèfon pugui arribar a l’ordinador a través de la xarxa privada.

1. Al panell de l’ordinador configura una adreça local accessible des del telèfon. Inicia el pont. A **Enllaça el telèfon amb Mica Pocket**, descarrega la invitació `mica-pocket.json`. Transfereix-la en privat al telèfon. És vàlida per a un sol ús durant deu minuts.
2. A **Ajustos → Vincula el pont**, tria el fitxer. Comprova l’adreça, el model o sessió i els **16 dígits de l’empremta** amb el que mostra l’ordinador. Si no coincideixen, cancel·la. En vincular se substitueix l’assistent i cal reactivar expressament la memòria compartida i la veu del canell. Elimina la invitació de totes dues bandes.
3. Amb **OpenClaw · Realtime Talk**, prova una pregunta de veu. Amb la resta de perfils, prova una pregunta escrita. Si has triat un perfil de dictat local i el telèfon no disposa de dictat local adequat, pots activar **Envia la veu del canell a Whisper del meu pont** i desar. Cada pregunta del canell envia fins a 15 segons d’àudio al pont. El text torna a Pocket, que comprova les ordres locals abans de consultar el model. Les notes llargues no s’envien per aquesta opció.
4. Al panell de l’ordinador pots revocar l’accés del telèfon. Cada perfil admet un telèfon autoritzat alhora. L’enllaç directe entre el rellotge i el pont té una credencial pròpia.

| Revisa l’empremta | Accés activat | Pregunta de prova |
|---|---|---|
| ![Confirmació de la invitació](previews/phone-relay-authorization.png) | ![Configuració amb veu opcional](previews/phone-relay-authorized.png) | ![Resposta al telèfon](previews/phone-relay-response-format.png) |

### Resposta de veu o text amb OpenClaw Realtime

A Pocket, autoritza la veu **només per al rellotge connectat**. Tria **Resposta parlada i escrita** a Android o **Veu i text** a Apple si vols sentir l’àudio del proveïdor. Desactiva la resposta parlada o tria **Només text** per llegir-la. Al rellotge, toca **Bluetooth · Veu** i tria **Text** per forçar el silenci fins i tot si Pocket ha autoritzat la veu.

- Mantén premuda la mascota o el botó BOOT per parlar. En deixar-lo anar, Pocket envia la pregunta de fins a 15 segons al pont. El micròfon del telèfon no s’activa per escoltar el rellotge. Per provar-ho des del mateix telèfon, a **Xat** prem **Parla** i concedeix permís de micròfon. La pregunta s’envia en tocar **Envia** o quan s’esgota el temps, 25 segons a Android i 24 a Apple.
- El pont transmet la veu a OpenClaw Realtime i torna la transcripció i, si escau, l’àudio del servei. Pocket limita l’àudio de resposta a 32 segons. Si s’escurça, llegeix la resta al xat. Per escriure preguntes, tria el perfil d’agent amb veu local.
- Les ordres locals, les cerques al telèfon i l’edició de mascotes amb un model de text requereixen un perfil compatible amb text. Amb Realtime, l’agent treballa amb les eines i els permisos del teu OpenClaw. Si es talla la connexió, comprova si s’ha fet l’acció abans de repetir-la.
- Sense telèfon, vincula també la Mica al pont per USB. Toca la pastilla de connexió de l’assistent i tria **Canvia a Wi-Fi**. Revisa la xarxa i l’avís de consum. Quan pengis, la Mica intentarà recuperar l’enllaç Bluetooth si l’havies activat.

Les captures corresponen a un emulador amb una adreça i un certificat de prova. Si tries OpenClaw, el telèfon i el rellotge poden compartir la mateixa sessió, l’historial i les eines que hi has autoritzat. Consulta [Veu i OpenClaw](openclaw.md).

## Notes de veu

Al rellotge, obre una gravació i toca el botó verd de reproducció. Pots pujar o baixar el volum, avançar o retrocedir 15 segons i aturar l’àudio. Si no se sent, mira si el volum és a zero o si la Mica avisa de manca de senyal o d’un error de sortida. Pots [recollir un diagnòstic](diagnostic.md) sense compartir l’àudio.

A Pocket, obre la nota i toca **Escolta**. La còpia s’obre en pausa. Per anar a un punt concret arrossega la barra. Per canviar el volum multimèdia fes servir els botons del telèfon. Comprova també si Android envia el so a uns auriculars.

![Controls de reproducció d’una nota al canell](previews/playback.png)

A Android, a **Notes → Còpies d’àudio**, pots activar la recepció automàtica de les gravacions del canell. Activa **Mantén l’enllaç en segon pla** si vols continuar quan apaguis la pantalla del telèfon. També pots activar [WebDAV i l’alliberament d’espai](copies-audio.md).

1. Grava al mòbil o a l’ordinador des de **Notes**. Afegeix marques mentre parles i atura la gravació. A Android, permet les notificacions per veure els controls en segon pla. La durada màxima de captura a Pocket és de dues hores, condicionada per l’espai disponible. En reobrir l’app s’intenta recuperar la part llegible d’una nota interrompuda.
2. Per importar des de la placa, obre **Bluetooth → Comparteix les notes** al rellotge. Demana la llista des de Pocket i tria la nota. Desbloqueja la pantalla i repeteix l’autorització si caduquen els deu minuts. Per a fitxers llargs utilitza **Panell web**, descarrega l’Ogg o el WAV i importa’l a Pocket.
3. Reprodueix l’àudio i revisa les marques. A Android, toca [Transcripció](#idiomes-de-veu) i tria **Transcriu amb Android** o **Transcriu amb Whisper**. Revisa el text i corregeix noms o paraules abans de fer consultes.
4. Demana un resum o tria fins a quatre transcripcions per fer-hi una pregunta. El resum passa pel text per parts. Per a les preguntes es busquen localment els fragments més relacionats. Revisa el destí i el nombre de peticions abans d’acceptar. Fes servir les referències per comprovar les respostes contra la font original. Una transcripció incompleta o una pregunta molt genèrica poden deixar fragments fora.
5. Esborrar una còpia del telèfon no esborra l’original del rellotge ni les còpies que hagis exportat.

### Cerca privada per veu

Obre una nota transcrita, marca **Inclou la nota en les cerques per veu** i desa. Pregunta «Busca a les meves notes la biblioteca». Pocket cerca paraules al text autoritzat i retorna un fragment literal amb l’accés a l’original. Aquesta consulta local no passa pel model de conversa. Desactiva l’opció per retirar una nota. L’autorització és independent a Pocket i al pont.

## Mica en 3D i Apple Watch

- A iPhone o Mac, obre **Parla amb la Mica en 3D**. Gira la figura i fes zoom. Mantén premut per parlar i llisca cap amunt si vols descartar l’àudio. En un iPhone compatible, toca **A la taula**, concedeix accés a la càmera i toca una superfície horitzontal per situar-hi la figura. Prem **Sense càmera** per sortir de la realitat augmentada.
- Amb un Apple Watch amb watchOS 10 o posterior, compila **MicaWrist** i envia l’aparença des de **Mica a l’Apple Watch**. Només se sincronitzen el nom, el color, l’estil, l’idioma i l’esfera. Al rellotge, toca o acarona la Mica, gira la corona o mantén premut per editar-la. Amb HealthKit habilitat pots permetre que el son recent influeixi en l’animació. Les dades de son es processen a l’Apple Watch. Aquesta aplicació mostra el personatge i l’hora. La gravadora i el terminal de veu del firmware corresponen a la Waveshare.

![Model de RealityKit en un Mac, amb la càmera desactivada](previews/scene-s-0.png)

![Vistes de la interfície de rellotge renderitzades a macOS](previews/apple-wrist-sm.png)

Les imatges s’han generat al Mac amb el codi de la interfície. Queden pendents les proves amb ARKit en un iPhone i amb l’aplicació en un Apple Watch real.

Consulta la [guia de privacitat](privacitat.md) abans de sincronitzar dades sensibles.
