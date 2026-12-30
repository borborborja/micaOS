# Bluetooth de Pocket en un Android buit

Aquesta prova arrenca un emulador Android 14 nou, hi instal·la l’APK de Mica Pocket i hi connecta un perifèric Bluetooth virtual. S’executa el codi que rep les ordres al rellotge, inclosos el gestor de paquets i les decisions d’adopció. Es pot repetir sense tenir la placa o cap telèfon connectat.

Per provar el **navegador** amb el protocol del rellotge, consulta [Mica Web](mica-web.md) i el [banc de proves de l’ESP32-S3](../tests/qemu/README.md). L’enllaç que es descriu aquí avalua Pocket.

## Executa-la

Calen les [dependències de desenvolupament](desenvolupament.md), JDK 17, Android SDK 35 amb build-tools 35.0.0, les eines de plataforma, Android Emulator amb netsim i una imatge de Google APIs per a l’API 34 de la mateixa arquitectura que l’ordinador. Per a Apple Silicon és `system-images;android-34;google_apis;arm64-v8a`. Cal tenir disponibles els ports locals de l’emulador 5678 i 5679 i cap altre emulador Android en execució. El directori temporal conté un disc virtual. Reserva almenys 4 GiB.

Des de l’arrel del repositori, prepara una gravació de referència, un entorn aïllat amb Python 3.12 i el [perifèric Bumble per a Android Emulator](https://google.github.io/bumble/transports/android_emulator.html).

```sh
tools/check_native.sh
python3.12 -m venv build/ble-lab/env
build/ble-lab/env/bin/python -m pip install --only-binary=:all: 'bumble[android]==0.0.236'
tools/check_android_ble.sh
```

El darrer missatge d’èxit és `MICA NETSIM PASS`. Per defecte es genera un APK local. Per provar exactament el que s’ha empaquetat, passa el camí absolut del fitxer a `MICA_TEST_APK`. La identitat de signatura local de la instrumentació i la de l’APK han de coincidir. Cada persona que compili el projecte des de zero ha de tenir la seva pròpia clau. Les claus de signatura del projecte no es distribueixen.

Per executar només la instrumentació local de Pocket en un emulador nou, utilitza `tools/check_android_ble.sh --local`. Inclou el taller, els calendaris i el servei de rellotge amb transport simulat. En tots dos modes la carpeta de l’emulador es retira quan acaba la prova. En repetir-la, l’eina espera que ADB deixi de mostrar l’emulador anterior. En l’arrencada inicial de la imatge Google APIs, espera que es reiniciï el proveïdor dels tipus de lletra o s’esgoti el termini de comprovació. Si el servei es reinicia amb el WebView obert, Android pot aturar Pocket perquè ha perdut una dependència.

La instrumentació local s’ha d’acabar amb `MICA CALENDAR PASS`, `MICA ANDROID PASS`, `MICA WRIST PASS` i `MICA WORKSHOP PASS`. La línia `INSTRUMENTATION_CODE: 0` tota sola no confirma aquests resultats. Si Android retorna `Process crashed.`, l’eina recull el motiu de sortida de Pocket i els errors del procés abans d’eliminar l’emulador. Conserva’ls amb la versió de l’APK i de la imatge de prova.

## Què ha de passar

1. L’emulador arrenca sense dades. Detecta el servei, comprova l’identificador de la Mica virtual i utilitza els diàlegs d’Android i el PIN efímer. Es requereixen xifratge, autenticació i LE Secure Connections. L’APK envia l’hora després de negociar la mida de paquet.
2. El taller obre la plantilla d’en Troc, envia 51.326 bytes en 325 fragments i torna a llegir l’inventari. S’instal·la **Gots d’aigua**, s’hi afegeix un got i es rebutja un primer intent de retirar-la. Un segon intent confirmat recupera la plaça. A continuació el client instal·la Casa, afegeix un llum, un sensor i una càmera, canvia de captures a vídeo sense tornar a enviar la clau, treu el giny i desinstal·la l’app. A **Inici**, afegeix Avui i Brisa i arrossega Brisa al principi amb esdeveniments tàctils d’Android. La Mica denega un primer desament i accepta el segon. El client rellegeix l’ordre. El perifèric comprova per separat la llista `80123D` i l’esfera 8. També es prova de treure Avui, conservar l’esborrany en intentar sortir, arrossegar el giny des del catàleg i desfer l’edició.
3. L’accés a les notes es rebutja abans de donar permís al rellotge. Després s’obté l’índex i una nota Ogg Opus. Es comparen tots els bytes amb l’original i la marca a 250 ms.
4. El proveïdor de calendaris d’Android crea fonts locals temporals. Es comproven la selecció, els canvis, la cancel·lació, el lloc opcional i l’avís de quinze minuts. Amb el firmware RC11 també es comproven l’ordre d’un lot de 96 cites, el senyal de dades parcials i la retirada de les cites. Si es transmet la descripció, una cita d’una font no seleccionada o una de fora del període, la prova falla.
5. Les notificacions es publiquen amb l’eina del sistema de l’emulador. Es comprova que el paquet exclòs no es reenviï i que funcionin els modes genèric i detallat. Una segona app de prova publica una foto i una acció de resposta directa. Es comproven els píxels, la resposta única, el rebuig de la còpia substituïda, la recuperació silenciosa després de desbloquejar i l’esborrat de dues notificacions sense aturar una alarma. Es retiren les notificacions i l’agenda amb el rellotge bloquejat. A la reconnexió es comprova el vincle i es rep només la nova selecció.
6. Es fa un torn de veu sense haver-lo autoritzat. Pocket ha de mostrar l’avís corresponent al canell. El test no necessita el micròfon del Mac.

## Afegeix la veu i OpenClaw

Per comprovar la veu amb el telèfon bloquejat, prepara [l’entorn d’OpenClaw](desenvolupament.md) i deixa l’ordre `openclaw` al PATH.

```sh
build/openclaw-tests/bin/python tests/openclaw_live.py --native android-ble
```

La prova fa servir un Gateway temporal i un proveïdor local de Realtime. A l’emulador buit, activa **Sempre connectada**, tanca la finestra de Pocket, bloqueja Android amb un PIN de prova i força el repòs profund amb l’excepció de bateria de Pocket. Talla el Bluetooth i comprova que la Mica es reconnecta i rep el text i l’àudio sense encendre la pantalla ni tenir permís per al micròfon del mòbil. En tornar a obrir Pocket, comprova que es conserva el resultat de l’últim intent. També verifica que els registres pendents durant el bloqueig del rellotge arriben una sola vegada, encara que ocupin més d’una pàgina.

A macOS amb la veu Montse instal·lada pots provar el recorregut d’àudio. Prepara el [pont empaquetat i l’entorn de proves](desenvolupament.md), el fitxer de pesos de Whisper i Ollama local amb `qwen3:4b-instruct` disponible. Assegura’t que l’ordre `openclaw` sigui al PATH. Amb l’entorn Python de proves actiu, adapta el camí del model i el port local d’Ollama.

```sh
python tests/agent_live.py --pocket android-ble --ollama 11434 \
  --binary build/panel/native/Mica-Pont-arm64 \
  --whisper build/voice-test/ggml-large-v3-turbo-q5_0.bin
```

El programa crea un perfil temporal d’OpenClaw amb les eines desactivades. Genera una invitació d’un sol ús per a l’emulador i la revoca en acabar. Per provar la consulta directa al model local pots substituir `tests/agent_live.py --pocket` per `tests/pocket_live.py --client`.

- Un senyal sintètic de 24 kHz entra al codi de captura del rellotge. La prova comprova el tractament dels paquets Bluetooth a Pocket, el dictat al pont i el text que torna a rebre el rellotge. Durant aquesta prova està desactivada la lectura en veu alta de Pocket.
- «Quina bateria em queda?» s’ha de resoldre amb una sola consulta local al canell. El valor de prova és del 71 %. El text de la segona pregunta, sobre dos més dos, s’envia a l’agent. La resposta ha d’incloure el resultat.
- El so és sintètic. Falten proves de soroll, captura i altaveu i la interacció de les ràdios físiques. Aquesta execució no és una mesura de precisió o de latència del producte.

## Límits

El flux utilitza l’aplicació Android, WebView, els serveis de calendari i notificacions i la pila Bluetooth d’Android. La instrumentació estableix la selecció de permisos i opcions en un emulador de prova. L’únic canal auxiliar va de la instrumentació a un port efímer de la interfície local amb un identificador aleatori. Permet llegir el PIN de prova, tocar la pantalla virtual i verificar l’estat. Les dades de Pocket circulen per GATT.

La ràdio i el controlador són virtuals. El costat del rellotge executa els gestors C++ al Mac amb substituts de NimBLE, FreeRTOS, la pantalla, els sensors, els clips i la memòria de dades. Els temps no són una mesura del rendiment de la Waveshare. Cal fer les [proves de recepció de la placa](release-checks.md) per verificar l’abast, els pics de RAM, les pèrdues, el consum i els permisos en dispositius físics.

## Còpies automàtiques de la RC13

La [guia de còpies](copies-audio.md) explica les opcions i els permisos. La lectura `@Q` amb un nonce de vuit dígits hexadecimals respon amb `Q|1|revisió|destins|opcions|pausa|pendentsAndroid|pendentsWebDAV|estatAndroid|estatWebDAV|actiu|nota|wifi` i el final `=`. Cap resposta conté l’usuari, l’adreça, la contrasenya o la clau del mòbil.

Per configurar les còpies s’envia `@+` amb el tipus `Y`, longitud i CRC32. S’exigeix aprovació al canell. El cos de fins a 600 bytes comença amb `MAB1`, vuit dígits hexadecimals de revisió, un dígit de destins i un d’opcions en hexadecimal. Després hi ha quatre camps encapçalats per LF amb la clau de Pocket, la carpeta HTTPS, l’usuari i la contrasenya. El signe `-` al camp de clau o de carpeta conserva les dades anteriors sense revelar-les. Els destins són Android (1) i WebDAV (2), combinables. Els bits d’opció són alliberar espai (1), incloure les notes actuals per a aquest canvi (2), exigir alimentació USB (4) i admetre el bloqueig després del primer desbloqueig (8). Una revisió desfasada es rebutja.

Pocket anuncia el canal de còpies amb `^H` després de la sincronització horària. Quan la Mica avisa amb `^W` que necessita el Wi-Fi, el servei de segon pla intenta recuperar l’enllaç amb el mateix dispositiu vinculat. Amb bloqueig i permís de còpies, `^L` habilita només aquest canal. L’enllaç general es reprèn amb el desbloqueig i la comprovació de l’hora. Els dos missatges de disponibilitat requereixen GATT autenticat i xifrat, amb una MTU de 177 o més.

1. Per a cada nota, la Mica emet `^?` i un repte aleatori de 32 dígits hexadecimals. Pocket respon `^+repte,hmac` amb HMAC-SHA-256 de la representació ASCII del repte. La clau de 128 bits també es codifica amb 32 caràcters hexadecimals en minúscules. Pocket protegeix la clau amb Android Keystore.
2. `^Brepte,id,utc,format` anuncia `ogg` o `wav`. Els paquets `^M` de marques i `^O` d’àudio comparteixen un comptador de 16 bits en ordre de byte menys significatiu primer, a partir de zero i amb retorn a zero. Cada paquet duu d’1 a 170 bytes de dades. Les marques són mil·lisegons en decimal amb LF.
3. `^Frepte,bytes,empremta` conté la mida de l’àudio i SHA-256 de la concatenació dels dos resums binaris SHA-256, primer les marques, després l’àudio. Si no hi ha marques s’utilitza el resum de l’entrada buida. La resposta `^=repte,empremta` arriba després de desar, sincronitzar i rellegir els fitxers. `^!repte` rebutja la transferència i `^Xrepte` la cancel·la. Una desconnexió invalida la sessió.

La cua confirma cada destinació per separat a LittleFS. L’autorització d’enviament automàtic és independent del permís temporal per enumerar i descarregar notes. La prova amb Android emulat simula també la pausa de ràdio, la reconnexió durant el bloqueig i la pèrdua d’un rebut.

## Tasques de la RC13

L’inventari general `@?` mostra la fitxa de l’app. Els títols i les dates es consulten per separat. El Taller de Pocket i Mica Web demana `@J` amb el nonce de vuit dígits hexadecimals. El rellotge demana permís i retorna una capçalera `J|versió|origen|nombre`, fins a 24 files `T|…` i el final `=`. Cada resposta duu el mateix nonce. El panell local usa la sessió aprovada amb PIN.

El client envia una substitució completa amb `@+`, tipus `T`, la longitud i el CRC32. Els primers vuit bytes del contingut són la versió llegida, en hexadecimal. Després ve `MTS1`, l’empremta de l’origen i un salt de línia. Cada fila conté 16 dígits hexadecimals d’identificador, 16 de versió CalDAV, estat, prioritat, data AAAAMMDD o vuit zeros, títol UTF-8 i salt de línia. El màxim és de 2.981 bytes abans de fragmentar. El servidor rebutja `!stale` si ha canviat la llista. La resposta conté la llista desada i la nova versió perquè es pugui comparar. La versió és el CRC32 de les dades. La sessió i l’autorització protegeixen l’accés.

Les dades d’accés a CalDAV queden al client. [Com funcionen la sincronització i els conflictes](pomodoro-tasques.md).

## Wi-Fi de la RC12

A Pocket, [Xarxes Wi-Fi](connexions.md) obre el mateix editor que a Mica Web. El telèfon Android emulat es connecta al dispositiu GATT de laboratori, autoritza la lectura i comprova que rebutjar l’escriptura conserva la llista. Quan es repeteix l’ordre i es confirma, comprova que s’hagi desat. La prova compara l’ordre i les claus de mostra al receptor. L’enllaç BLE no transporta paquets IP. Les proves de prioritat i reintents de Wi-Fi tenen un controlador de xarxa simulat i necessiten validació amb els punts d’accés físics.

## Calendari de la RC11

El client pregunta `H?`. Un rellotge compatible emet `C:96` abans de la resposta habitual d’aparença. Fins a rebre aquesta indicació, Pocket manté el format `C+` de deu cites. L’enviament de Mica Web al dispositiu requereix la capacitat ampliada.

| Missatge | Significat |
|---|---|
| `C*id,n,avis,inici,fi,parcial` | Obre un lot de fins a 96 cites, identificador decimal no nul, avís 0/5/10/15/30 minuts, dates UTC en segons i indicador 0 o 1. El període de transport pot cobrir fins a 100 dies. |
| `E+id,i,inici,fi,flags⟨TAB⟩títol⟨TAB⟩lloc` | Índex consecutiu des de zero. Les cites s’ordenen per inici i han de coincidir almenys en part amb el període. El bit 0 indica tot el dia. Els bits 1 a 3 indiquen el color. Els separadors són tabuladors de codi 9. |
| `C=id` | Confirma el lot complet en menys de 60 segons. La Mica canvia de memòria intermèdia i calcula les targetes d’Avui. |
| `C` | Retira també les cites preparades i els avisos derivats. S’admet amb el rellotge bloquejat. |

El límit d’aplicació és de 172 bytes per missatge. El client escurça les cadenes sense partir caràcters UTF-8. L’inici és inclusiu i el final exclusiu. El transmissor limita l’enviament a les dades descrites a [Calendari](calendari.md). La prova d’Android i el navegador des d’un servidor HTTPS de laboratori utilitzen dades fictícies.
