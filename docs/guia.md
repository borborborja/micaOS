# Primera posada en marxa

## 1. Escull com vols començar

Obre l’[instal·lador web](https://borborborja.github.io/micaOS/) o descarrega l’HTML autònom de [GitHub Releases](https://github.com/borborborja/micaOS/releases). Per començar, només necessites una **Waveshare ESP32-S3 Touch AMOLED 1.75C**, un cable USB-C de dades i Chrome o Edge per a ordinador. Pots fer la instal·lació amb alimentació USB. Consulta [la documentació de la placa](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C) per al maquinari. Les instruccions corresponen a la **1.75C de 32 MiB i PSRAM de 8 MiB**.

El paquet complet que pots generar amb les [eines de distribució](desenvolupament.md) inclou els fitxers següents.

| Fitxer del paquet | Ús |
|---|---|
| `Comenca-aqui.html` | Obre l’índex local del paquet amb els manuals i els enllaços a les aplicacions. Al Mac també hi pots arribar des d’`Obre-micaOS.command`. |
| `Mica Web.app` | [Prova el rellotge amb els teus serveis](mica-web.md), desa el perfil xifrat i copia la configuració per Bluetooth o USB. Per a Mac amb Apple Silicon i macOS 14 o posterior. |
| `Obre-Mica-Web.command` | Alternativa des del terminal al Mac o amb Bash a Linux. A Windows utilitza `Obre-Mica-Web.cmd`. |
| `Prova-micaOS.html` | Mica Web sense connexió, amb dades de mostra i el mateix Taller. Amb **Desa el perfil** pots endur-te el disseny al Mac en un fitxer `.micaweb` xifrat. |
| `Installa-micaOS.html` | Fes una còpia i instal·la per USB. Després, prem **Gestiona la Mica** per controlar-la per USB o Bluetooth. |
| `Pont/Inicia-el-pont.command` | Engega l’assistent en un Mac. A Linux fes servir `bash Pont/Inicia-el-pont.command`. |
| `Pont/Inicia-el-pont.cmd` | Engega el pont a Windows amb Python. |
| `Pocket/` | Aplicacions d’Android i macOS. Els projectes d’iOS i watchOS són a `companion/apple` del codi font. |
| `micaOS-0.9.0-rc15.mica` | [Sistema signat](actualitzacions.md) per a l’instal·lador USB o per actualitzar per Wi-Fi una Mica amb la mateixa clau pública. |
| `USB/` | Eines de terminal, imatges per segments i manifest de verificació. |

Els ponts d’IA i les aplicacions són opcionals. No cal configurar cap compte per tenir hora, personatge, gravadora, alarma, temporitzador o joc.

Per preparar una sessió de concentració o una llista de pendents, obre el Taller i segueix la [guia de Pomodoro i Tasques](pomodoro-tasques.md). Els dos ginys són opcionals.

### Comprova els fitxers

Si tens Python i OpenSSL, obre un terminal a la carpeta descomprimida i executa `python3 USB/verify.py`. Verifica la signatura i els fitxers del manifest. Compara l’empremta pública amb la d’un canal de confiança. Si reps una empremta independent, la pots indicar amb `--key-sha256`. El mateix paquet inclou el codi font en un altre ZIP.

## 2. Instal·la per USB

1. Descomprimeix el ZIP abans d’obrir cap fitxer. Tanca l’IDE d’Arduino, els monitors sèrie i altres pestanyes que facin servir el port.
2. Connecta la placa. Obre `Installa-micaOS.html`. A Mac, si el navegador habitual és Safari, arrossega el fitxer a una finestra de Chrome o Edge.
3. **Fes una còpia**. Selecciona la placa al diàleg del navegador. La lectura completa pot durar uns minuts. Comprova que el fitxer `Waveshare-175C-…bin` ocupa exactament 33.554.432 bytes. L’empremta SHA-256 forma part del nom. Desa’l lluny de carpetes compartides.
4. Si vols instal·lar les quatre mostres de piano, activa l’opció de la biblioteca musical. L’opció ve desmarcada perquè substitueix la biblioteca. Prem **Instal·la per USB**, selecciona el port i espera fins que el navegador confirmi la verificació. Mantén el cable connectat.
5. En una actualització amb el mateix mapa, els ajustos i les notes queden en particions separades. En canviar des d’un altre sistema, el contingut de la flaix pot tenir un mapa incompatible. Si tens dades valuoses, comprova la còpia abans d’escriure res.
6. Quan vegis la pantalla, obre **Configura → Comprova la placa**. Deixa el rellotge desbloquejat. Si cal, atura el Bluetooth i surt del panell web. Selecciona de nou el port després del reinici.
7. Si vols guardar una prova de recepció, desplega **Prova guiada de la 1.75C**. Mantén la pantalla activa, toca l’esfera i mou la placa. Després de la lectura podràs fer les cinc comprovacions manuals i desar l’informe JSON. El [protocol de validació](release-checks.md) en detalla l’abast.

## 3. Posa l’hora i personalitza’l

**Ja has instal·lat micaOS?** Obre [Gestiona la Mica](https://borborborja.github.io/micaOS/Mica-Web.html). Tria USB o Bluetooth. Si prefereixes fer-ho sense ordinador, obre el panell des del rellotge o enllaça Pocket. [Quina connexió em convé?](connexions.md)

**Per tenir internet**, obre **Ajustos → Wi-Fi → Cerca xarxes** al canell. Desa les xarxes de casa, de la feina o el punt d’accés del mòbil. Pots consultar la preferida i fer una prova. La Mica admet fins a cinc xarxes de 2,4 GHz i combina la connexió directa sota demanda amb l’enllaç de Pocket. [Prova amb xarxes de mostra](https://borborborja.github.io/micaOS/Prova-micaOS.html#wifi).

**Si ja tens un perfil de [Mica Web](mica-web.md)**, completa l’inici de la placa i tanca l’instal·lador. A Mica Web desbloqueja el perfil, prem **Connecta** i tria **Bluetooth** o **USB**. Revisa els canvis, comprova que és el teu rellotge i envia-hi els camps que triïs. Per editar les apps directament al canell, utilitza **Bluetooth → Connecta per Bluetooth** i després **Taller → Rellotge físic**.

| Benvinguda | Hora manual | Esfera | Pantalla bloquejada |
|:---:|:---:|:---:|:---:|
| ![Benvinguda](previews/welcome.png) | ![Hora](previews/set-clock.png) | ![Mica](previews/mica.png) | ![PIN](previews/unlock.png) |

- **USB.** Prem **Només l’hora** per mantenir la resta de preferències. **Desa a la Mica** aplica els camps del formulari. El camp de xarxa buit conserva el Wi-Fi que ja tens. L’hora arriba com una marca UTC i el rellotge aplica el fus triat.
- **Wi-Fi.** A **Panell web**, escaneja el primer QR amb el mòbil. Accepta mantenir la connexió a la xarxa temporal encara que no tingui internet. Toca el QR o llisca fins a la segona pàgina. Obre l’altre QR o `http://192.168.4.1/` i introdueix les sis xifres de la pantalla. Desa la xarxa domèstica de 2,4 GHz i tanca el panell. La sincronització de l’hora es fa després de sortir.
- **Bluetooth.** Obre **Bluetooth → Connecta**. Vincula [Mica Pocket](pocket.md) i copia el PIN al diàleg del sistema. El rellotge rep l’hora en connectar-se.
- **Sense xarxa.** Toca **Data i hora** a la benvinguda o obre **Rellotges** i llisca fins a l’editor. Selecciona l’hora, els minuts, el dia, el mes, l’any o el fus. Prem `+` o `−` i després **Desa**. L’hora de Barcelona correspon a Madrid. Si la placa es queda sense alimentació, revisa l’hora en tornar a engegar.

Per organitzar l’inici des del mòbil o el navegador, toca **Ordena l’inici** a Mica Pocket o Mica Web, o **Taller → Inici** al panell Wi-Fi. Arrossega una esfera o un giny des d’**Afegeix**, mou-lo pels sis punts o deixa’l anar a **Treu de l’inici**. Prem **Sincronitza** i confirma al rellotge. [Prova-ho abans d’instal·lar](https://borborborja.github.io/micaOS/Prova-micaOS.html#ordena).

Per canviar les pàgines directament al canell, **mantén el dit quiet un segon sobre l’esfera** o obre **Ajustos → Edita l’inici**. Amb **Afegeix** tria una esfera o un giny. **Treu** l’amaga i **Mou** et deixa triar la posició. Prem **Fet** després de moure i **Desa** en acabar. [Guia amb captures](gestos.md).

A **Ajustos → Personalitza**, llisca per canviar d’opció. Toca els costats del control per ajustar esfera, color, volum, espera, sempre activa, apagada, silenci, estalvi, dreceres de BOOT, personatge i gestos de l’esfera. **Pantalla** permet ajustar la brillantor. A **Idioma** pots escollir català, anglès, castellà o italià.

Per exemple, a **Ajustos → Botó BOOT** pots triar l’app **El pot** amb dos clics, **Esfera següent** amb tres i **Ordre de veu** amb una pulsació llarga. A la demo sense connexió, obre [Fes-la teva → Botó BOOT](https://borborborja.github.io/micaOS/Prova-micaOS.html#boto). També ho pots configurar a Mica Web, a Pocket, al panell Wi-Fi i a l’instal·lador USB. [Consulta les dreceres i els modes de veu](boto.md).

### Com funciona el panell web del rellotge

El rellotge crea un **punt d’accés Wi-Fi propi**. Pots configurar-lo a casa, al carrer o amb un telèfon sense targeta SIM. No cal instal·lar cap aplicació. Aquesta xarxa només dona accés a la Mica.

1. Obre **Apps → Panell web**. Si tens el telèfon vinculat, confirma que vols passar de Bluetooth a Wi-Fi. S’atura la sincronització de l’agenda i les notificacions mentre fas servir el panell.
2. Escaneja el primer QR. Tria quedar-te a la xarxa `micaOS-…` encara que el mòbil t’avisi que no té internet. La contrasenya és nova a cada sessió. Només s’hi admet un client.
3. Al rellotge, toca el QR o llisca. Escaneja el segon QR o escriu `http://192.168.4.1/` al navegador mentre continuïs en aquesta xarxa. Introdueix el **PIN del panell**. No hi facis servir el PIN de bloqueig ni el codi Bluetooth. El cinquè intent incorrecte tanca la xarxa.

![Dues pantalles de prova amb el primer QR de connexió i el segon d’accés al panell](previews/qr-pair.png)

4. A **Ajustos** canvia el nom, el color, l’esfera, la brillantor o el volum. A **Wi-Fi i internet** marca **Afegeix una xarxa o canvia’n la clau**. Prem **Cerca xarxes** i tria la de 2,4 GHz o escriu-ne el nom. Introdueix la contrasenya, prem **Afegeix a la llista**, ordena les xarxes i desa els ajustos. Les claus de les xarxes existents es conserven al rellotge. També pots importar `mica-private.json` del [pont de veu](openclaw.md).
5. Obre **Taller** per ordenar l’inici, crear una mascota, instal·lar una miniaplicació o canviar les dreceres del menú. [Guia del taller](taller.md). Revisa i confirma al rellotge les instal·lacions, actualitzacions i eliminacions.
6. A **Notes**, escolta una gravació, salta a una marca, descarrega’n una còpia o suprimeix-la. A **Sistema**, envia un paquet signat per actualitzar el firmware. L’aprovació de la instal·lació es fa a la pantalla de la Mica.
7. Prem **Tanca la xarxa**. També es tanca en sortir de la pantalla del rellotge, quan es bloqueja o després de cinc minuts sense activitat. Si has desat la Wi-Fi, deixa que la Mica comprovi si s’hi pot connectar. Si falla, comprova el nom, la contrasenya i la banda del router. Torna a activar Bluetooth si vols rebre les notificacions del telèfon.

![Simulació dels ajustos de la Mica amb el navegador del telèfon](previews/demo-portal.png)

**Prova sense placa.** A `Prova-micaOS.html` prem **Connecta → Panell web**, obre el segon QR i copia les sis xifres al telèfon de mostra. Els canvis s’apliquen al rellotge simulat. Els QR del simulador són de demostració. No hi introdueixis claus reals. Per veure com es connecta després de desar els ajustos, prem **Tanca la xarxa**.

![Resultat simulat després de desar la xarxa](previews/demo-wifi-done.png)

El tauler **Mica Pont** que s’obre a l’ordinador configura la veu, el model, OpenClaw i les transcripcions. Té una adreça local pròpia. El pots tancar quan hagis acabat, però cal mantenir el procés del pont en funcionament per atendre consultes.

## 4. Mou-te pel rellotge

| Gest | Resultat |
|---|---|
| Mantenir premuda una esfera o un giny | Obre [Edita l’inici](gestos.md). També pots tocar els punts inferiors de les esferes integrades i els ginys. |
| Lliscar de costat a l’inici | Recorre les esferes i els ginys. Llisca cap a l’esquerra per avançar i a la dreta per retrocedir. |
| Tocar l’hora de dalt d’un giny | Torna a l’última esfera. |
| Tocar o acaronar la Mica | Reacció del personatge. El comportament també té en compte l’hora, el moviment i la bateria. |
| Tocar la data a Mica | Obre **Avui**. Si falta l’hora pots entrar a la configuració. |
| Tocar una esfera d’autor | Cada disseny defineix les zones tàctils. Al Taller obre la plantilla i prova els tocs abans d’instal·lar-la. |
| Tocar el micròfon de l’esfera Mica | Amb la veu connectada, inicia una pregunta. Espera l’indicador d’escolta, parla i torna a tocar per enviar. [Modes de veu i OpenClaw](openclaw.md). |
| Tocar el nom a l’esfera Mica | Obre l’assistent i permet consultar la conversa abans de parlar. |
| Lliscar avall des de l’esfera | Obre les [dreceres](gestos.md). Toca **Notificacions** per llegir els missatges o la llanterna per fer llum. |
| Lliscar amunt des de l’esfera | De fàbrica, obre **Apps**. A **Ajustos → Personalitza → Gestos de l’esfera** pots triar que les notificacions s’obrin lliscant amunt o avall. |
| Arrossegar des de la vora esquerra cap a la dreta | Torna enrere. |
| Lliscar des de la vora inferior cap amunt | Torna a l’esfera. |
| BOOT una vegada | Apaga la pantalla. En una conversa, el botó té una funció específica d’àudio. |
| BOOT dues vegades | Drecera configurable. Inicialment obre l’assistent. Espera 360 ms per distingir el tercer clic. |
| BOOT tres vegades | Drecera configurable. Inicialment obre el menú d’apps. |
| BOOT durant 0,95 s | Drecera configurable. Inicialment activa o desactiva **No molestis**. Si assignes **Ordre de veu**, espera l’indicador, parla i deixa’l anar per enviar. |
| PWR una vegada des de l’esfera | Bloqueja el tàctil. Mantén-lo premut per desbloquejar. Si hi ha PIN, introdueix-lo. |
| PWR dues vegades des de l’esfera | Obre la gravadora. Una altra pulsació inicia la nota. |
| Tocar, prémer BOOT o aixecar la placa en repòs | Desperta la pantalla. Amb el PIN activat cal desbloquejar-la. |

### Personalitza les apps i l’esfera

Obre **Taller → Crea**. Pots instal·lar quatre esferes pròpies a més de les sis integrades. Les dues opcionals, **Brisa** i **Anells**, són a **Edita l’inici → Afegeix → Esferes**. Les apps gràfiques comparteixen les vuit places de les miniaplicacions. Per fer el primer disseny, [tria una plantilla](https://borborborja.github.io/micaOS/Prova-micaOS.html#crea), canvia el nom, mou les capes i desa la font. [Guia dels formats .micaface i .micaapp](mica2.md).

![Les quatre esferes MICA2 d’exemple](previews/esferes-mica2.png)

Al [taller](taller.md), prem **Mascotes → Col·lecció → Troc → Tria** per començar amb un exemple. Prem **Envia al rellotge**, compara el codi i toca **Adopta** a la pantalla de la Mica. En triar l’estil arrodonit veuràs el personatge original. Torna a **Píxel** a l’esfera **Mica** per veure la mascota adoptada.

![En Troc al rellotge i al taller](previews/troc-result.png)

A **Apps** pots instal·lar fins a vuit miniaplicacions. Per esborrar-ne una, surt-ne al rellotge, prem **Desinstal·la** al taller i confirma-ho al canell. En retirar-la també perds les dades de l’app. El restabliment de dades per USB esborra les personalitzacions del taller que hi ha al rellotge.

### Calendari

Obre **Apps → Calendari** o toca **Calendari** al giny **Avui**. Tria **Mes**, **Setm.**, **Dia** o **Llista**. Toca una data per veure’n les cites i una cita per obrir el detall. Les fletxes permeten canviar de període i la data superior et torna a avui.

A Pocket, entra a **Calendari i agenda → Tria calendaris**. Afegeix subscripcions iCal o CalDAV amb **Obre Calendari → Gestiona calendaris**. A Mica Web entra a **Inici → Calendari**. [Configuració, avisos i límits de Calendari](calendari.md).

### Home Assistant i càmeres

Obre **Apps** al Taller de Pocket o del panell, instal·la **Casa** i toca **Configura**. Desa una adreça, un testimoni d’accés i fins a sis entitats. Si actives **Afegeix a l’inici**, llisca fins al giny i prem **Obre**. Si mantens l’ordre de fàbrica, n’hi ha prou de lliscar cap a l’esquerra des de qualsevol esfera. La Mica es connecta al servidor per Wi-Fi quan ho demanes. Amb una càmera, toca **Mira** per obrir una sessió de fins a 45 segons.

**[Guia de Casa, vídeo i privacitat](casa.md)** · **[Prova la càmera de mostra](https://borborborja.github.io/micaOS/Prova-micaOS.html#camera)**

## 5. Notes de veu

Si et falta espai, obre **Notes → Còpies d’àudio** a Pocket per a Android o **Notes → Còpies automàtiques** al panell de la Mica. La [guia de còpies](copies-audio.md) explica com desar-les al mòbil i a WebDAV i quan es poden retirar els originals.

Des de **Avui** pots consultar la cita en curs o la propera. Toca la targeta, obre **Nota de reunió** i prepara una nota amb el tipus **Reunió**. Només s’inicia en donar-li l’ordre. Demana permís a les persones que hi participin.

| Gravació | Pausa |
|---|---|
| ![Nota amb marques i botons de pausa i aturada](previews/recording.png) | ![Nota en pausa amb el micròfon apagat](previews/recording-paused.png) |

Obre **Gravadora**. Amb un PIN configurat la pantalla es bloqueja en repòs. Prem PWR per aturar la gravació sense desbloquejar. Abans d’iniciar la nota, llisca de costat o toca el títol per triar un tipus. El mode de veu guarda Opus mono a 24 kHz. En una partició buida hi caben aproximadament dues hores en total, repartides en fins a 99 notes. El temps disponible a la pantalla és una estimació. L’opció **Estèreo** conserva els dos canals PCM de 16 bits i consumeix l’espai molt més de pressa.

1. Prem el botó vermell o PWR. Durant una nota Opus, toca **Marca** a la dreta o la meitat superior per fer una marca. A l’esquerra, **Pausa** apaga el micròfon i atura el comptador. **Reprèn** continua la mateixa nota. Al cap de quinze minuts en pausa, la Mica la desa automàticament.
2. Prem PWR o el botó central per acabar, també si estàs en pausa. Espera que s’acabi de desar. Si es talla l’alimentació, el sistema intenta recuperar els blocs complets que ja s’hagin escrit. Els últims segons es poden perdre.
3. Selecciona una nota amb les fletxes i toca reproduir. Amb una nota Opus en marxa pots avançar o retrocedir 15 segons. Per eliminar la nota cal tocar dues vegades el control d’esborrar.
4. Per baixar-la, obre **Panell web**. A **Notes → Escolta**, prem una marca per reprendre l’àudio en aquell punt. Descarrega Ogg Opus o WAV i el fitxer de marques. El WAV d’una nota llarga pot ocupar centenars de MiB. Si el navegador no llegeix Opus i la nota supera deu minuts, obre l’Ogg a Pocket. Per Bluetooth, prem **Comparteix les notes** al rellotge i tria les que vulguis importar des de Pocket o de [Mica Web → Connecta → Bluetooth → Notes del rellotge](mica-web.md). El permís caduca al cap de deu minuts i es revoca quan es bloqueja el rellotge.

![Reproductor de notes del punt d’accés, amb àudio de mostra](previews/demo-listen.png)

A [Mica Web](mica-web.md) pots transcriure localment, corregir el text i triar si vols enviar un fragment a OpenClaw perquè el resumeixi. L’opció **Prepara una cita** obre un esborrany editable. Pots baixar-ne el fitxer `.ics`.

Si la gravadora mostra **Espai no disponible**, fes una còpia de la placa. El sistema només inicialitza automàticament una partició verge. La inicialització manual, amb doble confirmació, esborra els enregistraments d’aquella partició.

## 6. Notificacions, temps i Òrbita

- [Notificacions del mòbil](notificacions.md). A Pocket, obre **Rellotge → Notificacions del mòbil** i tria les aplicacions. Al canell, toca una targeta per llegir-la. Amb permisos, pots respondre, veure imatges, treure una notificació o esborrar-les totes. El rebuig de trucades es configura a part.
- [Llanterna](https://borborborja.github.io/micaOS/Prova-micaOS.html#llanterna). Toca un color i regula la intensitat amb **−** i **+**. Els controls s’amaguen al cap de cinc segons. Toca la pantalla per recuperar-los. **Apaga** posa la llum en pausa.

- **Rellotges** té cinc pàgines. A la primera, toca la freqüència per alternar **Diària** i **Un cop**. Ajusta l’hora amb **± h** i **± m**. Toca **Activa** per a la diària o **Afegeix** per a una de puntual. **So** permet escoltar Campana, Albada o Pols, ajustar el volum general o triar només pantalla. L’alarma mostra **Atura** i **+ 5 min**, també amb el bloqueig actiu. Es pot [sincronitzar amb Pocket](pocket.md). El temporitzador de fins a tres hores es pot aturar i reprendre. El cronòmetre permet parcials. La quarta pàgina ajusta la data i l’hora. La cinquena permet consultar i esborrar els avisos de veu i les alarmes puntuals.
- Prova «Recorda’m d’aquí a cinc minuts treure el pastís del forn». Comprova el text i la durada i toca **Desa**. El rellotge admet sis avisos d’entre un minut i 24 hores. Pots ajornar-ne un cinc minuts. Els avisos persisteixen en reiniciar. Si falta l’hora, esperen a recuperar-la. El cronòmetre i el temporitzador són volàtils. Amb el dispositiu apagat no hi ha alertes.
- L’avís amb hora pot sonar sense xarxa. **No molestis** el silencia. Les alarmes i el temporitzador són independents d’aquesta preferència. Prova «Desperta’m a dos quarts de nou» per al pròxim cop que siguin les 08.30 o «Desperta’m cada dia a les 6.45» per canviar l’alarma diària. Comprova l’hora abans de confirmar. Durant una gravació l’avís és visual. La pantalla bloquejada n’oculta el contingut.
- **Temps** mostra quatre hores de previsió si has activat Open-Meteo amb el municipi i les coordenades. Sense dades vigents indica que falta actualitzar. **Avui** inclou l’agenda i les notificacions que hagis autoritzat al mòbil. Amb [Mica Pocket](pocket.md) pots fer aparèixer un avís visual abans de cada cita amb hora. Toca’l per obrir l’agenda.
- **Òrbita** té un mode d’entrenament. Amb dues plaques, desconnecta el Bluetooth i tanca el panell i la conversa. A totes dues toca **Cerca un rellotge**. Comprova que coincideixen les sis xifres abans de compartir el nom. Un cop acceptada la trobada, toca la Mica per saludar o tria jugar. Mou el dit amunt i avall. Guanya qui arriba a dos punts.

## 7. Actualitza i recupera

**Directament al rellotge, des de la RC15.** Desa una xarxa de 2,4 GHz amb internet. Connecta l’USB o tingues almenys un 35 % de bateria. Obre **Ajustos → Sistema → Actualitzacions → Cerca** i prem **Usa el Wi-Fi**. Quan hi hagi una versió nova, revisa-la, prem **Baixa** i confirma **Reinicia**. [Guia d’actualització i comprovacions](actualitzacions.md).

**Amb el fitxer, també des de la RC13 i la RC14 de proves.** Desa el fitxer des d’[Actualitza](https://borborborja.github.io/micaOS/#actualitza) abans de connectar-te al rellotge. Mantén la placa alimentada. A **Panell web**, connecta el mòbil a la xarxa temporal i introdueix el PIN. A **Sistema**, selecciona el fitxer `.mica`. Compara l’inici de l’empremta de l’aplicació amb el que apareix al rellotge i al manifest. Confirma a la pantalla. La nova versió arrenca a l’altra ranura. Si no supera la validació, el carregador pot tornar a l’anterior. Si no hi ha cap imatge vàlida, utilitza USB.

**Si no apareix el port**, prova un cable de dades i un port directe de l’ordinador. Amb la placa apagada, mantén premut BOOT en connectar l’USB i deixa’l anar en veure el port. Si després de la verificació quedes en mode de descàrrega, reinicia-la sense prémer BOOT. [Preguntes de Waveshare](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C/FAQ).

**Si oblides el PIN**, obre **Instal·la → Opcions i dades que es conserven → He oblidat el PIN de pantalla**. Aquesta recuperació exigeix el mapa i una aplicació del mateix paquet. Si cal, reinstal·la primer la mateixa candidata per USB. Llegeix l’avís i confirma només quan estiguis disposat a esborrar les dades locals. Esborra les notes, la configuració, les vinculacions i els registres de fallada. Conserva el sistema i la partició musical. Restaurar una còpia anterior recupera també el PIN antic.

**Recuperar una còpia sencera** substitueix els 32 MiB. Selecciona la còpia original de la mateixa placa a les opcions de l’instal·lador i comprova l’empremta. Marca la confirmació i prem **Restaura els 32 MiB**. Una còpia d’un altre dispositiu pot incloure claus alienes. No la utilitzis.

**Per apagar**, obre **Ajustos → Sistema** i llisca el botó d’esquerra a dreta. El sistema prova de tancar les sessions i desar les dades abans de demanar l’apagada al gestor d’alimentació.
