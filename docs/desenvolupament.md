# Compila i prova micaOS

Pots instal·lar el rellotge sense compilar res amb el paquet descrit a la [guia](guia.md). Aquestes instruccions són per generar imatges pròpies, revisar canvis o mantenir una distribució.

## D’on surt cada peça

| Carpeta | Contingut |
|---|---|
| `HaloWatch/` | Sketch principal i pantalles del rellotge. `src/` conté l’estat, còdecs, connexions, OTA, notes i accions. `assets/` conté les definicions de recursos i música. |
| `libraries/Halo/` | Motor gràfic i d’entrada, bus de pantalla, controladors de placa, àudio, animació i navegació. |
| `portal/` | Panell del mateix ESP32. `tools/embed.py` el comprimeix i genera les capçaleres del firmware. |
| `atelier/` | Taller compartit de Pocket, portal i simulador. `tools/atelier.py` hi integra el catàleg i els exemples. |
| `sdk/` i `designs/` | Compilador compartit de [MICA2](mica2.md), CLI, esquema JSON, set fonts editables, [format MIC2 i protocol](mic2.md). |
| `apps/` i `mascotes/` | Paquets MICA1, animacions MPX1, MPX2 i receptes dels tres exemples. [Formats i exemple](taller.md). |
| `installer/` | Instal·lador Web Serial, proves de navegador, carregador i arxius de la versió web. |
| `browser/` | Mica Web amb una sola pantalla compartida, micròfon, agenda, notes, Casa, Taller, perfil xifrat i transferència al rellotge per Web Bluetooth o Web Serial. |
| `simulator/` | Adaptació de la placa de prova a WebAssembly. Utilitza la interfície i els gestos reals. |
| `tools/openclaw/` | Pont TLS, configurador local, connexió amb la passarel·la, motors de conversa i ordres. |
| `companion/android/` i `companion/apple/` | Clients natius de telèfon i ordinador. `companion/apple/Watch/` conté el codi exclusiu de watchOS. |
| `tests/` | Proves del firmware, BLE, formats, passarel·la, àudio, clients, maquinari simulat i QEMU. |
| `build/` | Descàrregues, eines i resultats generats. Exclòs de Git. |
| `private-mica/` | Identitats locals de signatura. Mantén-ne una còpia xifrada fora del repositori. |

## Imatges de la placa i instal·lador

Entorn de referència de desenvolupament en macOS o Linux amb Bash, Git, Python 3.12, OpenSSL, CMake, Make, curl, tar, shasum, FFmpeg amb ffprobe, Node 22 o posterior, npm i Arduino CLI 1.6.0. Executa les ordres des de l’arrel del projecte. Es descarreguen eines i dependències la primera vegada.

```sh
index=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls "$index"
arduino-cli core install esp32:esp32@3.3.11 --additional-urls "$index"
tools/build_installer.sh
tools/simulator.sh
```

El repositori ja inclou els glifs i les màscares generades. No és necessari regenerar-les per compilar. Per modificar-les revisa `HaloWatch/assets/halo.conf` i `tools/halo_assets.py`. Per canviar el repertori musical, modifica `HaloWatch/assets/music.conf` i torna a generar l’instal·lador. Actualitza també els [crèdits](credits.md).

