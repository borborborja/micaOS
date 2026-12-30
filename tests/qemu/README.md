# Proves Xtensa amb QEMU

El conjunt utilitza el [QEMU d’Espressif](https://github.com/espressif/qemu) per a ESP32-S3. Llegeix la [guia de la màquina](https://github.com/espressif/esp-toolchain-docs/blob/main/qemu/esp32s3/README.md). La versió de referència és `esp-develop-9.2.2-20260417`, commit `40edccac415693c5130f91c01d84176ae6008566`.

La configuració original d’aquesta versió limita la flaix emulada a 16 MiB. El pedaç `tests/qemu/esp32s3-32m.patch` modifica només l’emulador de prova. Incorpora el model `is25lp256`, corregeix la selecció de la PSRAM durant les operacions de la ROM, ajusta els cicles buits de lectura QIO i permet compilar sense slirp. Es distribueix amb els termes de la font corresponent de QEMU. Cap d’aquests canvis forma part del firmware instal·lable.

El segon pedaç, `tests/qemu/esp32s3-gdma.patch`, permet que el controlador GDMA d’Xtensa vegi també la memòria externa a través de la finestra de dades del model. El firmware usa aquesta ruta per als blocs TLS de les còpies. Es mantenen els motors AES i SHA de l’emulador. La finestra de perifèrics queda fora de l’abast del controlador. El tercer pedaç, `tests/qemu/esp32s3-uart.patch`, afegeix l’adreça alternativa de la UART0 que fa servir la ROM durant la instal·lació per cable. Si utilitzes `MICA_QEMU_BIN`, compila el teu executable amb els tres pedaços.

## Reprodueix les proves

En un Ubuntu de desenvolupament calen les dependències de [compilació de micaOS](../../docs/desenvolupament.md) i les d’aquesta compilació de QEMU.

```sh
sudo apt-get install build-essential python3-venv ninja-build pkg-config libgcrypt20-dev libfdt-dev libpixman-1-dev libglib2.0-dev zlib1g-dev
tools/build_installer.sh
MICA_QEMU_EXISTING_BUILD=1 tools/check_qemu.sh
build/openclaw-tests/bin/python -Bu tests/qemu/catalogue.py
build/openclaw-tests/bin/python -Bu tests/qemu/online.py
```

`tools/check_qemu.sh` clona la revisió a `build/qemu/source`, comprova el commit, aplica els tres pedaços i construeix `qemu-system-xtensa` a `build/qemu/out`. El mode de reutilització compara l’aplicació amb la de `build/installer` i reutilitza la seva clau pública. També es pot executar `tools/check_qemu.sh` sense variable per generar un firmware nou. Per al lector de QR cal haver executat `npm ci --prefix installer`. Ja s’executa durant `tools/build_installer.sh`. Es pot especificar una còpia pròpia de l’emulador modificat amb `MICA_QEMU_BIN`.

Les proves fan servir imatges temporals de 32 MiB i QMP. No obren el port USB. L’emulador arrenca amb `-machine esp32s3 -m 8M -nographic -global driver=ssi_psram,property=is_octal,value=on`. El programari s’executa a les CPU emulades. Els temps observats a l’emulador no mesuren el rendiment de la placa.

| Prova | Què s’executa | Què es verifica |
|---|---|---|
| `smoke.py` | Carregador, particions i firmware sense modificacions | Arrencada SPI, OPI de 8 MiB, NVS, inicialització de LittleFS per sobre de 16 MiB, segon muntatge sense canvis i conservació d’un volum desconegut. L’arrencada arriba a la inicialització de la pantalla. |
| `screen.py` | La mateixa memòria flaix en dos inicis | BOOT i PWR alhora, cancel·lació, repòs, gest d’aixecar simulat, codi i terminis desats a NVS. El sensor es prova a part amb `tests/raise.cpp`. |
| `scenario.py` | Una segona compilació en una carpeta temporal amb dispositius simulats a `hardware.cpp` | Gestos tàctils, pulsació llarga a l’esfera, giny Avui, canvi de posició, esfera Brisa, recuperació de l’inici, obertura de les notificacions, lectura i retirada de la notificació seleccionada, brillantor, dreceres BOOT, silenci, llanterna, nota amb marca, còdec Opus, desplaçament i lectura, tall durant una altra gravació, recuperació, preferències, PIN i avís persistent quan torna l’hora. |
| `portal.py` | Servidor del firmware i client d’ESP-IDF sobre TCP intern. Només se substitueix el controlador de ràdio i els perifèrics de la placa de prova. | Dos QR recuperats per QMP i llegits amb jsQR, PIN, rebutjos, ajustos, àudio, codificació i marques. Enviament del paquet signat a la ranura inactiva, comprovació byte a byte, cancel·lació, segon enviament, aprovació, arrencada de l’aplicació original, tall i recuperació amb notes i ajustos. |
| `catalogue.py` | Repositori HTTPS local i dos inicis amb la mateixa flaix | Rebuig de redireccions, límits, transferència per blocs, integritat, cancel·lació durant la baixada i durant la revisió, activació d’Aire · Litoral, retirada del repositori i desinstal·lació sense connexió. |
| `online.py` | Servidor HTTPS local, certificat efímer i UART1 com a transport de prova sota TLS | Cerca parcial, resposta sencera, signatura, nivell de bateria, xarxa interrompuda, corrupció, cancel·lació, aprovació i recuperació. |
| `routes.py` | Dues arrencades amb el mateix emmagatzematge. Ordenació, espera del mòbil, dues xarxes, retorn, pausa i ús exclusiu. | L’enllaç Bluetooth, els punts d’accés i la resposta del servidor d’hora són simulats. |
| `rollback.py` | Carregador original, API OTA d’ESP-IDF, aplicació de prova i, en el cas del tall, candidata sense modificar a `app1` | Validació després d’arrencar, retorn explícit quan falla el tàctil i retorn automàtic del carregador després d’interrompre l’arrencada abans de confirmar la candidata. |

A `scenario.py`, l’entrada tàctil simulada envia una mostra per fotograma al reconeixedor del firmware. El GPIO0 de BOOT està a nivell alt mentre el botó està lliure i a nivell baix durant dues pulsacions llargues. Es comprova que el silenci impedeix l’entrada d’un avís nou, que es conserva l’anterior i que després del reinici es recuperen els gestos, el color i la intensitat de la llanterna.

La prova del panell introdueix els vuit fitxers MICA1, les quatre esferes MICA2 i tres mascotes en una zona reservada de la imatge de prova. El client intern envia les dades per HTTP. Es comproven el canvi de menú, una actualització d’app, els comptadors, la selecció d’esfera, les tres dreceres de BOOT, els gestos de l’esfera, la lectura K4 i el canvi d’ordre L1 amb confirmació, la substitució de mascota, la recuperació després del tall i l’espai alliberat en retirar els paquets. L’inventari clàssic retorna la mascota principal. L’inventari v3 identifica Xispa, Troc i Sol als espais 8, 14 i 15. Després del retorn a la partició anterior, la prova dibuixa les tres mascotes, retira tots els paquets i comprova que les dues gravacions continuen al rellotge. Les línies `MICA WEB` mostren la mida dels continguts i les mostres de flaix i RAM de l’ESP32 emulat.

## Enviament de contingut des de Pocket per USB

Amb la imatge de proves i un JDK 17, executa `python3 tests/qemu/pocket_studio.py`. El controlador USB de Pocket envia una app, una esfera i tres mascotes del catàleg al gestor de contingut del firmware. El sòcol local substitueix els extrems USB i el rellotge emulat accepta cada instal·lació. Després de cada enviament, la prova llegeix l’inventari i comprova el CRC del paquet i de les mascotes que ja hi havia. Per validar l’alimentació, els permisos d’Android i el cable cal una prova física.

A la beta 15 el convidat manté la ràdio reservada per a Pocket, sense cap transferència activa. La resposta a `mica wv` indica si es poden agrupar fins a quatre paquets de dades en una escriptura. Cada paquet continua tenint confirmació pròpia. La prova verifica el nombre d’escriptures i el contingut final. El temps en aquest sòcol no prediu la velocitat d’un cable físic.

## Catàleg del rellotge per HTTPS

La desena petició descarrega una part de l’esfera. El servidor envia els primers 4.096 bytes i espera que la Mica comuniqui que ha cancel·lat la baixada. La prova comprova que la ranura segueix buida abans d’autoritzar l’onzena petició. Després talla l’alimentació, comprova que l’esfera es manté activa i la desinstal·la amb el servidor aturat.

## Actualització directa per HTTPS

Amb `tools/build_installer.sh` i `tools/check_qemu.sh` completats, executa `build/openclaw-tests/bin/python -Bu tests/qemu/online.py`. Cal l’entorn de [proves de micaOS](../../docs/desenvolupament.md). El servidor es limita a la interfície local. Només al firmware instrumentat, la prova fixa un certificat temporal, canvia l’adreça de descàrrega, simula la ràdio i la bateria i redueix la revisió que s’usa a la comparació. La validació de la signatura utilitza la clau pública de la compilació.

La prova arrenca els dos nuclis amb `-icount 3`, com la prova de recuperació. Això evita una fallada intermitent de l’emulador amb la traducció en paral·lel abans de la primera petició. El client ESP-IDF obre 16 peticions amb TLS. Un servidor respon amb un 404, ignora una petició parcial, presenta una signatura alterada, proposa una redirecció, canvia la mida total i trunca una baixada a 4.096 bytes. La prova també altera l’últim byte d’un fitxer de longitud correcta. Comprova que tots els rebuigs deixen `app0` com a ranura d’arrencada. A continuació cancel·la una còpia bona, compara `app1` amb el binari de distribució i repeteix la baixada fins a confirmar-la. Interromp la nova arrencada abans de la validació i comprova la recuperació de les preferències. La UART1 a 4 Mbaud només transporta el TCP del banc de proves. Aquest temps no mesura la velocitat Wi-Fi.

Per provar el salt des del panell de la RC13, prepara el seu firmware de prova amb la mateixa clau pública i executa `python3 tests/qemu/portal.py --from-firmware ../micaOS-0.9.0-rc13-source/build/qemu/test-firmware`. El fitxer d’actualització i el binari que es comparen provenen de la compilació actual.

## Traspàs de Mica Web

Després de `tools/check_qemu.sh`, genera `build/Mica-Web.html` amb `tools/simulator.sh` i executa `build/openclaw-tests/bin/python tests/qemu/browser_usb.py`. Per provar Web Bluetooth afegeix `--bluetooth`. [Entorn i dependències de Mica Web](../../docs/desenvolupament.md).

El navegador es connecta al servidor local amb un perfil temporal. El transport sèrie de prova lliura les ordres a la consola del convidat per la UART1. El Bluetooth utilitza el selector, els serveis i les escriptures GATT emulats de Chrome. El banc de proves injecta les notificacions rebudes al navegador i representa l’estat de seguretat de l’enllaç a la placa. La imatge de laboratori confirma automàticament els diàlegs de prova i el client de prova compara l’empremta d’aquesta imatge. L’instal·lador i el firmware de distribució exclouen aquests mecanismes.

Es comproven la revisió prèvia, els permisos, la transferència i un altre inici de l’ESP amb la mateixa flaix. El perfil de la prova inclou una app MICA1, una de gràfica MICA2, dues esferes, una mascota, Casa i les dreceres. L’esfera de destí ocupa una plaça diferent a l’ESP. En transferir el perfil, l’ordre `0H125D3` es transforma en `0H124D3`. Per USB es comprova el mateix ordre després del reinici. Per Bluetooth, el Taller modifica també el triple clic, llegeix les pàgines amb K4, amaga Casa i Avui, afegeix Temps i sincronitza `W01243`. Tot seguit recupera Casa, arrossega Meridià al principi i talla el Bluetooth abans de sincronitzar. La prova torna a anunciar el servei GATT del mateix perifèric al navegador de laboratori i obre l’esborrany des de la portada. L’usuari ha de prémer **Sincronitza** per enviar `4W0123H`. Es comproven la lectura final, l’aïllament del perfil virtual i la persistència després del reinici. També es crea una nota amb el micròfon de prova, es comprova el permís del canell i es llegeixen l’àudio i les marques des de Chrome. El receptor valida la seqüència i el CRC i comprova l’exportació Opus. La prova no mesura la ràdio, el cable, l’aparellament de macOS ni els gestos d’una persona davant la placa.

Per repetir els dos traspassos sense el servei de Mica Web, genera l’instal·lador i executa les mateixes ordres amb `MICA_STATIC_LAB=1`. S’obre una còpia de l’HTML autònom amb l’empremta de laboratori. Les quatre variants comproven també l’aprovació de les còpies a WebDAV, el rebuig de les adreces HTTP i la persistència dels ajustos. En les quatre variants es comprova el permís per llegir les xarxes, l’edició, l’ordre, la pausa, la represa i la persistència de les claus després d’una nova arrencada. El panell, al seu torn, comprova que no es retornin contrasenyes i que no s’acceptin revisions obsoletes.

En cada traspàs s’instal·len també Pomodoro i Tasques. El test comprova que la llista està desmarcada per defecte, la selecciona i desa una tasca pendent amb accent i prioritat i una de feta. Per Bluetooth les torna a llegir i reobre la segona. La verificació de l’estat després d’un reinici comprova títols, prioritat, contingut i estat de les dues files. Les traces de la consola no poden contenir els títols.

## Migració de versions anteriors a la RC15

Compila la RC d’origen amb `tools/firmware.sh --test-qemu` en una carpeta separada amb la mateixa clau pública. Per reproduir el cas amb Wi-Fi, en aquesta còpia de prova afegeix `CHECK_CASE(Mica::setNetwork({"Lab11","sample-fixture"}));` just abans del missatge `cut power during recording` a `tests/qemu/scenario.h`. Utilitza només credencials fictícies. Des de la RC14 compilada, executa l’ordre següent.

```sh
python3 tests/qemu/upgrade.py ../micaOS-0.9.0-rc13-source/build/qemu/test-firmware
python3 tests/qemu/upgrade.py ../micaOS-0.9.0-rc12-source/build/qemu/test-firmware
```

El programa crea una flaix temporal i arrenca la versió d’origen amb els perifèrics de prova. A partir de la RC9 també desa un ordre personalitzat de pàgines. Canvia només `app0` per la RC14 sense modificar, fa dues arrencades i llegeix les preferències amb el monitor de QEMU. Si hi ha una Wi-Fi prèvia, comprova els 98 bytes del registre antic dins de la llista nova sense mostrar-ne el contingut. Finalment, recupera el programa anterior a la mateixa partició abans de fer canvis a la llista. El protocol OTA i la recuperació automàtica es proven per separat amb `portal.py` i `rollback.py`.

## Prova opcional amb Home Assistant

Amb `uv`, FFmpeg i la biblioteca compartida `libturbojpeg` instal·lats, executa les ordres següents des de l’arrel del repositori. A macOS la biblioteca forma part de `jpeg-turbo`. Utilitza una versió de la biblioteca compatible amb PyTurboJPEG 1.8.3.

```sh
tools/check_home.sh
tools/check_home.sh --qemu
```

El primer pas crea un entorn a `build/ha-lab` i comprova Home Assistant Core 2026.12.2, amb Python 3.14.7, en un port aleatori de la interfície local. Els usuaris i les claus són temporals. L’única càmera és un patró de colors generat per FFmpeg. La prova no busca dispositius a la xarxa ni utilitza la configuració de casa.

El segon pas requereix la compilació anterior de `tools/check_qemu.sh`. El programa de prova de l’ESP32-S3 instal·la Casa, rep els perfils, comprova els certificats TLS i processa les respostes del servidor. La UART1 transporta els bytes xifrats a un sòcol local. L’ordinador substitueix la ràdio i el transport TCP. La resta del client fa servir el codi, el descodificador JPEG i les biblioteques del xip emulat. La prova finalitza amb `MICA CAMERA PASS` i `MICA HOME PASS` després de validar els píxels, la memòria, la denegació d’accés, el canvi d’estat i l’eliminació del perfil.

Els registres queden a `build/qemu/smoke.log`, `scenario.log`, `portal.log` i `rollback.log`. Un primer muntatge de LittleFS sense cap volum pot mostrar un error abans de la inicialització. El cas de disc desconegut comprova que no es formati si hi ha informació a conservar.

Les simulacions no cobreixen el bus i el panell reals, la RF, la captura i l’altaveu físics ni la bateria. Aquestes proves es fan sobre una 1.75C seguint el [protocol de validació](../../docs/release-checks.md).

## Enviament d’àudio a WebDAV

Després de compilar la imatge de prova, segueix la [preparació de l’entorn WebDAV](../../docs/desenvolupament.md) i executa `tools/check_webdav.sh --qemu`. Es creen una carpeta WebDAV, una autoritat TLS i una clau d’un sol ús. Cap credencial del rellotge ni del sistema amfitrió intervé en la prova.

`tests/dav/xtensa.py` arrenca dues vegades la mateixa flaix temporal. El marcador `MICADAV1` només s’interpreta a la compilació de QEMU. `dav_client.h` introdueix la configuració a través de Studio i en simula l’aprovació. La transmissió usa el client HTTP d’ESP-IDF, la verificació TLS amb l’arrel de prova, el micro simulat, Opus, NVS i LittleFS. `casa_radio.cpp` substitueix l’associació a una xarxa Wi-Fi per TCP local. `opaque_tcp.py` transporta els bytes xifrats de la UART1 al servidor WsgiDAV temporal.

La primera arrencada grava una nota amb una marca. El servidor altera un sol byte de la primera lectura de l’Ogg. El test exigeix que es conservi l’original, que els dos fitxers es verifiquin al reintent sense cap segona escriptura i que la Mica alliberi espai. En arrencar de nou, la Mica ha de recuperar el darrer identificador, reutilitzar els ajustos i copiar una gravació estèreo amb el número següent. Es verifiquen les onze peticions, els noms, els resums, les marques i el WAV. La mateixa seqüència es repeteix amb 40 KiB de RAM interna addicionals ocupats per fer més exigent l’obertura de la sessió TLS. A cada execució es registra el mínim de memòria interna disponible.

A la segona sèrie també es redueix la partició `recordings` de la imatge temporal a 35 blocs de 4 KiB, sense canviar l’adreça d’inici ni les altres particions. La gravadora conserva els 96 KiB de reserva. Després de la primera còpia hi ha 32 KiB disponibles per a àudio. S’exigeix que la captura estèreo s’aturi amb `RecordingError::Full`, que no quedi cap byte per continuar gravant, que es copiïn totes les mostres i que es recuperin els 32 KiB. La imatge d’instal·lació conserva el mapa original de 32 MiB.
 La prova no mesura la recepció de ràdio ni el consum d’una placa física.
