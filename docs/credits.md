# Crèdits i llicències

[micaOS](https://github.com/borborborja/micaOS) té repositori propi i conserva l’historial original. És una continuació oberta de [HaloWatch](https://github.com/PopaSpinka/HaloWatch) de PopaSpinka i del treball previ al [fork de borborborja](https://github.com/borborborja/HaloWatch). Conserva el motor Halo, els controladors, els gestos, recursos, pantalles i eines d’aquests projectes. El codi propi i HaloWatch es distribueixen amb la [llicència MIT](../LICENSE). Les marques pertanyen als seus titulars.

## Recursos del rellotge

Els dibuixos de la Mica i els seus estats es generen a partir de formes i píxels del programa. Les captures de la documentació provenen de les proves de micaOS. [Nuv1](https://nuv1.com/) ha servit de referència funcional. No se n’han incorporat el personatge, recursos, codi, serveis o comptes. Relacions i límits a [Funcions](funcions.md).

- [Google Sans Flex](https://github.com/google/fonts/tree/main/ofl/googlesansflex), de Google. Glifs rasteritzats per al motor Halo. [SIL OFL 1.1](../licenses/GoogleSansFlex-OFL.txt).
- [Font Awesome Free](https://fontawesome.com/license/free), de Fonticons, Inc. Icones convertides a màscares, redimensionades i acolorides. Icones [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) i tipografia [OFL](../licenses/FontAwesome.txt).
- La seqüència de l’ES8311 es basa en el controlador d’Espressif. La configuració de rellotge i micròfons es basa en el [controlador ES7210 d’Espressif](https://github.com/espressif/esp-adf/blob/master/components/esp_codec_dev/device/es7210/es7210.c) i l’[esquema de la 1.75C](https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75C/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf). Els pins i la seqüència de pantalla provenen dels [exemples de Waveshare](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C). [Apache 2.0](../licenses/Apache-2.0.txt).
- La fotografia `docs/board.webp` del repositori és de [Waveshare](https://www.waveshare.com/esp32-s3-touch-amoled-1.75c.htm) i s’hi conserva per identificar el model.

HaloWatch reconeix les referències de [Compose for Wear OS](https://github.com/androidx/androidx) per a les corbes, el moviment, els indicadors i la navegació, [Horologist](https://github.com/google/horologist) per al reproductor i les animacions, [wear-os-samples](https://github.com/android/wear-os-samples) per a la composició i [PebbleOS](https://github.com/coredevices/PebbleOS) per a transicions en microcontroladors. Aquests projectes es publiquen sota Apache 2.0. Els colors i les proporcions també prenen referències de [Material Design 3](https://m3.material.io) i les guies públiques de Wear OS.

## Taller de mascotes

El generador de peces, els catorze cossos, els fotogrames d’exemple i les miniaplicacions són del projecte. La captura del taller d’en Nuc i els seus colors utilitzen la [fotografia de Karen Arnold](https://commons.wikimedia.org/wiki/File:Bernese-mountain-dog.jpg) (CC0). Els fitxers de la Xispa, en Nuc i en Troc són exportacions del taller de Pocket. Per a en Troc es va provar el selector de peces amb Qwen3 local. El lector dels fulls de Pets permet convertir recursos propis. El paquet no inclou cap mascota ni codi de ChatGPT. micaOS és un projecte independent.

## Biblioteca opcional

Fragments de vint segons de gravacions de [Musopen](https://musopen.org) disponibles a Wikimedia Commons, retallats i convertits per a la reproducció local.

| Obra | Intèrpret | Llicència de la gravació |
|---|---|---|
| [Erik Satie · Gymnopédie núm. 1](https://commons.wikimedia.org/wiki/File:Erik_Satie_-_gymnopedies_-_la_1_ere._lent_et_douloureux.ogg) | Robin Alciatore | Domini públic |
| [J. S. Bach · Variacions Goldberg, ària](https://commons.wikimedia.org/wiki/File:Bach,_Goldberg_Variations,_Aria_(Musopen_version).ogg) | Shelley Katz | CC0 1.0 |
| [L. van Beethoven · Sonata núm. 8 «Patètica», II. Adagio cantabile](https://commons.wikimedia.org/wiki/File:Beethoven,_Sonata_No._8_in_C_Minor_Pathetique,_Op._13_-_II._Adagio_cantabile.ogg) | Paul Pitman | CC0 1.0 |
| [F. Chopin · Nocturn op. 15 núm. 1](https://commons.wikimedia.org/wiki/File:Chopin_-_Nocturne_Op._15_no._1_in_F_major.ogg) | Luke Faulkner | CC0 1.0 |

## Programari i serveis

- Pocket per Android llegeix els QR amb [ZXing Core 3.6.0](https://github.com/zxing/zxing) ([Apache 2.0](../licenses/Apache-2.0.txt)). Per al node d’OpenClaw utilitza [Java-WebSocket 1.6.1](https://github.com/TooTallNate/Java-WebSocket) ([MIT](../licenses/Java-WebSocket-MIT.txt)) i [SLF4J 2.0.17](https://www.slf4j.org/) amb el registre desactivat ([MIT](../licenses/SLF4J-MIT.txt)).
- El rellotge utilitza [libsodium](https://github.com/jedisct1/libsodium) ([ISC](../licenses/libsodium-ISC.txt)) per a la identitat del node, [cJSON](https://github.com/DaveGamble/cJSON) ([MIT](../licenses/cJSON-MIT.txt)) per als missatges i [dr_mp3](https://github.com/mackron/dr_libs) ([MIT-0](../licenses/dr_mp3-MIT-0.txt)) per escoltar les respostes de veu.

- [ICAL.js 2.2.1](https://github.com/kewisch/ical.js/tree/v2.2.1), © Philipp Kewisch i col·laboradors. Mica Web i Pocket utilitzen la distribució original `dist/ical.es5.min.cjs` en un procés de lectura separat. [Llicència MPL 2.0](../licenses/ical-js-MPL-2.0.txt) i [paquet original amb el codi font](../licenses/ical.js-2.2.1.tgz) a `package/lib/ical`. També es pot [baixar el paquet publicat a npm](https://registry.npmjs.org/ical.js/-/ical.js-2.2.1.tgz).
- [Arduino-ESP32 3.3.11](https://github.com/espressif/arduino-esp32/tree/3.3.11) i biblioteques del nucli, inclòs el codi [LGPL 2.1](../licenses/Arduino-ESP32-LGPL-2.1.md). [ESP-IDF](https://github.com/espressif/esp-idf), [Apache NimBLE](https://github.com/apache/mynewt-nimble), mbed TLS i altres components conserven les seves respectives llicències. El codi font i les [instruccions](desenvolupament.md) permeten reconstruir el firmware amb un nucli modificat i una clau pròpia, i instal·lar-lo per USB.
- [Opus 1.6.1](https://downloads.xiph.org/releases/opus/opus-1.6.1.tar.gz) de Xiph.Org i col·laboradors, [avís i llicència](../licenses/opus.txt). Còdec de les notes.
- [esptool-js](https://github.com/espressif/esptool-js) i dependències de l’instal·lador i del simulador. El paquet inclou els avisos a `USB/THIRD-PARTY.txt`. El client Python instal·la [esptool](https://github.com/espressif/esptool) i [pySerial](../licenses/pyserial.txt) de manera independent.
- [Whisper](https://github.com/openai/whisper) d’OpenAI, [MIT](../licenses/Whisper-MIT.txt). El paquet complet inclou el [model Large v3 Turbo multilingüe GGML Q5](https://huggingface.co/ggerganov/whisper.cpp/blob/5359861c739e955e79d9a303bcbc70fb988958b1/ggml-large-v3-turbo-q5_0.bin). El motor [whisper.cpp 1.9.2](https://github.com/ggml-org/whisper.cpp/tree/v1.9.2) i les dependències de l’executable de macOS tenen els avisos a `Pont/THIRD-PARTY.txt`.
- [h11](https://github.com/python-hyper/h11), sota llicència MIT, interpreta les peticions HTTP de Pocket al pont TLS. [jsQR](https://github.com/cozmo/jsQR), amb llicència Apache 2.0, s’utilitza al banc de proves de lectura dels codis QR.
- El visor de Casa utilitza [esp_jpeg d’Espressif](https://components.espressif.com/components/espressif/esp_jpeg/versions/1.3.1/readme) i el descodificador TJpgDec de la ROM de l’ESP32-S3. [Home Assistant](https://www.home-assistant.io/) s’executa per separat. El jardí animat de la demostració està dibuixat amb el codi del simulador.
- [Open-Meteo](https://open-meteo.com/) proporciona les previsions opcionals. Dades sota [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), amb selecció d’hores i conversió a la vista de la Mica. El servei gratuït està destinat a ús no comercial. Per a un producte comercial revisa [els termes del servei](https://open-meteo.com/en/terms) i contracta o allotja l’API que correspongui.
- OpenClaw, Ollama, models de conversa, serveis de tercers i veus del sistema s’instal·len o es contracten separadament. [QEMU d’Espressif](https://github.com/espressif/qemu) és una eina de prova externa GPL. El pedaç per al model de 32 MiB es distribueix amb els termes de QEMU, separat del codi del rellotge.

Inclou els avisos corresponents si redistribueixes el paquet o una compilació modificada. Abans d’una distribució pública, comprova els components exactes de la compilació, les seves llicències i els termes dels serveis activats.
