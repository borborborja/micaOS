# Validació de la candidata 0.9.0-rc6

**Decisió del 16 de desembre de 2026. Apta per començar les proves d’instal·lació en una Waveshare 1.75C de 32 MiB. Validació de producció pendent.** No hi ha una placa d’aquest model connectada a l’entorn de compilació. Per tant, les proves no acrediten la pantalla, el so, les ràdios, la càrrega, la temperatura ni l’autonomia de la unitat final.

## Què s’ha executat

Les dades del firmware, el traspàs, la Mica del navegador i les proves dels enllaços amb els clients corresponen a la RC6. La taula també conserva les regressions de veu, models locals i sensors de les candidates anteriors. Les fonts de càmera i micròfon i les autoritzacions dels serveis de laboratori són de prova.

| Entorn | Resultat i abast |
|---|---|
| Arduino ESP32 3.3.11 | Compilació Xtensa ESP32-S3 QIO amb PSRAM OPI. Imatge dins del límit de 4.718.592 bytes. Verificació del mapa i de l’embolcall d’actualització. |
| Recompilació | Dues compilacions consecutives amb la mateixa versió del compilador i la mateixa clau pública al Mac. Coincidència byte a byte del firmware i de l’ELF. El SHA-256 de `firmware.bin` és `d17db4bc0d8542c48f246f1a663124703c81ebc200a8ca494590725cb32dae51`. [Com repetir la prova](desenvolupament.md). |
| [QEMU ESP32-S3](../tests/qemu/README.md) | Arrencada de la imatge instal·lable fins als perifèrics de pantalla. LittleFS buit, reinici i rebuig d’un volum desconegut. En una compilació amb perifèrics de prova s’ha enregistrat, marcat, reproduït i recuperat àudio Opus després d’un tall i s’han conservat el PIN i un avís programat. |
| Punt d’accés simulat | Amb el servidor HTTP del firmware a la interfície interna de l’ESP emulat, cinc PIN incorrectes tanquen l’accés. El navegador gestiona les xarxes de mostra, les notes, els talls i el canvi de sessió. S’han llegit els dos QR dels píxels de la pantalla emulada i rebut una nota de cinc minuts, amb 302 pàgines Ogg i totes les sumes CRC correctes. |
| Actualització des del panell | S’ha rebutjat una signatura alterada i s’ha transferit i comparat cada byte de l’aplicació signada. Cancel·lar manté la ranura anterior. Confirmar arrenca la imatge de distribució. Un tall abans de validar-la ha recuperat l’aplicació de prova mantenint dues notes, el nom i la brillantor. |
| Canvi de ranura | Amb el carregador real en QEMU, l’aplicació de prova queda confirmada després de l’arrencada. Si falla el tàctil simulat torna a la ranura anterior. Amb la imatge de distribució, un tall abans de la confirmació fa tornar el carregador a la versió anterior. |
| C++ al Mac | Mateixos motors d’interfície, gestos, alarmes, signatura, àudio, paquets Bluetooth, notificacions ANCS i client TLS. S’han simulat els sensors i l’intercanvi de paquets. S’han rebutjat alteracions als 132 bytes de capçalera OTA i a la imatge. |
| Chrome i Python | 76 proves de navegador i quatre proves de l’eina de flaix amb esptool. Instal·lació, configuració, còpia de 32 MiB, restauració i esborrament selectiu amb dispositius sèrie de prova. S’ha comprovat que es rebutgen imatges incompatibles i es detecten errors de verificació. L’HTML local, el simulador i el portal s’han exercitat al navegador. |
| [Mica Web](mica-web.md) | Pantalles, gestos, configuració i Taller amb WASM. Perfil MWEB1 xifrat i verificat amb un segon lector, recuperació amb còpia, contrasenya incorrecta, dades alterades i conflicte entre finestres. Proves de l’origen local i de l’absència de captures involuntàries. |
| Mica Web i la veu | Passarel·la OpenClaw real i proveïdor Realtime de laboratori. Entrada sintètica per AudioWorklet al navegador i per l’entrada BLE del firmware amb 75 paquets ADPCM. Consentiment, subtítols, resposta parlada i mode de text. El micròfon físic del Mac i el compte de l’usuari queden pendents. |
| Mica Web i Casa | Home Assistant Core 2026.12.2 temporal amb TLS, credencial efímera, selecció d’entitats i control d’un ajudant. Flux MJPEG i alternativa JPEG des de la pantalla virtual. |
| Traspàs al rellotge | Chrome amb Web Serial i Web Bluetooth de laboratori contra una compilació Xtensa instrumentada. Perfil desat, bloquejat i recuperat abans de començar. Revisió, cancel·lació, control de versió, configuració del Wi-Fi, enllaç del pont, Casa, menú, miniapps i mascota. Quatre autoritzacions simulades per USB i vuit en el recorregut Bluetooth que inclou el Taller físic. Lectura després d’un reinici en fred. [Abast de l’emulació](../tests/qemu/README.md). |
| Miniaplicacions | Catàleg de nou paquets amb un màxim de vuit simultanis, 20.000 mutacions dels fitxers amb comprovacions de límits, persistència de comptadors, retirada, errors de desament i recuperació del muntatge. La prova Xtensa carrega les vuit apps locals, actualitza Gots d’aigua, amaga una drecera i comprova les dades després del retorn de versió. |
| Mascotes | La Xispa, en Troc i en Nuc es reprodueixen byte a byte a partir de les receptes. S’ha provat la importació de pelatge a partir d’una foto a Android, el Mac i el navegador. La prova Xtensa adopta la Xispa i en Troc pel servidor del firmware i torna a llegir la Xispa després del tall. S’han provat fulls sintètics transparents de 57 i 73 fotogrames i entrades invàlides. |
| [Casa](casa.md) | Servidor de Home Assistant Core 2026.12.2 temporal i client real TLS de l’ESP32-S3 a QEMU. Lectura de 21,7 °C, una encesa i una apagada amb verificació. Usuari de només lectura, clau revocada, CA incorrecta, estat desconegut i eliminació. Configuració per Bluetooth emulat, WKWebView i panell simulat. Giny des de les quatre esferes. |
| Càmeres | Fotogrames sintètics de colors diferents rebuts i descodificats a QEMU. MJPEG a 320 × 240, captures a 400 × 300 per selecció o quan falta el vídeo, rebuig d’una clau revocada i retorn de la memòria. En proves locals, 6.000 mutacions de JPEG, 2.500 intercanvis de fotogrames entre dos fils, ampliació, gestos, bloqueig i caducitat als 45 segons. |
| Alarmes | Proves del calendari de la Mica en vuit zones, canvis d’hora i persistència. Android 14 emulat amb alarmes exactes, aturada i ajornament en els dos sentits amb pantalla bloquejada i una segona app de prova. Simulador al navegador. Lògica de Pocket a Swift, comprovació de tipus de l’adaptador d’AlarmKit contra les declaracions de l’SDK, sense execució a l’iPhone. |
| Taller de Pocket | WebView d’Android i WKWebView al Mac. Creació, col·lecció, portada, retirada, reobertura i 325 fragments de dades idèntics a l’original amb interlocutor BLE simulat. A Android també s’ha creat en Troc amb el pont i Qwen3 local. |
| Esborranys | 35 casos compartits en quatre llengües amb expressions horàries, dia de la setmana, dates ambigües i canvi d’hora. Fitxer ICS, canvis manuals i confirmació al calendari amb dades de prova. |
| Agent amb veu local | Passarel·la OpenClaw 2026.12.12 aïllada, identitat vinculada, Whisper Large v3 Turbo Q5, Ollama amb Qwen3 4B Instruct i veu Montse. El client C++ ha enviat àudio sintètic per TLS i rebut text i veu. La retranscripció de la resposta confirma «Bon dia, 2 més 2 és 4». Aquesta execució local amb el pont empaquetat ha durat 31,52 segons. La latència depèn del model, la xarxa i l’equip. |
| Ordres de veu | Proves amb veus sintètiques de macOS en català, castellà, anglès i italià. Després d’ajustar les regles s’ha reconegut l’ordre esperada en 88 de 88 casos, incloses 16 alarmes amb comprovació de l’hora i 12 preguntes d’agenda. Són frases conegudes de regressió, sense soroll ni micròfon físic. No mesuren la precisió del dictat lliure. |
| Notes i dades locals | Una gravació de mostra s’ha codificat en Opus, transcrit amb Whisper i consultat amb el client C++. També s’ha demanat el valor simulat de la bateria i s’ha comprovat la resposta de veu. |
| Pocket i pont | S’han activat i revocat invitacions al client Swift al Mac i a Android emulat amb TLS real. El dictat s’ha provat amb el pont empaquetat, l’agent OpenClaw aïllat i Ollama. Rebuig d’invitacions vençudes, duplicades o revocades i de certificats incorrectes. |
| Realtime Talk | Passarel·la i autenticació reals. Proveïdor de veu de prova. No s’han fet trucades a proveïdors comercials amb claus personals. |
| [Bluetooth virtual](bluetooth.md) | L’APK signat del paquet ha passat la vinculació amb PIN, LE Secure Connections, MTU 247, rellotge en hora, adopció d’en Troc en 325 fragments, alta i retirada de Gots d’aigua, nota idèntica amb marca, agenda i cancel·lació, avisos filtrats, revocació amb el canell bloquejat i reconnexió sense repetir el PIN. El perifèric executa els gestors del firmware al Mac amb Bumble i el controlador netsim. |
| Veu per Bluetooth virtual | Prova de l’agent local a la RC4. Petició sense consentiment aturada a Pocket. Després, dictat amb el pont empaquetat, consulta de la bateria simulada del 71 % i pregunta de càlcul a la passarel·la OpenClaw local. S’ha rebut el resultat correcte en text al canell. El torn de l’agent ha trigat uns 28 segons després de la captura sintètica. La lectura en veu alta de Pocket estava desactivada. |
| Android | APK signat i instal·lat en emulador Android 14. Intercanvi d’àudio de referència, reproducció, importació, marques, gravació en segon pla, interrupció del procés, recuperació i ordres. Calendaris de prova, canvi d’hora, avís previ, retirada, desconnexió des de la notificació i servei en segon pla. Sense telèfon BLE físic. |
| macOS | Aplicació universal, signatura local verificada, interfície SwiftUI, proves de biblioteques i conversors. Síntesi en català i consulta real a Open-Meteo. |
| iOS i watchOS | Projectes i codi font. Proves de la part comuna al Mac, ANCS simulat, model 3D de RealityKit, vistes del rellotge i intervals de son amb dades de prova. Sense Xcode complet, SDK d’iPhone o de watchOS. Falten la compilació, la signatura i les proves amb ARKit, HealthKit, WatchConnectivity i els dispositius reals. |

