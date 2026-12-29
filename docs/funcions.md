# Què pots fer amb la Mica

El punt de partida són les funcions que descriu [Nuv1](https://nuv1.com/). micaOS n’ofereix una implementació independent i oberta al voltant d’un personatge de píxels i de la veu. La placa i les aplicacions comparteixen protocols propis. No es pot vincular una placa amb micaOS a l’app oficial de Nuv1 ni instal·lar actualitzacions d’un producte a l’altre.

Del [Muse Charm](https://www.meta.com/muse-charm/) i les seves [notes de reunió](https://www.meta.com/help/muse-charm/1170061678695896/) hem pres com a referència l’accés a la veu, la consulta del dia i la possibilitat d’interrompre i reprendre una gravació. A micaOS pots triar l’agent i revisar el text abans d’enviar-lo.

La taula indica el que s’ha implementat. Per saber què s’ha arribat a validar, consulta [les proves de la candidata](release-checks.md).

## Rellotge sense telèfon

Funcions de referència a [On its own](https://nuv1.com/on-its-own/), [Character](https://nuv1.com/character/) i la [guia de Nuv1](https://nuv1.com/guide/).

| Funció | Implementació a micaOS |
|---|---|
| [Connexions](connexions.md) | Gestió per USB o Bluetooth des de l’instal·lador, panell propi amb PIN i Pocket. Fins a cinc Wi-Fi de 2,4 GHz, ordre de preferència, cerca, prova, pausa i eliminació. El punt d’accés del mòbil permet compartir internet sense Pocket. |
| Primer ús | Web Serial per USB, configuració amb QR i PIN sense compte, hora manual o sincronitzada per xarxa, USB o Bluetooth. |
| Personatge | Llavor original amb brot, expressions de píxel o formes arrodonides. Mira, parpelleja, reacciona al moviment, al tacte, a les carícies, al nivell de bateria, al moment del dia i a la conversa. |
| Mascota pròpia | Una animació de píxels creada al [taller](taller.md), amb reaccions al tacte i a la conversa i fins a setze direccions de mirada. Funciona sense xarxa després d’adoptar-la. |
| Miniaplicacions | Fins a vuit paquets de dades, amb pantalles, botons, comptadors i temporitzadors mentre són oberts. Es poden afegir, actualitzar o esborrar per Bluetooth o pel panell. Set dreceres del sistema es poden amagar. |
| [Casa](casa.md) | Aplicació instal·lable, giny accessible des de totes les esferes i connexió directa per Wi-Fi a Home Assistant. Fins a sis entitats, consulta de sensors i encesa o apagada amb confirmació. |
| Càmeres | Visor MJPEG de Home Assistant i captures JPEG cada tres segons, sense àudio. Ampliació tàctil i límit de 45 segons. |
| Comportament | Una xarxa petita amb pesos definits al codi escull un estat. Els hàbits persistents varien amb les interaccions i el ritme del dia. Pot llegir, fer bombolles, esmorzar, taral·lejar o mirar les estrelles. No s’escolta el micròfon en repòs. |
| Avui | Salutació en despertar, data, previsió i targeta de la reunió en curs o de la propera cita amb accés a la gravadora. Si no hi ha actes, recordatori o alarma diària. |
| [Inici](gestos.md) | Editor al canell i arrossegament a Pocket, Mica Web i el panell Wi-Fi. Afegeix, amaga i reordena fins a deu esferes i deu ginys. Sincronitza amb confirmació i comprovació de l’ordre desat. |
| Sis esferes integrades | Mica, Halo, Agulles, Matriu, Brisa i Anells. Repòs amb menys llum, actualització per minuts i desplaçament del contingut. |
| [Pomodoro](pomodoro-tasques.md) | App opcional i giny per a blocs de concentració i pauses, amb durades, so i nombre de rondes configurables. |
| [Tasques](pomodoro-tasques.md) | App opcional amb 24 tasques locals, venciments, prioritat i giny. Sincronització manual amb una col·lecció CalDAV que admeti VTODO. |
| [Esferes i apps MICA2](mica2.md) | Quatre esferes personalitzades addicionals. Apps amb pantalles, variables guardades i accions tàctils. Set plantilles, editor visual web, compilador local i format obert. |
| [Dreceres i notificacions](gestos.md) | Tres distribucions de gestos verticals. Accés a Apps, ajustos, silenci, estalvi, brillantor i accions de BOOT. Llista de deu notificacions, lectura, eliminació individual o conjunta i rebuig de trucades autoritzades. |
| [Llanterna](gestos.md) | Llum blanca, càlida o vermella en tres intensitats, controls ocultables i pausa automàtica. Versió integrada i plantilla editable. |
| [Botó BOOT](boto.md) | Assignació independent de dos clics, tres clics i pulsació llarga. Obre una app pel seu identificador, canvia d’esfera o inicia un torn de veu, entre altres opcions. |
| Personalització | Nom, cinc colors, estil de personatge, català, castellà, anglès i italià, brillantor, volum, espera, sempre activa, apagada, estalvi i silenci. |
| Rellotges | Alarma diària i alarmes d’un sol ús amb tres melodies i mode visual, compte enrere, cronòmetre amb parcials, ajust de data, hora i zona, sis avisos locals persistents amb opció d’ajornar-los. |
| Veu en un toc | Amb la veu connectada, el micròfon de l’esfera Mica inicia la captura. Tocar el nom obre l’assistent. |
| Notes | Veu, reunió, idea, somni i estèreo. Pausa amb micròfon apagat, represa i desament al cap de quinze minuts en pausa. Marques, forma d’ona, indicador de temps i espai, reproducció, salts de quinze segons en Opus, esborrament i intent de recuperació si es talla l’alimentació. |
| Capacitat | Fins a 99 notes. Aproximadament dues hores en total amb la partició buida i el format de veu comprimit. L’estèreo PCM ocupa molt més. |
| Panell temporal | Punt d’accés Wi-Fi amb dues pantalles QR, PIN, cerca de xarxes, ajustos, escolta, descàrrega Ogg Opus o WAV, marques, eliminació i actualització OTA signada amb confirmació i doble ranura. |
| Dues plaques | Òrbita per ESP-NOW, comparació d’un codi amb l’altra persona, salutació, record de l’última amistat i partida compartida. Mode d’entrenament amb una sola placa. |
| Reproductor | Biblioteca local opcional de música de HaloWatch. |
| Protecció | Bloqueig físic, PIN opcional, text privat ocult en repòs i recuperació USB. La memòria flaix no està xifrada. |

| Carícia | Somni | Reproducció | Avís |
|---|---|---|---|
| ![Reacció](previews/pixel-joy.png) | ![Nota de somni](previews/dream.png) | ![Marques](previews/playback.png) | ![Confirmació](previews/voice-alert.png) |

## Veu i aplicacions

Funcions de referència a [The app](https://nuv1.com/app/) i [AI and privacy](https://nuv1.com/ai/).

| Funció | Implementació a micaOS |
|---|---|
| Parlar des del canell | Prem per parlar amb el mòbil o el pont. El pont admet també conversa contínua, silenci i interrupció. Anell de temps i de nivell, estat de transcripció, veu, subtítols i lectura paginada. |
| OpenClaw | Agent per WebSocket amb identitat revocable, Realtime Talk amb passarel·la i alternativa HTTP de conversa. Configura eines i límits a la passarel·la. |
| Sense model de conversa | Dictat amb Whisper i ordres locals al pont. A Pocket pots escriure ordres i utilitzar el dictat local si el sistema el proporciona. |
| Models i claus | Ollama local al pont, Apple Intelligence en entorns compatibles, OpenAI, OpenRouter, Anthropic, OpenClaw o servei compatible. No s’hi inclou cap subscripció ni clau d’API. |
| Accions | Temporitzadors, alarmes puntuals i diàries, avisos amb termini, compra, recordatoris, memòria, diari i esborrany de cita. Les ordres locals que escriuen dades demanen confirmació. Les eines d’un agent tenen els permisos configurats a l’agent. |
| Aplicacions | Android, macOS i projectes per a iPhone i Apple Watch. Ajustos de nom, estil, esfera, color i idioma del rellotge. |
| Alarmes compartides | Horaris, aturada i ajornament entre Pocket i la Mica. A Android es pot afegir la propera alarma d’una altra app compatible. |
| Disseny de mascotes | Creació local amb descripció o foto, proposta opcional del model a Pocket, peces combinables, dibuix píxel a píxel, animació, importació de fulls propis de Pets, col·lecció de Pocket i exportació. |
| Informació del rellotge | Preguntes sobre l’hora, la data, la bateria o el temps. El rellotge només facilita la dada demanada dins del torn de veu. |
| Accés des del mòbil | Invitació privada per accedir al pont amb certificat verificat. Dictat opcional de les preguntes del canell al pont i conversa amb l’agent. |
| Notes i consultes | Gravació també al telèfon, importació Bluetooth o fitxer, transcripció local, marques, edició, etiquetes, cerca local per veu en notes autoritzades, resum per parts i consultes sobre fins a quatre notes amb referències. |
| [Calendari](calendari.md) | Vistes de mes, setmana, dia i llista. Calendaris del sistema a Pocket, subscripcions de lectura iCal i CalDAV, i fitxers .ics a Mica Web. Fins a 96 cites de 90 dies al canell. |
| Avui i notificacions | Fins a deu cites de les pròximes 24 hores amb selecció de calendaris, lloc opcional, actualització automàtica, avís previ de 5, 10, 15 o 30 minuts i consulta de veu. Previsió, selecció d’aplicacions, control del text visible i rebuig de trucades quan el sistema ho permet. Android permet [respondre, veure imatges i retirar notificacions](notificacions.md) en apps compatibles. iOS utilitza ANCS. |
| Còpies i configuració | Eines obertes de navegador i terminal. Còpia i restauració completa, comprovació d’escriptura i diagnòstic de placa. |

## Al navegador

A [Mica Web](mica-web.md) el rellotge i l’editor comparteixen pantalla. La prova sense connexió exporta el disseny xifrat. L’app del Mac permet provar els serveis reals i passar el perfil a la placa per Bluetooth o USB.

- [Calendari](calendari.md) amb subscripcions iCal i CalDAV, lectura local de fitxers `.ics` amb recurrències i fins a deu esborranys puntuals exportables.
- Gravadora amb el micròfon del Mac, fins a dotze notes i trenta minuts en total. WAV i marques exportables.
- Importació de notes del rellotge per Bluetooth o fitxer, dictat amb Whisper local, edició, fragments destacats i resum opcional amb l’agent d’OpenClaw.
- Preguntes escrites a l’agent d’OpenClaw amb lectura per pàgines al rellotge virtual i sense activar l’àudio.
- Esborrany d’una cita a partir de text seleccionat. Cal revisar i confirmar abans d’afegir-la.

## Diferències que convé conèixer

La Mica es dibuixa amb píxels i formes simples. Les expressions es calculen amb l’estat de la conversa i el contingut del text. La temporització dels subtítols és aproximada. El model lleuger del personatge no pot mantenir converses per si sol. Cal tenir a l’abast el pont o Pocket amb un motor compatible.

El firmware no necessita iniciar sessió. Les dades de cada client es mantenen per separat. Els tipus de notes es poden triar en gravar i les etiquetes són editables. A macOS hi ha una vista tridimensional amb RealityKit. El projecte iOS incorpora la col·locació de la figura a l’espai amb ARKit. El de watchOS té gestos, corona, activitats i adaptació opcional a les dades de son. L’aplicació d’Apple Watch comparteix l’aparença amb l’iPhone. No substitueix les funcions del firmware de la Waveshare. Cal compilar i provar les versions d’iOS i watchOS amb Xcode. Els comprovants d’instal·lació i els límits de les proves són a la [fitxa de validació](release-checks.md).

[Primera instal·lació](guia.md) · [Veu i OpenClaw](openclaw.md) · [Mica Pocket](pocket.md) · [Privacitat](privacitat.md)
