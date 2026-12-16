# Validació de la candidata 0.9.0-rc3

**Decisió del 16 de desembre de 2026. Apta per començar les proves d’instal·lació en una Waveshare 1.75C de 32 MiB. Validació de producció pendent.** No hi ha una placa d’aquest model connectada a l’entorn de compilació. Per tant, les proves no acrediten la pantalla, el so, les ràdios, la càrrega, la temperatura ni l’autonomia de la unitat final.

## Què s’ha executat

| Entorn | Resultat i abast |
|---|---|
| Arduino ESP32 3.3.11 | Compilació Xtensa ESP32-S3 QIO amb PSRAM OPI. Imatge dins del límit de 4.718.592 bytes. Verificació del mapa i de l’embolcall d’actualització. |
| [QEMU ESP32-S3](../tests/qemu/README.md) | Arrencada de la imatge instal·lable fins als perifèrics de pantalla. LittleFS buit, reinici i rebuig d’un volum desconegut. En una compilació amb perifèrics de prova s’ha enregistrat, marcat, reproduït i recuperat àudio Opus després d’un tall i s’han conservat el PIN i un avís programat. |
| Punt d’accés simulat | Amb el servidor HTTP del firmware a la interfície interna de l’ESP emulat, cinc PIN incorrectes tanquen l’accés. El navegador gestiona les xarxes de mostra, les notes, els talls i el canvi de sessió. S’han llegit els dos QR dels píxels de la pantalla emulada i rebut una nota de cinc minuts, amb 302 pàgines Ogg i totes les sumes CRC correctes. |
| Actualització des del panell | S’ha rebutjat una signatura alterada i s’ha transferit i comparat cada byte de l’aplicació signada. Cancel·lar manté la ranura anterior. Confirmar arrenca la imatge de distribució. Un tall abans de validar-la ha recuperat l’aplicació de prova mantenint dues notes, el nom i la brillantor. |
| Canvi de ranura | Amb el carregador real en QEMU, l’aplicació de prova queda confirmada després de l’arrencada. Si falla el tàctil simulat torna a la ranura anterior. Amb la imatge de distribució, un tall abans de la confirmació fa tornar el carregador a la versió anterior. |
| C++ al Mac | Mateixos motors d’interfície, gestos, alarmes, signatura, àudio, paquets Bluetooth, notificacions ANCS i client TLS. S’han simulat els sensors i l’intercanvi de paquets. S’han rebutjat alteracions als 132 bytes de capçalera OTA i a la imatge. |
| Chrome i Python | Instal·lació, configuració, còpia de 32 MiB, restauració i esborrament selectiu amb dispositius sèrie de prova. S’ha comprovat que es rebutgen imatges incompatibles i es detecten errors de verificació. L’HTML local, el simulador i el portal s’han exercitat al navegador. |
| Agent amb veu local | Passarel·la OpenClaw 2026.12.12 aïllada, identitat vinculada, Whisper Large v3 Turbo Q5, Ollama amb Qwen3 4B Instruct i veu Montse. El client C++ ha enviat àudio sintètic per TLS i rebut text i veu. La retranscripció confirma «dos més dos és quatre». El temps de resposta d’aquesta prova en fred ha estat d’uns 30 segons. |
| Ordres de veu | Proves amb veus sintètiques de macOS en català, castellà, anglès i italià. Després d’ajustar les regles s’ha reconegut l’ordre esperada en 88 de 88 casos, incloses 16 alarmes amb comprovació de l’hora i 12 preguntes d’agenda. Són frases conegudes de regressió, sense soroll ni micròfon físic. No mesuren la precisió del dictat lliure. |
| Notes i dades locals | Una gravació de mostra s’ha codificat en Opus, transcrit amb Whisper i consultat amb el client C++. També s’ha demanat el valor simulat de la bateria i s’ha comprovat la resposta de veu. |
| Pocket i pont | S’han activat i revocat invitacions al client Swift al Mac i a Android emulat amb TLS real. El dictat s’ha provat amb el pont empaquetat, l’agent OpenClaw aïllat i Ollama. Rebuig d’invitacions vençudes, duplicades o revocades i de certificats incorrectes. |
| Realtime Talk | Passarel·la i autenticació reals. Proveïdor de veu de prova. No s’han fet trucades a proveïdors comercials amb claus personals. |
| Android | APK signat i instal·lat en emulador Android 14. Intercanvi d’àudio de referència, reproducció, importació, marques, gravació en segon pla, interrupció del procés, recuperació i ordres. Calendaris de prova, canvi d’hora, avís previ, retirada, desconnexió des de la notificació i servei en segon pla. Sense telèfon BLE físic. |
| macOS | Aplicació universal, signatura local verificada, interfície SwiftUI, proves de biblioteques i conversors. Síntesi en català i consulta real a Open-Meteo. |
| iOS i watchOS | Projectes i codi font. Proves de la part comuna al Mac, ANCS simulat, model 3D de RealityKit, vistes del rellotge i intervals de son amb dades de prova. Sense Xcode complet, SDK d’iPhone o de watchOS. Falten la compilació, la signatura i les proves amb ARKit, HealthKit, WatchConnectivity i els dispositius reals. |

Les [instruccions de desenvolupament](desenvolupament.md) permeten repetir les proves. Els resultats locals no acrediten una execució de GitHub Actions. No hi ha publicació en botigues, a GitHub Pages ni cap OTA enviada a rellotges.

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
python USB/qualify.py --port "$PORT" --seconds 60 --manual --version 0.9.0-rc3 --out board.json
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
| Ràdios | Wi-Fi de 2,4 GHz, canvi de xarxa, absència de cobertura i reconnexió. Bluetooth amb Android i iPhone, permisos revocats, agenda, trucades, avisos i exportació. Dues unitats per a Òrbita. |
| IA | Dictat de veu real, idioma local, latència en calent i fred, permisos limitats d’agent, anul·lació, pèrdua de xarxa i resposta llarga. Sense accions locals fins a confirmar. Utilitza credencials de prova. |
| Seguretat | PIN erroni, repòs durant notes i veu, revocació de parells, portal tancat, actualització aliena i de revisió anterior rebutjades, esborrament de dades i restauració verificada. |
| Actualització | Instal·la un paquet de prova signat i comprova la ranura confirmada. En una placa de laboratori prova retorn per fallada i per tall abans de validar. [Referència OTA d’ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html). |
| Resistència | Cicles de repòs i activació i una jornada completa alternant tasques. Mesura consum, memòria lliure i mínims, errors, reinicis i pèrdua de dades. Estableix els objectius d’autonomia del producte amb la bateria definitiva. |

Per distribuir en sèrie, tanca les incidències i les comprovacions de [privacitat i claus](privacitat.md), revisa [les llicències](credits.md), l’ús comercial de les API i els requisits del producte i del mercat. Conserva una còpia de recuperació, el manifest signat de la versió que publiquis i els informes de laboratori. La candidata actual no substitueix aquesta validació.