- Tant el firmware com el simulador necessiten Node per executar `tools/lamp.cjs`. Aquest pas compila `designs/apps/llanterna.micaapp` amb el mateix SDK que el Taller i genera `mica_lamp.h` al directori de compilació. Comprova l’identificador, els registres i la pàgina de pausa.
- `tools/firmware.sh` compila només el firmware. Requereix la versió concreta del nucli, comprova el SHA-256 d’Opus 1.6.1 i en construeix una biblioteca de punt fix per a Xtensa. L’ús del còdec es serialitza perquè comparteix espai de treball a la PSRAM.
- `ARDUINO_CLI` i `HALOWATCH_ARDUINO_CONFIG` permeten indicar un executable i un fitxer de configuració específics. Sense aquestes variables, si existeix el conjunt local `build/tools/arduino-cli` i `build/arduino/arduino-cli.yaml`, té preferència.
- `tools/build_installer.sh` també genera la música, instal·la els paquets de `installer/package-lock.json` amb `npm ci`, comprova el mapa, signa l’OTA i crea `build/Installa-micaOS.html`, `build/installer/` i `build/micaOS-0.9.0-rc15.mica`.
- `tools/simulator.sh` obté una versió verificada de [WASI SDK 35](https://github.com/WebAssembly/wasi-sdk/releases/tag/wasi-sdk-35) i crea `build/Prova-micaOS.html` i `build/Mica-Web.html`. La demostració es pot compilar sense les eines d’Arduino. Genera el firmware abans per incorporar-ne l’empremta a Mica Web i habilitar el traspàs.

### Comprova la còpia del firmware

Per contrastar el binari publicat amb el codi font, extreu els dos ZIP de la mateixa versió a la mateixa carpeta. Des de l’arrel del codi extret, amb el nucli i la cadena d’eines indicats, executa aquestes ordres. Si tens el paquet lleuger, afegeix `-light` al nom de la carpeta de la primera línia.

```sh
paquet="$(cd ../micaOS-0.9.0-rc15 && pwd)"
export MICA_OTA_PUBLIC_KEY="$paquet/USB/images/ota-public.pem"
SOURCE_DATE_EPOCH=1797379200 tools/firmware.sh
cmp build/firmware/HaloWatch.ino.bin "$paquet/USB/images/firmware.bin"
shasum -a 256 build/firmware/HaloWatch.ino.bin
```

Si `cmp` acaba amb codi zero, el binari és idèntic. Comprova també la [signatura del paquet](guia.md) amb l’empremta obtinguda per una via de confiança. Compilar amb la clau pública funciona sense la clau privada. Quan acabis, executa `unset MICA_OTA_PUBLIC_KEY` abans de preparar versions amb una altra identitat.

El procés fixa la data de compilació amb `SOURCE_DATE_EPOCH` i substitueix els camins del projecte, les capçaleres del compilador, Arduino, ESP-IDF i Opus per noms comuns. En dues compilacions locals amb la mateixa cadena d’eines s’ha obtingut el mateix resum de l’ELF que l’ESP32 incorpora a la imatge. Linux i macOS poden donar binaris diferents. Per verificar la distribució, fes servir l’artefacte signat de la mateixa execució de GitHub Actions. L’empaquetador comprova els binaris per evitar exposar rutes personals. La comprovació de reproducibilitat se centra en el firmware. Les signatures ECDSA, l’APK i les aplicacions de l’ordinador es verifiquen per separat.

### Distribució de la memòria flaix

La partició efectiva la defineix `HaloWatch/partitions.csv`. La compilació tria ESP32-S3, flaix de 32 MiB en QIO, PSRAM OPI i consola CDC per USB. El paquet comprova els desplaçaments del binari compilat abans d’acceptar-lo.

| Inici | Reserva | Contingut |
|---|---|---|
| `0x0000000` | `0x8000` | Carregador |
| `0x0008000` | `0x1000` | Taula |
| `0x0009000` | `0x5000` | NVS |
| `0x000e000` | `0x2000` | Selecció d’arrencada OTA |
| `0x0010000` | `0x480000` | Aplicació 0 |
| `0x0490000` | `0x480000` | Aplicació 1 |
| `0x0910000` | `0x700000` | Música |
| `0x1010000` | `0xfe0000` | Notes LittleFS |
| `0x1ff0000` | `0x10000` | Registre de fallades |

## Instal·la des del terminal

L’alternativa a Web Serial és Python amb esptool. En el paquet descomprimit utilitza `USB/` en lloc de `tools/` i situa l’entorn virtual fora del paquet.

```sh
python3 -m venv build/flash/env
. build/flash/env/bin/activate
python -m pip install -r tools/requirements-flash.txt
python tools/flash.py check
python tools/flash.py list
```

Assigna a `PORT` el port correcte de la 1.75C. Les ordres següents només són per a una placa pròpia i autoritzada. `install` escriu després d’una còpia automàtica. Amb `--music` també substitueix la biblioteca d’exemple. Utilitza la mateixa opció a `verify`.

```sh
python tools/flash.py info --port "$PORT"
python tools/flash.py install --port "$PORT"
python tools/flash.py verify --port "$PORT"
python tools/flash.py status --port "$PORT"
python tools/qualify.py --port "$PORT" --seconds 60 --manual --version 0.9.0-rc15 --out board.json
deactivate
```

`backup` llegeix tota la flaix. `restore` requereix la còpia original i `--replace-all` i substitueix tots els bytes. `reset-data` demana una confirmació explícita i elimina dades locals. Llegeix la [guia de recuperació](guia.md) abans de fer servir qualsevol de les dues ordres.

## Signatures

La primera compilació local genera `private-mica/ota-signing.pem` amb permisos restringits. La clau pública queda compilada al firmware i s’exporta a `build/installer/ota-public.pem`. Per reconstruir el firmware amb una altra identitat usa `MICA_OTA_KEY` amb la ruta d’una clau ECDSA prime256v1 privada. Si només compiles el firmware amb una clau pública coneguda, pots fer servir `MICA_OTA_PUBLIC_KEY`. La clau privada és necessària per signar l’actualització.

```sh
python3 tools/sign_ota.py --public build/installer/ota-public.pem \
  --minimum 0.9.0-rc15 build/micaOS-0.9.0-rc15.mica
```

La capçalera OTA de 132 bytes conté la marca del dispositiu, la longitud, SHA-256 de la imatge, la marca `SIG2`, la revisió i una signatura DER sobre els primers 56 bytes. El firmware en valida l’estructura i la signatura, escriu a la ranura inactiva, verifica el contingut i espera confirmació al rellotge. La [validació d’arrencada](release-checks.md) decideix si es confirma la nova ranura.

La versió es declara a `HaloWatch/src/model.h`. En preparar una nova versió, actualitza també els clients, `installer/package.json`, el seu lockfile i la documentació. `MICA_RELEASE_CHANNEL=stable` exigeix una versió final i una clau privada explícita. No elevïs aquesta candidata a estable sense completar les proves físiques. Consulta la [guia de distribució, GitHub Actions i OTA](actualitzacions.md) per preparar el canal i els permisos. No publiquis claus privades ni artefactes de proves amb dades personals.

### Compilació i signatura en passos separats

L’opció `--prepare` de `tools/build_installer.sh` compila sense accedir a la clau privada quan `MICA_OTA_PUBLIC_KEY` apunta al PEM públic. El flux comprova la identitat contra `tools/ota-release.spki`. Per reproduir-lo amb la clau d’aquesta distribució, des de l’arrel del projecte i amb les dependències instal·lades, executa els passos següents. La persona responsable de la signatura ha de tenir la clau privada corresponent protegida al seu entorn.

```sh
python3 tools/update_site.py public build/release-public.pem
MICA_OTA_PUBLIC_KEY="$PWD/build/release-public.pem" tools/build_installer.sh --prepare
python3 tools/package_installer.py --channel candidate
python3 tools/update_site.py stage --pinned build/pages
```

Per a un canal propi, estableix també `MICA_UPDATE_URL` abans de compilar, empaquetar i verificar. El ZIP de codi necessita la mateixa URL i clau pública per reproduir exactament el firmware. Si canvies el contingut del paquet, incrementa la revisió. El signador pot produir signatures diferents per a una mateixa imatge. Conserva el fitxer signat original per a tots els canals.

En una execució signada, `micaOS-verification` conserva l’ELF, la imatge combinada, els paràmetres de gravació i els mòduls WebAssembly per repetir les proves amb la compilació exacta. Aquests fitxers són per a desenvolupament i queden fora de Pages. La imatge combinada ocupa tota la memòria flaix i es reserva per a l’emulador.

El navegador i el rellotge comparteixen `latest.mica`. La capçalera verificada permet mostrar la versió i l’empremta abans de baixar el cos. La web aporta els segments d’arrencada de l’USB. El rellotge, en canvi, utilitza `esp_ota_begin`, `esp_ota_write` i `esp_ota_end` amb blocs de 2 KiB. Només s’autoritza `esp_ota_set_boot_partition` després de la confirmació final. [Prova HTTPS sobre Xtensa](../tests/qemu/README.md).

## Proves principals

Cal un compilador C++17 amb UBSan, zlib i un navegador Chrome o Chromium. En un Mac pots assignar `CHROME_BIN` a la ruta de l’executable de Chrome. Si no en tens cap d’instal·lat, executa `npm exec --prefix installer -- playwright-core install chromium`.

```sh
python3 -m venv build/openclaw-tests
build/openclaw-tests/bin/python -m pip install --require-hashes -r tools/openclaw/requirements.lock
PYTHON="$PWD/build/openclaw-tests/bin/python" tools/check_native.sh
build/flash/env/bin/python tests/flash.py
python3 tests/updates.py
npm test --prefix installer -- --test-concurrency=2
MICA_QEMU_EXISTING_BUILD=1 tools/check_qemu.sh
build/openclaw-tests/bin/python -Bu tests/qemu/online.py
```

`check_native.sh` construeix les biblioteques de prova amb hash verificat, prepara àudio i paquets de referència, executa proves de la interfície, protocols i OTA i crea captures a `build/previews/`. Per modificar les ordres locals edita `tools/openclaw/intents.py` i actualitza els clients amb `python3 tools/export_intents.py`. La prova comprova que Swift i Java coincideixin amb aquesta font comuna.

Per a QEMU consulta [l’entorn d’emulació](../tests/qemu/README.md). La prova del panell en navegador amb model de veu s’activa amb `MICA_PANEL_TEST_MODEL` apuntant al fitxer de pesos multilingüe verificat. Pots afegir `MICA_PANEL_BINARY` per provar la distribució empaquetada i `MICA_PANEL_TEST_NOTE` amb un Ogg de prova de micaOS per validar el dictat de notes. Per defecte la llista de models d’Ollama es prova amb un servidor local temporal. `MICA_TEST_OLLAMA` permet utilitzar un servidor real amb `qwen3:4b-instruct` instal·lat.

### Tancament de connexions a l’ESP32-S3

Amb Arduino-ESP32 3.3.11 i ESP-IDF 5.5.5, la destrucció dels sòcols pot executar-se en una de les dues tasques de repòs o a la tasca temporal `prvTaskDeleteWithCapsTask`. En tancar el panell web o cancel·lar una descàrrega, els 1.084 bytes de pila originals poden quedar curts si arriba una interrupció. [cleanup.cpp](../HaloWatch/src/cleanup.cpp) reserva almenys 2.048 bytes per a cada pila de repòs i per a l’auxiliar durant la neteja. Les piles de repòs substitueixen les de l’SDK.

En canviar de versió de l’SDK, revisa el nom de l’auxiliar, les signatures i les dues opcions `--wrap` de [firmware.sh](../tools/firmware.sh). Amb la [imatge de proves](../tests/qemu/README.md), executa `tests/qemu/portal.py` i `tests/qemu/catalogue.py`. El panell comprova la mida de pila de l’auxiliar i tres tancaments per PIN incorrecte. El catàleg verifica que després de cancel·lar, reprendre i instal·lar quedin com a mínim 512 bytes lliures en el punt de consum màxim de cada tasca de repòs.

## Proves de les còpies d’àudio

Després de les proves natives, compila el client de prova amb les capçaleres de libcurl i executa un servidor WebDAV amb TLS en una carpeta temporal. Calen Python 3.9 o posterior i OpenSSL.

```sh
python3 -m venv build/lab/dav13
build/lab/dav13/bin/python -m pip install --require-hashes -r tools/openclaw/requirements.lock
build/lab/dav13/bin/python -m pip install WsgiDAV==4.4.1
tools/check_webdav.sh
```

`MICA_DAV_PYTHON` permet seleccionar un altre entorn. `tests/dav/check.py` fa servir el codi C++ del client amb una adaptació de transport per al Mac o Linux. Cobreix àudio, marques, HTTP 401, carpeta absent, certificat incorrecte, redirecció, interrupció, fitxer existent, corrupció i truncament. També comprova que un WAV de 16.320.044 bytes rebut correctament no es torni a escriure si es perd la confirmació. Després de preparar la [imatge de prova d’Xtensa](../tests/qemu/README.md), `tools/check_webdav.sh --qemu` hi afegeix la prova del client HTTP i TLS d’ESP-IDF amb dues arrencades normals i dues més amb la memòria limitada. A la darrera arrencada, la captura estèreo s’atura per falta d’espai i la Mica ha de recuperar-lo després de verificar la còpia.

`tools/check_native.sh` també prova la cua, la persistència dels rebuts, la pausa, la càrrega, la reutilització d’identificadors i la retirada després de la confirmació doble. Les [proves de Bluetooth](bluetooth.md) fan servir l’APK i GATT en Android emulat. `tests/android/InboxCheck.java` cobreix els errors d’escriptura, la repetició, les marques i una transferència de 65.537 paquets. La prova d’interfície és `node --test installer/test/backup.test.mjs`.

## Xarxes i gestió des de l’instal·lador

`tools/build_installer.sh` també genera el simulador després del firmware, de manera que Mica Web pugui comparar l’empremta del dispositiu abans d’enviar-hi dades. `tools/package_installer.py` incorpora el gestor amb el mateix WASM a `Installa-micaOS.html#gestiona` i a `build/installer/Mica-Web.html` per al desplegament web. Les dues vies funcionen sense un servidor de perfils. A la versió incrustada es llegeix la plantilla quan l’usuari entra al gestor. Les opcions que necessiten el pont local queden fora d’aquest mode.

- `HaloWatch/src/wifi_list.h` comparteix la validació, la taula de cinc xarxes de 500 bytes i el format W1. El primer canvi confirmat substitueix el registre antic de 98 bytes dins de la mateixa clau NVS. Si es torna a firmware anterior, una llista ja editada requereix tornar a configurar la Wi-Fi en aquella versió.
- `HaloWatch/src/wifi_join.h` ordena els candidats i limita els reintents. El controlador real s’injecta a `device.cpp`. `tests/wifi_join.cpp` cobreix terminis, ordre, manca de cobertura, xarxes ocultes, cancel·lació i restricció del servidor HTTP local.
- `atelier/wifi.js` és compartit pel navegador, Pocket i el panell. La consulta N retorna els noms, la protecció, l’ordre i la revisió. W accepta una llista limitada. Per conservar una clau ja desada cal referenciar el mateix nom i la mateixa revisió. Els perfils importats fusionen les credencials noves amb les existents. Una llista massa llarga es rebutja en bloc. Les respostes no contenen contrasenyes.
- `node tests/productivity.cjs --render` prova les dues apps i els dos ginys amb gestos sobre els dos binaris WASM. `node tests/caldav.mjs` també comprova VTODO, una escriptura concurrent i que es preservin les cites. Si necessites una imatge dispersa per a l’emulador d’Android, utilitza `MICA_AVD_SPARSE=1 tools/check_android_ble.sh --local`. Només afecta el dispositiu virtual temporal.
- Després de `tools/simulator.sh`, executa `node tests/wifi.cjs --render` per recórrer la interfície i generar captures sintètiques de totes dues variants WASM. `tools/check_native.sh` també comprova les transferències, el bloqueig i el rebuig de revisions obsoletes.
- [Proves USB i Bluetooth amb Xtensa](../tests/qemu/README.md) · [Guia d’ús](connexions.md)

## Mica Web

Després de compilar l’instal·lador i el simulador, executa l’ordre següent i obre la pàgina que mostra el servei. El navegador necessita el fragment de sessió que genera el procés. Tracta’l com una clau privada.

```sh
build/openclaw-tests/bin/python -B tools/openclaw/panel.py --web --installer build/Installa-micaOS.html
```

Per iterar sobre l’HTML o els mòduls de `browser/` executa `python3 -m tools.browser` i `python3 -m tools.demo` i recarrega la pàgina. Tots dos utilitzen `tools.browser.shell` per muntar la navegació i el rellotge. `browser/stage.js` alterna l’única pantalla visible entre el firmware actiu i el disseny de prova. L’empaquetador reconstrueix els dos HTML en memòria i en comprova els bytes abans de distribuir-los. Després de canviar el codi C++ cal tornar a generar el WASM. El pont i el client només se serveixen des de l’ordinador de l’usuari. Les proves següents utilitzen directoris temporals i fonts sintètiques.

```sh
export MICA_WEB_PYTHON="$PWD/build/openclaw-tests/bin/python"
node --test --test-concurrency=2 installer/test/{web,design,day,notes,watch-files,question}.test.mjs
node installer/fixtures/guide.mjs
"$MICA_WEB_PYTHON" tests/openclaw_live.py --web
tools/check_home.sh --web
"$MICA_WEB_PYTHON" tests/qemu/browser_usb.py
"$MICA_WEB_PYTHON" tests/qemu/browser_usb.py --bluetooth
```

Per provar el fitxer autònom amb dos motors més, pots instal·lar els navegadors de Playwright i passar la ruta del fitxer extret del ZIP. Per defecte s’utilitza `build/Prova-micaOS.html`.

```sh
installer/node_modules/.bin/playwright-core install webkit firefox
node installer/fixtures/engines.mjs
```

Les captures de la guia queden a `build/previews/guide`. Per reproduir les proves amb àudio, utilitza fitxers sintètics locals. Les mostres de la prova contenen la paraula «biblioteca», són en català i duren uns set segons. El model ha de coincidir amb el del pont. Per provar la distribució, exporta també `MICA_PANEL_BINARY` amb la ruta de l’executable. L’exercici de resum i pregunta escrita engega una passarel·la temporal i un servidor de prova que registra les peticions a memòria. Es comproven exactament dos torns i la separació del text privat.

```sh
export MICA_PANEL_TEST_MODEL="$PWD/build/voice-test/ggml-large-v3-turbo-q5_0.bin"
export MICA_PANEL_TEST_NOTE="$PWD/build/voice-test/memo.ogg"
export MICA_NOTE_WAV="$PWD/build/voice-test/memo.wav"
node --test --test-concurrency=2 installer/test/*.test.mjs
"$MICA_WEB_PYTHON" tests/summary_live.py --whisper "$MICA_PANEL_TEST_MODEL" --audio "$MICA_NOTE_WAV"
```

Per comprovar l’actualització, executa `node installer/fixtures/upgrade.mjs "ruta RC14/Mica Web.app/Contents/Helpers/Mica-Pont-arm64" "ruta RC15/Mica Web.app/Contents/Helpers/Mica-Pont-arm64"`. La prova genera un perfil temporal amb una RC de la 6 a la 13, en comprova la lectura amb la RC14 i verifica que els canvis persisteixen en reobrir-lo.

Per reproduir les proves de l’editor d’inici executa `node --test installer/test/arrange.test.mjs` després de compilar el simulador i el panell. Inclou el ratolí, l’entrada tàctil, el teclat, la cancel·lació, els canvis simultanis al canell, la desconnexió i una escriptura amb resposta positiva però lectura inconsistent. `node installer/fixtures/engines.mjs` amplia la prova a Firefox i WebKit. [Proves sobre l’ESP32-S3 emulat](../tests/qemu/README.md).

La prova d’OpenClaw necessita l’ordre `openclaw` al PATH i un compilador C++17. Les dues últimes proves necessiten la compilació amb perifèrics de `tools/check_qemu.sh`. Per a la de Bluetooth, utilitza Chrome amb Web Bluetooth i el domini de proves `BluetoothEmulation` de DevTools. Pots indicar el navegador amb `CHROME_BIN` i l’executable empaquetat amb `MICA_PANEL_BINARY`. [Què cobreix la prova de dispositiu](../tests/qemu/README.md).

### Proves del Calendari

Les vistes comparteixen el codi de `calendar/`. `tools/diary.py` integra el lector i la interfície sense dependències remotes. El firmware només rep ocurrències, com s’explica a [Bluetooth](bluetooth.md). La [guia del Calendari](calendari.md) especifica els límits.

```sh
node --test tests/calendar_parser.cjs
tools/simulator.sh
node tests/calendar.cjs --render
node --test installer/test/calendar.test.mjs installer/test/day.test.mjs
```

El navegador de proves utilitza un servidor HTTPS temporal, dades sintètiques i un perfil efímer. Les proves de Pocket executen aquesta pàgina en WebView i WKWebView amb `tools/check_android_ble.sh --local` i `tools/check_apple.sh`. Per reproduir la prova d’integració opcional amb Radicale, fes servir l’entorn de proves de Mica Web i un entorn separat per al servidor.

```sh
python3 -m venv build/caldav-lab
build/caldav-lab/bin/python -m pip install 'Radicale==3.9.3' 'bcrypt<5'
node tests/caldav.mjs
```

## Com funciona el taller

El document de Pocket es pot generar amb `python3 tools/atelier.py build/Taller.html`. El WebView d’Android i el WKWebView d’Apple carreguen el document inclòs a l’aplicació. `tools/embed.py` munta i comprimeix el panell amb la mateixa lògica. El simulador compila la interfície i el gestor reals de la placa a WebAssembly. Després d’un canvi al catàleg, torna a crear el firmware, el simulador i les aplicacions. Les miniaplicacions noves es poden compartir com a fitxers individuals sense reconstruir el catàleg.

- `HaloWatch/src/scene.h` valida els programes MIC2 i n’avalua les expressions i els tocs amb pressupostos fixos. `HaloWatch/design.h` dibuixa capes i només reavalua el programa si canvia una dependència. `simulator/preview.h` reutilitza el motor en una sessió aïllada. `browser/layers.js` només s’incorpora a les versions web amb vista interactiva.
- `HaloWatch/src/buttons.h` reconeix els [gestos de BOOT](boto.md). `shortcuts.h` conté els selectors del rellotge, `power.h` en prioritza i executa les accions i `sdk/buttons.js` conserva la correspondència dels clients.
- `node sdk/schema.cjs --check` comprova l’esquema. Per regenerar-lo, executa `node sdk/schema.cjs`. `tools/check_native.sh` compila els exemples del catàleg i del manual i prova les mutacions del binari. Després de `tools/simulator.sh`, `node tools/preview_designs.cjs` genera les captures amb el motor WebAssembly i FFmpeg.
- `HaloWatch/src/mini.h` interpreta les dades de les miniaplicacions. No hi ha carregador de binaris, bucles de programa ni accés a altres serveis des de MICA1. El format i les operacions es descriuen a la [guia del taller](taller.md).
- `HaloWatch/src/pet.h` llegeix MPX1. Una capçalera de 80 bytes conté la signatura, el nombre de fotogrames, el caràcter, la longitud del nom, un zero reservat, 24 bytes de nom i 16 triples RGB. Cada fotograma té 702 bytes. El píxel parell ocupa el nibble alt i l’índex zero és transparent. El motor dibuixa els índexs per bandes.
- El [format MPX2](taller.md#format-de-les-mascotes-suaus) conserva les posicions dels gestos. El lector compartit és a `sdk/pet.js`. El rellotge valida el fitxer abans de demanar consentiment i reutilitza una sola imatge per vista. El banc de proves inclou paquets de 57 i 73 fotogrames, referències invàlides, truncaments, ordre dels fragments, lectura després de reiniciar i restauració.
- `HaloWatch/src/studio.cpp` rep i valida el canvi. `studio_store.h` utilitza un temporal, comprovació de lectura i canvi de nom a LittleFS. Els permisos, l’estat de bloqueig i el consentiment al canell es comproven per separat. El CRC32 de cada contingut detecta errors de transmissió. Les actualitzacions de firmware tenen el seu propi format signat.
- `atelier/arrange.js` edita les pàgines amb el dit, el ratolí o el teclat. L’esborrany pertany a la sessió actual amb un sol rellotge. La lectura `K4` consulta el catàleg d’esferes per CRC i l’estat del giny Casa. `L1` actualitza ordre i esfera amb revisió, detecció de conflictes i relectura. [Format exacte](mic2.md).
- `atelier/wire.js` gestiona una transacció a la vegada. Bluetooth envia fins a 158 bytes de dades per fragment amb índex i espera la confirmació de cada escriptura. El panell utilitza `/studio` amb el mateix identificador de transacció. Les dues vies tornen a llegir el catàleg per comprovar el resultat.
- `tests/design.cjs` compila els exemples del manual, genera vectors i prova la CLI. `tests/design.cpp` carrega els binaris i prova expressions, accions, entrades truncades i mutacions amb UBSan. `tests/host/render_design.cpp` compara cada píxel amb la renderització parcial dividida entre els dos nuclis, incloent-hi una esfera amb 48 capes i 120 marques. `tools/check_native.sh` les executa en aquest ordre.
- `tests/mini.cpp`, `tests/studio.cpp`, `tests/phone.cpp` i `installer/test/workshop.test.mjs` cobreixen les dades, la persistència, el transport i la interfície. Els clients tenen proves pròpies a `tests/android/StudioCheck.java` i `tests/apple/StudioCheck.swift`. Per provar només el navegador després de generar el simulador, executa `node --test installer/test/workshop.test.mjs`.

## Connexió de Casa

El paquet `apps/casa.micaapp` només activa el component integrat quan coincideix byte a byte amb `Mini::homeManifest`. El perfil `MHA1` s’escriu en una sola transacció a la mateixa plaça. Cada entitat inclou un ID de fins a 72 bytes, un nom de fins a 22 i un permís. El valor `0` permet lectura o vídeo automàtic, `1` permet el control dels quatre dominis admesos i `2` força captures d’una càmera. `@D` retorna un resum per a l’editor. `@+…H` necessita confirmació física. En editar, `=` seguit del CRC de la versió anterior només conserva la clau si es manté l’origen.

- `casa_radio.cpp` s’encarrega de la connexió i `casa_http.h` limita les respostes d’estat a 12 KiB, sense redireccions. El client només admet els serveis d’encesa i apagada predefinits i comprova l’estat després d’enviar l’ordre.
- `casa_camera.h` obre `/api/camera_proxy_stream/<entitat>` o `/api/camera_proxy/<entitat>` amb la capçalera d’autorització. El visor no consulta els atributs de la càmera. `casa_video.h` valida els límits del JPEG i manté dos buffers RGB565 a la PSRAM. Si la pantalla està ocupada, descarta el fotograma següent. `casa_demo.h` només es compila per a les simulacions sense ràdio.
- `tests/camera.cpp` cobreix el flux de bytes i la concurrència. `tests/net/home_live.py` executa Home Assistant Core en una carpeta temporal i utilitza els seus gestors de càmera amb una font sintètica. Amb `tools/check_home.sh --qemu` es prova també el client Xtensa. [Dependències i abast de la prova](../tests/qemu/README.md).

## Clients i veu

**Android.** Calen JDK 17, Android SDK 35, build-tools 35.0.0, NDK 29.0.14206865, CMake 3.22 o posterior i `ANDROID_HOME`. `tools/android.sh` crea i verifica `build/android/Mica-candidate.apk`. Per a una clau pròpia estableix `MICA_KEYSTORE`, `MICA_ALIAS`, `MICA_STORE_PASS` i `MICA_KEY_PASS` en un entorn privat. `tools/check_android.sh` rep un identificador d’emulador de prova i hi instal·la la candidata i el paquet d’instrumentació. Utilitza un emulador sense dades personals. Amb `MICA_TEST_CALENDAR=1 MICA_TEST_WRIST=1` també es proven dos calendaris sintètics amb canvis i cancel·lacions i el servei de Bluetooth en segon pla. Aquestes proves simulen el transport a la mateixa app.

`tools/android_speech.sh` compila la biblioteca local de transcripció per a ARM i x86 de 32 i 64 bits. Utilitza el paquet verificat de whisper.cpp 1.9.2 i el NDK de l’SDK o `ANDROID_NDK_ROOT`. El model multilingüe és opcional i es verifica abans d’obrir-lo. No s’inclou a l’APK de distribució.

Per provar una transcripció real sense micròfon, defineix `MICA_WHISPER_TEST_MODEL` amb la ruta absoluta de `ggml-small-q5_1.bin` quan executis `tools/check_android.sh`. Calen `espeak-ng` i `ffmpeg`. En aquest cas només l’APK de proves inclou el model i les mostres sintètiques de català i castellà. Utilitza un emulador nou amb prou memòria lliure. Sense el model se segueixen provant els selectors, la validació, els permisos i la configuració del reconeixedor.

### APK amb el firmware per a USB

L’APK de distribució conté la imatge de l’aplicació i el carregador i la taula de particions de referència. Només s’utilitzen els dos últims per a una primera instal·lació en una placa buida. Construeix el firmware amb la clau pública fixada al projecte. Desa la clau de signatura d’Android fora del control de versions i conserva-la per a les actualitzacions.

```sh
mkdir -p build
python3 tools/update_site.py public "$PWD/build/pocket-release.pem"
MICA_OTA_PUBLIC_KEY="$PWD/build/pocket-release.pem" tools/firmware.sh
tools/android.sh --with-firmware
tools/check_pocket_usb.sh
```

Quan ja disposis de la imatge i de la capçalera signada del canal de proves, genera el paquet web amb `python3 -m tools.browser --pocket`. L’eina comprova la signatura, recompila el rellotge virtual des del codi actual i crea `Mica-Web-<versió>.<beta>.html` i `micaOS-<versió>.<beta>.micabeta` a `build/`. El fitxer `Mica-Web.html` del canal general es conserva. Abans de publicar, comprova que el firmware del paquet coincideixi amb el de l’APK.

Per provar el carregador ROM, prepara el QEMU d’Espressif amb els tres pedaços de `tools/check_qemu.sh` i executa `tools/check_pocket_usb.sh build/micaOS-0.9.0-rc15.mica` amb el paquet signat original. S’utilitza una imatge temporal de 32 MiB i el port sèrie virtual. La prova comprova el canvi de partició i la conservació de la primera imatge i les dades. Per provar el mateix APK amb l’emulador d’Android, exporta `MICA_TEST_APK="$PWD/build/android/Mica-candidate.apk"` abans d’executar les proves d’Android. La instrumentació necessita la mateixa clau local que l’APK.

**Format de la Mica.** El telèfon prova els dos modes d’instal·lació contra la ROM. En tots dos, només escriu l’aplicació inactiva i el seu selector. Per demanar un format s’utilitza el camp `seq_label` del selector nou, vinculat a la seqüència i a la imatge. L’ordre es reconeix només durant la primera arrencada pendent de validar. Una actualització ordinària, la primera instal·lació en blanc i els fitxers externs no demanen cap format.

Un cop validada l’aplicació, o després de confirmar el format local al rellotge, `src/factory_reset.cpp` desa la petició al primer sector de `ffat`. El rellotge reinicia en un mode de recuperació sense muntar el sistema de fitxers ni engegar les ràdios. Comprova les particions, esborra i verifica `recordings`, `ffat`, `coredump` i `nvs`. L’últim sector que esborra és el de la petició. Es mantenen el carregador, la taula, `otadata` i les dues aplicacions. `tests/qemu/factory.py` comprova la pulsació local, els selectors obsolets, la reversió amb un error del tàctil, un tall d’alimentació durant l’esborrament i la primera arrencada neta. Només s’utilitzen imatges temporals.

**Bluetooth virtual.** Amb `tools/check_android_ble.sh` pots provar el recorregut sencer entre l’APK i els gestors del rellotge. Inclou el perifèric, els diàlegs de vinculació, la connexió GATT xifrada, l’agenda, les notificacions amb imatges i respostes, les notes, les miniaplicacions i l’adopció d’una mascota. [Prepara l’emulador i el pont opcional](bluetooth.md).

**Apple.** `tools/apple.sh` crea el paquet universal de macOS. `tools/check_apple.sh` comprova tipus, dades i formats. També reconstrueix el Taller en una carpeta buida només amb els fitxers declarats a Xcode. Si hi afegeixes cap fitxer, actualitza les entrades de `Build offline workshop` al projecte d’iOS. `tools/check_ios.sh` compara el Taller inclòs a l’app amb el de les fonts. `--tts` sintetitza una frase i `--weather` fa una consulta de prova a Open-Meteo. Defineix `MICA_APPLE_PREVIEWS=1` per generar captures. La bateria inclou conversió d’Opus, calendaris, privacitat, credencials, RealityKit, escenes del personatge i vistes de rellotge executables al Mac. En una màquina amb Xcode 26 i els SDK corresponents, `tools/check_ios.sh` compila els projectes sense signar. Per instal·lar en equips reals segueix la [guia de Pocket](pocket.md). El projecte ja és al repositori. Per regenerar-lo, amb `xcodeproj` 1.27.0, revisa `tools/apple_project.rb`.

**Pont.** El codi font funciona amb l’entorn Python de proves. Per empaquetar el pont d’Apple Silicon, utilitza un Mac amb les eines de desenvolupament i CMake.

```sh
python3 -m venv build/panel/env
build/panel/env/bin/python -m pip install --require-hashes -r tools/openclaw/requirements.lock
build/panel/env/bin/python -m pip install pyinstaller==6.22.3 certifi
tools/pack_bridge.sh
tools/pack_web_mac.sh
```

El segon script prepara `build/panel/Mica Web.app` i comprova l’arrencada, la pàgina i l’aturada amb un perfil temporal. S’hi inclouen el pont, les dependències, les llicències i l’instal·lador USB. Quan canviï l’HTML, el pont o algun auxiliar, torna a preparar els dos paquets.

Si no s’especifica `MICA_MAC_SIGN_ID`, els executables i l’aplicació de macOS tenen signatura local. Una distribució pública necessita preparar la signatura i la notarització que corresponguin.

Per a la integració d’OpenClaw cal l’ordre `openclaw` disponible al PATH. Les proves inicien una passarel·la temporal sense canals externs. La segona, en un Mac amb veu Montse i Ollama local, dicta una pregunta, l’envia amb el client C++ i torna a transcriure la resposta parlada.

```sh
build/openclaw-tests/bin/python tests/openclaw_live.py
build/openclaw-tests/bin/python tests/agent_live.py --firmware \
  --binary build/panel/native/Mica-Pont-arm64 --whisper build/voice-test/ggml-large-v3-turbo-q5_0.bin
```

Amb el model de Realtime de laboratori pots afegir `--native apple --native android-ble` a `tests/openclaw_live.py`. Per provar el pont empaquetat, afegeix també `--binary build/panel/native/Mica-Pont-arm64`. Aquestes proves obren un Gateway real amb un proveïdor local de prova, tallen un torn, comproven el següent i validen el text, l’àudio i la retirada de credencials. Android fa servir l’emulador de [Bluetooth virtual](bluetooth.md).

Per provar el telèfon amb el perfil d’agent, substitueix `--firmware` per `--pocket apple` al Mac o `--pocket android --emulator emulator-PORT` amb una màquina virtual de prova. Aquestes vies fan servir TLS, una invitació d’un sol ús i credencials temporals.

La regressió de veu local es pot repetir al Mac amb les veus indicades a `tests/dictation.py`. Compara l’ordre que s’ha interpretat amb l’esperada i, per a les alarmes, comprova també l’hora. No és una mesura de precisió de la transcripció.

```sh
for group in "" --extra --alarms --facts --agenda
do
  build/openclaw-tests/bin/python tests/dictation.py \
    build/voice-test/ggml-large-v3-turbo-q5_0.bin \
    --binary build/panel/native/mica-whisper $group
done
```

## Prepara el kit de creació MICA2

El kit és una carpeta autònoma. Funciona sense xarxa i sense el pont del Mac. Per generar una còpia de prova des del codi font calen Node.js, les dependències Python de `tools/requirements-flash.txt` i el simulador. La prova de navegador utilitza les dependències de `installer/` i Chrome. El directori de sortida ha d’estar lliure.

```sh
tools/simulator.sh
build/flash/env/bin/python tools/package_release.py --sdk --preview --output build/prova
CHROME_BIN='/Applications/Google Chrome.app/Contents/MacOS/Google Chrome' \
  node installer/fixtures/sdk.mjs build/prova/Mica-SDK-0.9.0-rc15-preview
```

Obre `Comenca-aqui.html`. Els enllaços `#crea/marea`, `#crea/meridia`, `#crea/radar`, `#crea/refugi`, `#crea/ritme` i `#crea/pot` seleccionen una plantilla local dins `Prova-micaOS.html`. El test desactiva la xarxa, revisa les cinc pàgines en quatre amplades i comprova byte a byte cada disseny exportat.

Per generar el ZIP i les sumes signades utilitza `tools/package_release.py --sdk` amb l’arbre Git net, la clau privada de distribució i la seva clau pública a `build/installer/ota-public.pem`. El kit no inclou instal·lador, aplicacions natives ni model de veu.

## Prepara el paquet complet

Executa les compilacions anteriors, deixa l’arbre de Git net i posa el model multilingüe [Whisper Large v3 Turbo Q5](https://huggingface.co/ggerganov/whisper.cpp/resolve/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo-q5_0.bin) a `build/voice-test/ggml-large-v3-turbo-q5_0.bin`. L’eina valida l’empremta SHA-256 `394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2` del model abans de copiar-lo. Les versions i empremtes alternatives són a `tools/openclaw/dictation.py`. Les dependències de l’eina de flaix ja inclouen el motor Markdown necessari per als manuals.

```sh
build/flash/env/bin/python tools/package_release.py
```

La distribució completa crea també un ZIP independent de Mica Web per a Apple Silicon amb sumes signades. Amb `--without-model` pots preparar un paquet lleuger i deixar que cada usuari triï la descàrrega. Abans de distribuir, revisa el contingut del ZIP, comprova les sumes i completa [les proves de sortida](release-checks.md). L’eina compara el taller inclòs a l’APK i a l’app del Mac amb la versió del codi font, comprova el simulador i descomprimeix el document real del panell dins la imatge del firmware. El ZIP de codi font es lliura per separat i també dins la carpeta d’instal·lació.