**Incidències de laboratori de la RC6.** En les primeres execucions de Bluetooth amb Android 14 s’ha esgotat una espera de l’ajornament des de la notificació i en una altra s’ha tancat la instrumentació després de canviar Casa. Les compilacions tenien vuit fitxers interns idèntics i empremtes de paquet diferents. Amb l’APK final fixat per SHA-256, tres arrencades consecutives en emuladors nous han completat tot el recorregut, incloses les alarmes i Casa. S’ha afegit la recollida del motiu de sortida als errors de netsim. La causa dels dos incidents inicials continua pendent. Cal repetir l’ajornament, els canvis de Casa i les reconnexions amb la placa i el telèfon reals.

En una execució de la prova de Casa a QEMU, amb altres emuladors actius, s’ha superat l’espera de 240 segons després de comprovar l’apagada del llum. La prova separada ha completat els controls d’accés, les càmeres i l’alliberament de memòria. No s’ha modificat el temps límit.

**Antecedent d’Android.** En una arrencada de l’emulador amb la RC5 la instrumentació local s’ha tancat amb `Process crashed.` abans d’informar dels resultats. Amb el mateix APK, cinc arrencades noves han completat les quatre comprovacions i la prova Bluetooth ha funcionat. S’ha afegit la recollida del motiu de sortida i s’ha corregit l’espera entre emuladors consecutius. Es desconeix la causa del tancament. Cal repetir la prova d’estabilitat amb el telèfon físic.

