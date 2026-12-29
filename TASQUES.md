# micaOS · Seguiment del 17 de desembre de 2026

Seguiment de la versió candidata per a la Waveshare ESP32-S3 Touch AMOLED 1.75C. Les proves de programari i les de placa física es registren per separat.

## 1. Alarmes compartides amb el telèfon

- [x] Crear i editar alarmes compartides entre Mica Pocket i el rellotge. Conservar les hores programades si cau la connexió.
- [x] Quan sonin, aturar o ajornar la mateixa alarma als dos costats, encara que una ordre arribi tard o es repeteixi.
- [x] Triar on sona, el so del rellotge i l'avís visual. Oferir vibració al mòbil quan sigui compatible. La [placa de sèrie](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf) no documenta cap motor de vibració.
- [x] Explicar l'abast dels permisos per a les alarmes de les altres aplicacions.
- [ ] Verificar amb maquinari real el so, la suspensió, l'aturada bilateral i la reconnexió.

[Guia i límits de les alarmes](docs/pocket.md). Proves superades amb Android 14 emulat, una altra app d’alarma de prova, calendari en Swift i simulador web. Pendent validar en un iPhone i en un telèfon Android físic.

## 2. OpenClaw Realtime i connexió autònoma

- [x] Configurar el servei Realtime del mateix OpenClaw. Triar entre llegir la resposta i sentir la veu del servei.
- [x] Mostrar l'estat i la causa dels errors. Recuperar la connexió sense duplicar preguntes ni accions.
- [x] Permetre la connexió per Wi-Fi quan falti el mòbil. Avisar del consum i apagar la ràdio quan ja no calgui.
- [x] Verificar text, veu, interrupció i pèrdua d'enllaç en un Gateway de proves.
- [ ] Verificar a la placa els micròfons, l'altaveu, el canvi de ràdio i el consum.

[Configuració, permisos i modes de resposta](docs/openclaw.md#openclaw-realtime). Gateway OpenClaw real amb proveïdor de veu simulat. Verificats el client Apple a macOS i Android per Bluetooth emulat. Pendent validar l’àudio amb un proveïdor de producció.

## 3. Home Assistant sense telèfon

- [x] Instal·lar i desinstal·lar l'app des del Taller. Configurar el servidor, les entitats i una credencial revocable.
- [x] Connectar el rellotge directament a Home Assistant per Wi-Fi, consultar estats i controlar les entitats triades.
- [x] Afegir i treure un giny que s'obre lliscant des de l'esfera.
- [x] Verificar permisos, errors de xarxa, accions i eliminació de les dades amb un servidor aïllat.
- [ ] Verificar a la placa la navegació tàctil i la connexió a la xarxa domèstica.

El firmware Xtensa a QEMU ha accedit per TLS a un Home Assistant Core 2026.12.2 temporal. Ha comprovat l'estat d'un sensor, l'encesa i l'apagada d'un ajudant, els límits d'un usuari de només lectura, la revocació del testimoni i el rebuig d'un certificat incorrecte. També s'han provat el giny, els permisos i la configuració a Android emulat, al Mac i al panell de prova.

## 4. Vídeo d’una càmera de Home Assistant

- [x] Afegir càmeres de només lectura a Casa i obrir-les des del giny.
- [x] Mostrar MJPEG al rellotge i distingir-lo de les captures periòdiques quan no hi ha flux compatible.
- [x] Limitar el temps i la memòria. Aturar la transferència i retirar la imatge en sortir o bloquejar.
- [x] Verificar amb una càmera de laboratori i sense accedir a les imatges de casa.
- [ ] Mesurar a la placa la qualitat, la fluïdesa i el consum en una xarxa real.

[Guia de Casa i càmeres](docs/casa.md). A QEMU s’han comprovat els canvis de color dels fotogrames MJPEG, les captures automàtiques i explícites, el rebuig d’una clau revocada i la recuperació de la PSRAM. El simulador i les proves d’interfície cobreixen l’ampliació, el compte enrere, l’aturada i el bloqueig.

## 5. Rellotge i personalització

- [x] Obrir dreceres i notificacions des de l’esfera amb tres combinacions de gestos, inclosa la del Pixel Watch.
- [x] Oferir una llanterna AMOLED amb nou combinacions de color i nivell, repòs automàtic i una plantilla editable.
- [x] Configurar el doble clic, el triple clic i la pulsació llarga de BOOT al rellotge, al web i al Taller.
- [x] Compartir la pantalla de Mica Web amb la previsualització de l’editor i portar el disseny de la prova al perfil del Mac.
- [ ] Mesurar resposta tàctil, llegibilitat i autonomia a la placa final.

## 6. Agenda i notes de reunió

- [x] Obrir una pregunta amb un toc al micròfon quan la veu estigui connectada.
- [x] Prioritzar la reunió en curs o la propera cita, amb accés directe a preparar una nota.
- [x] Pausar i reprendre la gravació, aturar el micròfon i conservar les marques.
- [x] Passar notes al Mac per Bluetooth, transcriure localment, editar i revisar el fragment que s’envia a OpenClaw.
- [x] Preguntar per escrit a l’agent d’OpenClaw i llegir la resposta al rellotge virtual sense activar el micròfon ni l’altaveu.
- [x] Preparar una cita editable a partir del text i exportar-la en iCalendar.
- [ ] Verificar amb el micròfon, la ràdio i els altaveus finals la captura, la pausa, la represa i la transmissió d’una nota llarga.

## 7. Calendari

- [x] Navegar pel mes, la setmana, el dia, la llista i el detall d’una cita.
- [x] Llegir els calendaris seleccionats a Android i Apple i combinar-los amb fonts iCal i CalDAV.
- [x] Descobrir col·leccions per HTTPS, tractar recurrències i cancel·lacions i protegir les dades d’accés al client.
- [x] Provar fitxers locals al navegador i l’enviament de 96 cites amb Bluetooth emulat.
- [ ] Validar amb la placa i els telèfons físics el temps de sincronització, els avisos després de repòs i l’impacte sobre l’autonomia.

[Guia del Calendari](docs/calendari.md).

Vegeu també les [proves de versió](docs/release-checks.md) i el [Taller de mascotes i miniapps](docs/taller.md).

## 8. Gestió i internet

- [x] Instal·lar i controlar el rellotge des del mateix HTML per USB o Bluetooth i recuperar un perfil xifrat.
- [x] Unificar l’editor de xarxes al panell, al navegador i a Pocket. Afegir, ordenar, actualitzar claus, fer una pausa i oblidar fins a cinc xarxes.
- [x] Cercar, afegir, triar la preferida i comprovar la Wi-Fi des del canell.
- [x] Migrar la xarxa anterior i limitar Casa per HTTP a la xarxa autoritzada. Separar el punt d’accés de configuració del punt d’accés del mòbil que dona internet.
- [ ] Validar amb la placa els temps de reconnexió, WPA2, WPA3 en els routers compatibles, els punts d’accés de telèfons, el consum i la tornada a Bluetooth. Validar l’app signada en un iPhone.

[Guia de connexions](docs/connexions.md) · [Validació](docs/release-checks.md)

## 9. Distribució i actualitzacions

- [x] Distribuir el sistema signat en un sol fitxer `.mica` i comprovar que el web, l’HTML autònom i el panell Wi-Fi utilitzen la mateixa imatge.
- [x] Preparar la compilació amb GitHub Actions, la signatura manual protegida, la publicació a Releases i el desplegament a Pages amb comprovació final del fitxer.
- [x] Cercar, baixar i confirmar una versió al canell amb Wi-Fi. Provar la recuperació amb fitxers malmesos, cancel·lacions i talls en emulació.
- [ ] Validar la instal·lació de la RC15 per USB i una actualització signada en una 1.75C real, amb proves de bateria, Wi-Fi i Bluetooth.
- [x] Crear el repositori independent micaOS amb tot el codi, configurar Pages amb Actions i reservar els entorns de signatura i desplegament a la branca main.
- [x] Verificar la [RC15 pública](https://github.com/borborborja/micaOS/releases/tag/micaOS-v0.9.0-rc15) per USB i OTA des de Pages amb l’ESP32-S3 emulat. El mateix fitxer signat es pot descarregar a Releases.
- [ ] Qualificar la primera versió estable sobre maquinari real i publicar-la pel mateix canal.

[Com actualitzar i publicar micaOS](docs/actualitzacions.md)