Les [instruccions de desenvolupament](desenvolupament.md) permeten repetir les proves. Els resultats locals no acrediten una execució de GitHub Actions. No hi ha publicació en botigues, a GitHub Pages ni cap OTA enviada a rellotges.

## Memòria de la RC6

| Mesura | Resultat de laboratori |
|---|---|
| Imatge compilada | El recompte d’Arduino és de 2.481.579 bytes. El binari d’instal·lació inclou alineació i ocupa 2.481.824 dels 4.718.592 bytes de cada ranura. Hi queda un 47,4 % de marge. |
| Variables globals i estàtiques | 89.844 dels 327.680 bytes del recompte d’Arduino. Són 31.592 bytes menys que els 121.436 de la RC2. S’han traslladat recursos gràfics a la PSRAM. L’espai restant també l’utilitzen el sistema, les piles i els buffers durant l’ús. |
| Espai compartit amb notes a QEMU | Amb vuit apps, una mascota completa, estat desat i menú personalitzat, l’espai lliure va passar de 16.531.456 a 16.470.016 bytes. Després de retirar apps i mascota, va tornar a 16.531.456. Són 60 KiB de diferència en aquesta execució. El recompte per blocs varia amb les escriptures i els fitxers previs. |
| RAM a QEMU | Abans i després de les instal·lacions, la PSRAM lliure va passar de 5.929.056 a 5.861.792 bytes. Amb el panell de prova obert i les apps instal·lades quedaven 82.972 bytes de RAM interna. El mínim acumulat en aquell moment era de 57.716 bytes. |
| Càmeres a QEMU | En una arrencada separada de les proves del panell, amb les rutines de pantalla de prova, hi havia 8.009.172 bytes de PSRAM lliures abans i després de les tres sessions. Les imatges i el descodificador reserven uns 740 KiB només durant la visualització. El mínim acumulat de RAM interna lliure a la tercera sessió va ser de 53.728 bytes. La tasca de xarxa es va tancar en 249 ms per al flux i en 44 i 40 ms per a les captures, segons el rellotge emulat. |

Són mostres amb perifèrics de prova. Queden pendents els pics de consum amb les ràdios físiques, la captura i la pantalla reals. A **Taller → Apps → Memòria i espai** pots prendre lectures quan tinguis la placa. Repeteix-les en fred i després d’alternar consultes de veu, transferències, gravacions, suspensió i actualitzacions.

## Protocol de recepció de la placa

Abans de començar, anota la revisió impresa de placa i bateria, versió, hash del firmware, navegador i sistema operatiu. No incloguis el número de sèrie, la MAC, àudios personals ni credencials als informes que hagis de compartir.

1. Confirma la referència **ESP32-S3-Touch-AMOLED-1.75C**, la capacitat de 32 MiB i el cable USB de dades. [Documentació del fabricant](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C). Fes i verifica una còpia completa amb el nom original. Reserva una unitat sense dades personals per a les proves de recuperació.
2. Fes una primera instal·lació des de l’HTML autònom amb música. Comprova l’MD5 de cada segment a l’instal·lador i l’empremta del firmware a `USB/images/manifest.json`. Arrenca sense prémer BOOT. Obre **Configura → Comprova la placa**.
3. Per a una prova registrada, obre **Configura → Prova guiada de la 1.75C**. Selecciona un minut i inicia la prova. Es comproven l’empremta SHA-256 de la imatge activa, les dades dels components i els comptadors. En acabar, comprova els cinc punts a mà i desa l’informe JSON. Qualsevol punt pendent o fallit deixa el resultat global sense aprovar.

També pots fer la prova des del terminal. Des de l’arrel del paquet, amb Python 3.10 o posterior, substitueix `PORT` pel port correcte. Mantén l’USB connectat durant el mostreig i fes la prova de bateria quan s’hagi acabat.

```sh
python3 -m venv ../mica-usb-env
. ../mica-usb-env/bin/activate
python -m pip install -r USB/requirements-flash.txt
python USB/flash.py list
python USB/qualify.py --port "$PORT" --seconds 60 --manual --version 0.9.0-rc6 --out board.json
```

4. Durant els 60 segons mou la placa, fes tocs a l’esfera i torna a la pantalla principal. En acabar el mostreig segueix les preguntes. Cal que els fotogrames i els comptadors de tàctil i moviment avancin, que els components declarin disponibilitat, que la gravadora estigui en repòs i que no hi hagi reinicis ni una actualització pendent. Si falta un criteri, conserva l’informe, corregeix la causa i genera un altre informe amb un nom diferent.
5. Torna a instal·lar sense música. Confirma que es mantenen idioma, brillantor, notes i biblioteca. Comprova el procediment de [recuperació USB](guia.md) en una unitat de prova.

## Matriu de sortida sobre maquinari real

Registra per a cada combinació de placa, bateria i muntatge el resultat, incidències i responsable. Repeteix la validació amb la compilació final signada.

| Àrea | Prova d’acceptació pendent |
|---|---|
| Pantalla i tàctil | Obre totes les apps, quatre esferes i quatre idiomes. Comprova les vores, fluïdesa, transicions, color, lectura sota llum natural, brillantor, repòs, despertar i desplaçament del contingut en mode sempre actiu. |
| Alimentació | Inici per USB i amb bateria. Càrrega, desconnexió, autonomia real en ús, repòs, AOD, conversa i gravació. Verifica tensió, nivell, temperatura i apagada controlada amb el muntatge definitiu. |
| Rellotge | Ajust manual, sincronització després d’una pèrdua d’alimentació, canvi de dia i horari, alarma, temporitzador, cronòmetre, avisos i ajornament. Comprova el comportament sense Wi-Fi, en silenci i amb PIN. |
| Micròfons i altaveu | Enregistra parla a cada micròfon, escolta els dos canals en mode estèreo i comprova soroll, saturació i salts. Verifica la reproducció de notes, música i veu, l’eco i la interrupció amb BOOT. |
| Emmagatzematge | Cicle de gravació fins a omplir la partició, marques, exportació i escolta completa. Prova recuperació després d’un tall en una placa de laboratori i conserva la font fins a comprovar les còpies. |
| Mica Web | En un Mac amb Chrome, obre el perfil, prova el micròfon i un servidor de prova, vincula el rellotge amb el PIN i compara els codis del Taller. Comprova l’inventari, la veu, el traspàs per Bluetooth i USB, la persistència després d’apagar i la reconnexió de Pocket. Rebutja una transferència i interromp-ne una altra. |
| Ràdios | Wi-Fi de 2,4 GHz, canvi de xarxa, absència de cobertura i reconnexió. Bluetooth amb Android i iPhone, permisos revocats, agenda, trucades, avisos i exportació. Dues unitats per a Òrbita. |
| IA | Dictat de veu real, idioma local, latència en calent i fred, permisos limitats d’agent, anul·lació, pèrdua de xarxa i resposta llarga. Sense accions locals fins a confirmar. Utilitza credencials de prova. |
| Seguretat | PIN erroni, repòs durant notes i veu, revocació de parells, portal tancat, actualització aliena i de revisió anterior rebutjades, esborrament de dades i restauració verificada. |
| Actualització | Instal·la un paquet de prova signat i comprova la ranura confirmada. En una placa de laboratori prova retorn per fallada i per tall abans de validar. [Referència OTA d’ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html). |
| Casa | Amb el mòbil apagat, obre el giny, consulta un sensor, canvia un ajudant de prova i comprova la lectura posterior. Rebutja una ordre i simula pèrdua de cobertura. Revisa la tornada a Bluetooth, la retirada del giny i la revocació del testimoni. |
| Càmera | Cronometra l’arrencada, mesura el retard, la fluïdesa, la memòria i el consum en vídeo i en captures. Prova aturada manual, pèrdua de xarxa, alarma, repòs, bloqueig i expiració. Verifica que desapareix la imatge i el servidor deixa de rebre peticions. |
| Taller | Instal·la per torns totes les miniaplicacions des de Pocket i des del panell, obre-les i desa puntuacions. Cancel·la una substitució de mascota, talla l’enllaç, torna a provar-la i compara el CRC. Comprova l’esfera, la veu i la persistència després de reiniciar. Retira les apps i la mascota i torna a mesurar l’espai. |
| Resistència | Cicles de repòs i activació i una jornada completa alternant tasques. Mesura consum, memòria lliure i mínims, errors, reinicis i pèrdua de dades. Estableix els objectius d’autonomia del producte amb la bateria definitiva. |

Per distribuir en sèrie, tanca les incidències i les comprovacions de [privacitat i claus](privacitat.md), revisa [les llicències](credits.md), l’ús comercial de les API i els requisits del producte i del mercat. Conserva una còpia de recuperació, el manifest signat de la versió que publiquis i els informes de laboratori. La candidata actual no substitueix aquesta validació.
