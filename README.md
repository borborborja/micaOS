# micaOS

**[Instal·la per USB](https://borborborja.github.io/micaOS/)** · [Prova la Mica](https://borborborja.github.io/micaOS/Prova-micaOS.html) · [Gestiona el rellotge](https://borborborja.github.io/micaOS/Mica-Web.html) · [Actualitza per Wi-Fi](https://borborborja.github.io/micaOS/#actualitza) · [Descàrregues](https://github.com/borborborja/micaOS/releases)

Un rellotge de codi obert amb un assistent de veu, esferes i apps personalitzables i una gravadora per a la [Waveshare ESP32-S3 Touch AMOLED 1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C). Basat en [HaloWatch](https://github.com/PopaSpinka/HaloWatch). La pantalla, el personatge i les interaccions s’executen a la placa. Pots connectar la veu a OpenClaw, a un model local o al mòbil.

**0.9.0-rc15 · Primera candidata pública.** Pots instal·lar-la a una Waveshare 1.75C de 32 MiB i cercar actualitzacions des del rellotge. Hem verificat la instal·lació i l’OTA en un ESP32-S3 emulat. Queden pendents les proves de pantalla, tàctil, àudio, autonomia i ràdios en una placa real. [Proves i criteris de producció](docs/release-checks.md).

[Mica Pocket per a Android · USB i Bluetooth](docs/pocket.md) · [Pocket per a macOS](https://github.com/borborborja/micaOS/releases/download/micaOS-v0.9.0-rc15/Mica-Pocket-macOS.zip) · [Mica Web per a macOS](https://github.com/borborborja/micaOS/releases/download/micaOS-v0.9.0-rc15/Mica-Web-0.9.0-rc15-macOS-arm64.zip) · [Kit MICA2](https://github.com/borborborja/micaOS/releases/download/micaOS-v0.9.0-rc15/Mica-SDK-0.9.0-rc15.zip) · [Paquet amb les apps i les guies](https://github.com/borborborja/micaOS/releases/download/micaOS-v0.9.0-rc15/micaOS-0.9.0-rc15-light.zip)

| Mica | OpenClaw | Gravadora | Avui |
|:---:|:---:|:---:|:---:|
| ![Esfera de píxels](docs/previews/mica.png) | ![Veu](docs/previews/voice.png) | ![Nota amb marques](docs/previews/recording.png) | ![Agenda](docs/previews/today.png) |

Les captures les genera el mateix codi gràfic del firmware amb dades de prova.

## Un sol repositori

El [firmware](HaloWatch/) per a l’ESP32-S3, l’[instal·lador](installer/), [Mica Web](browser/), el [simulador](simulator/), [Pocket per a Android](companion/android/) i [els projectes d’Apple](companion/apple/) comparteixen versió. El nom intern de la carpeta de l’sketch es conserva per compatibilitat amb Arduino. Consulta els [crèdits i les llicències](docs/credits.md).

## Un sol fitxer per instal·lar i actualitzar

Descarrega el sistema signat a [Actualitza](https://borborborja.github.io/micaOS/#actualitza). El mateix `.mica` serveix per a l’instal·lador USB i per al panell Wi-Fi. La RC15 és la primera versió del canal públic. Obre **Ajustos → Sistema → Actualitzacions** al rellotge per cercar noves versions. Tu decideixes si vols instal·lar-la.

[Guia d’actualització, recuperació i publicació amb GitHub Actions](docs/actualitzacions.md)

## Pomodoro i Tasques

Instal·la [Pomodoro](https://borborborja.github.io/micaOS/Prova-micaOS.html#pomodoro) o [Tasques](https://borborborja.github.io/micaOS/Prova-micaOS.html#tasques) des del Taller. Pots afegir cada giny per separat. Posa en pausa el compte o completa la tasca següent sense sortir de l’inici. A Mica Web i Pocket pots comparar la llista amb CalDAV, revisar els conflictes i decidir què hi publiques.

[Com instal·lar-les, ordenar els ginys i sincronitzar les tasques](docs/pomodoro-tasques.md)

## Còpies de la gravadora

Per alliberar espai, activa les [còpies automàtiques d’àudio](docs/copies-audio.md) a Pocket per a Android, a WebDAV per Wi-Fi o a tots dos. Pots esborrar els originals quan s’hagin verificat a totes les destinacions.

## Com vols connectar-la?

**La primera vegada**, [instal·la micaOS per USB](https://borborborja.github.io/micaOS/) amb Chrome o Edge per a ordinador. **Si ja el tens**, [obre directament el gestor](https://borborborja.github.io/micaOS/Mica-Web.html). Pots fer totes dues coses des del mateix web.

| Accés | Quan et convé |
|---|---|
| Mica Web per USB o Bluetooth | Configura la Mica, envia-hi apps i esferes o administra les xarxes des del navegador. |
| Panell web del rellotge | Obre **Apps → Panell web**, escaneja els dos QR i entra amb el PIN. El punt d’accés és local i funciona sense compte. |
| Mica Pocket al telèfon | Rep calendaris, alarmes, previsió, veu i notificacions per Bluetooth segons els permisos disponibles. |
| El mateix rellotge | Obre **Ajustos → Wi-Fi**, cerca xarxes i desa’n fins a cinc. Pots fer servir el punt d’accés del mòbil sense Pocket. |

[Guia de connexions i internet](docs/connexions.md) · [Prova el Wi-Fi de mostra](https://borborborja.github.io/micaOS/Prova-micaOS.html#wifi)

## Prova la Mica abans que arribi la placa

Al Mac amb Apple Silicon i macOS 14 o posterior, **obre Mica Web.app**. A **Inici**, tens la propera cita, les notes, les dreceres i les notificacions. A **Veu**, connecta el teu OpenClaw i prova el micròfon del Mac. **Casa** obre les entitats i càmeres de Home Assistant. Al **Taller** pots instal·lar apps, crear una esfera i adoptar una mascota. Alterna entre **Rellotge** i **Disseny** a la mateixa pantalla. A **Ajustos** personalitza els gestos i el botó.

Amb **Desa el perfil** recuperes la personalització un altre dia. Quan arribi la placa, instal·la-hi el firmware per USB. Prem **Connecta**, tria Bluetooth o USB i revisa què vols copiar-hi. El Taller permet canviar entre la Mica virtual i el dispositiu físic connectat per Bluetooth. [Guia de Mica Web i alternatives per a altres ordinadors](docs/mica-web.md).

Per començar sense instal·lar res obre [la demostració de Mica Web](https://borborborja.github.io/micaOS/Prova-micaOS.html). La veu, els sensors, les càmeres i el telèfon utilitzen exemples. Amb **Desa el perfil** pots descarregar el disseny xifrat. Prem **Importa una còpia** per reprendre la prova o per passar el disseny a Mica Web al Mac i conservar les connexions que ja tens.

[![Mica Web amb l’esfera de píxels i el tauler de configuració](docs/previews/mica-web.png)](docs/mica-web.md)

## De la reunió a la propera cita

1. A Mica Web, obre **Inici → Calendari**. Consulta el mes, la setmana, el dia o una llista. Afegeix un calendari iCal o CalDAV, obre un `.ics` o sincronitza els calendaris del mòbil amb [Pocket](docs/pocket.md). **Avui** prioritza la reunió en curs.
2. Obre la cita i prem **Nota de reunió**. Quan vulguis començar, inicia la gravació. Pots posar-la en pausa, reprendre-la i afegir marques.
3. Al Mac, prem **Text i resum** o obre una gravació del canell amb **Connecta → Bluetooth → Notes del rellotge**. Transcriu-la localment amb Whisper. Si vols, revisa i confirma el text que enviaràs al teu agent OpenClaw.
4. Selecciona una frase, tria **Prepara una cita** i revisa’n el títol i l’hora. Descarrega-la en `.ics`. Les notes i l’agenda de la pestanya són temporals. Baixa-les abans de tancar.

## Ordena les esferes i els ginys

A **Mica Web** o **Mica Pocket**, toca **Ordena l’inici**. Obre **Afegeix** i arrossega una esfera o un giny fins a la llista. Mou-lo pels sis punts o deixa’l a **Treu de l’inici**. Toca l’esfera que vols activar, prem **Sincronitza** i confirma els canvis al canell. El Taller llegeix l’ordre desat per comprovar-lo.

[Prova l’arrossegament al navegador](https://borborborja.github.io/micaOS/Prova-micaOS.html#ordena) · [Guia del mòbil i el navegador](docs/gestos.md)

![El giny Avui entre dues esferes a Mica Web](docs/previews/ordena-inici.png)

### Des del canell

Mantén el dit quiet **un segon** sobre l’esfera o el giny, toca els punts inferiors o obre **Ajustos → Edita l’inici**. Tria una pàgina lliscant de costat. Amb **Afegeix** pots intercalar esferes i ginys. Amb **Mou → Abans o Després → Fet** en canvies l’ordre. **Treu** amaga la pàgina i la conserva al catàleg. Prem **Desa** per acabar.

![Afegeix el giny Avui i mou-lo entre dues esferes directament al rellotge](docs/previews/inici.png)

[Prova l’editor del rellotge](https://borborborja.github.io/micaOS/Prova-micaOS.html#inici) · [Sis esferes integrades, quatre llocs per als teus dissenys i deu ginys](docs/gestos.md)

## Dreceres, notificacions i llanterna

Des de qualsevol esfera, **llisca cap avall** per obrir el [panell de dreceres](https://borborborja.github.io/micaOS/Prova-micaOS.html#dreceres). Des d’aquí pots encendre la [llanterna](https://borborborja.github.io/micaOS/Prova-micaOS.html#llanterna), regular la brillantor, activar el silenci o l’estalvi i accedir a les tres accions del botó BOOT. Toca [Notificacions](https://borborborja.github.io/micaOS/Prova-micaOS.html#notificacions).

| Dreceres | Notificacions | Missatge | Resposta |
|---|---|---|---|
| ![Dreceres de la Mica](docs/previews/notificacions-dreceres.png) | ![Llista de notificacions](docs/previews/panells.png) | ![Missatge de prova](docs/previews/notificacions-detall.png) | ![Respostes al canell](docs/previews/notificacions-respon.png) |

Per defecte, lliscar amunt obre **Apps**. A **Gestos de l’esfera** pots assignar les notificacions al gest cap amunt o cap avall. La llanterna integrada deixa lliures les vuit places d’app. Pots [editar-ne el programa](designs/apps/llanterna.micaapp) i instal·lar la teva pròpia versió. [Guia de gestos i llanterna](docs/gestos.md).

## Calendari

[Prova’l al navegador](https://borborborja.github.io/micaOS/Prova-micaOS.html#calendari) · [Configura el mòbil, iCal i CalDAV](docs/calendari.md)

Al rellotge obre **Apps → Calendari** o toca **Calendari** al giny **Avui**. El mòbil o Mica Web consulta les fonts i envia per Bluetooth fins a 96 cites de 90 dies. El rellotge pot canviar de vista sense consultar el servidor. Les contrasenyes es queden al client.

| Mes | Setmana | Dia | Llista |
|:---:|:---:|:---:|:---:|
| ![Mes](docs/previews/calendar-month.png) | ![Setmana](docs/previews/calendar-week.png) | ![Dia](docs/previews/calendar-day.png) | ![Llista](docs/previews/calendar-list.png) |

## Dissenya la Mica i assigna les dreceres

![Captures de Meridià, Marea, Refugi i Radar generades amb el motor del rellotge](docs/previews/esferes-mica2.png)

Si només vols crear esferes i apps, descomprimeix `Mica-SDK-0.9.0-rc15.zip` i obre `Comenca-aqui.html`. Toca una plantilla per editar-la al navegador sense connexió. El kit inclou el simulador, les set fonts, l’esquema, el compilador i els manuals. Desa els dissenys abans de tancar. Per enviar-los a la placa utilitza Mica Web o Mica Pocket.

A **Mica Web → Taller → Crea** o a **Inici → Esferes i apps**, tria una de les set plantilles, edita les capes a la vista prèvia i guarda la font. El Taller compila el JSON a un programa de dibuix de fins a 12 KiB. Hi ha quatre places per a esferes d’usuari, a més de les quatre integrades, i vuit per a apps. [Guia MICA2](docs/mica2.md) · [Exemples](designs/) · [Esquema JSON](sdk/mica.schema.json) · [Protocol](docs/mic2.md).

```sh
node sdk/mica.cjs new face badia
node sdk/mica.cjs new app comptador
node sdk/mica.cjs check badia.micaface comptador.micaapp
```

A **Ajustos → Botó BOOT**, configura per separat els dos clics, els tres clics i la pulsació llarga. També pots canviar-los a Mica Web, al punt d’accés, a Pocket, a l’instal·lador USB i a la [demo sense connexió](https://borborborja.github.io/micaOS/Prova-micaOS.html#boto). Prova **El pot** amb dos clics, **Esfera següent** amb tres i **Ordre de veu** mantenint premut. [Dreceres i veu](docs/boto.md).

## Instal·lació en cinc passos

1. **Comprova la placa.** Cal la **1.75C**, ESP32-S3, 32 MiB de flaix i 8 MiB de PSRAM. L’instal·lador comprova el xip i la mida de la flaix. La referència exacta s’ha de llegir a la placa o a la caixa. No facis servir una 1.75 sense la C.
2. Obre l’[instal·lador web](https://borborborja.github.io/micaOS/) amb Chrome o Edge per a ordinador. Si prefereixes fer-ho sense internet, baixa abans l’HTML autònom `Installa-micaOS.html` de [GitHub Releases](https://github.com/borborborja/micaOS/releases). També pots [generar-lo des del codi font](docs/desenvolupament.md).
3. Connecta un cable USB-C de dades. Tanca els monitors sèrie. Prem **Fes una còpia** i tria el port de la Waveshare. Comprova que s’ha desat el fitxer de 32 MiB. Conserva’l amb el nom original en un lloc privat. Pot contenir àudios i credencials.
4. Prem **Instal·la per USB**, selecciona el mateix port i espera el resultat de la verificació. L’opció de música és voluntària i substitueix la biblioteca d’exemple. Si el port no apareix, mantén premut BOOT mentre connectes l’USB amb la placa apagada. Deixa’l anar quan aparegui el port.
5. Quan arrenqui, obre **Configura** i prem **Comprova la placa**. Envia l’hora o completa nom, idioma, esfera i Wi-Fi de 2,4 GHz. També pots configurar l’hora a mà des de la pantalla de benvinguda. A la primera arrencada espera que la gravadora acabi de preparar l’espai. Amb **Prova guiada de la 1.75C** pots verificar l’empremta activa i desar un informe dels components.

Per actualitzar per Wi-Fi pots utilitzar `micaOS-0.9.0-rc15.mica` des del panell del rellotge. La primera instal·lació es fa per USB. [Guia del rellotge, còpies i recuperació](docs/guia.md).

## Amb el telèfon o sense?

**Amb el telèfon**, [Mica Pocket](docs/pocket.md) manté l’enllaç Bluetooth. En triar els calendaris i les aplicacions, pots veure fins a 96 cites de 90 dies a **Calendari**, consultar el resum de 24 hores a **Avui**, rebre [notificacions](docs/notificacions.md) i parlar des del canell.

**Per configurar el rellotge amb el mòbil sense instal·lar cap app**, escaneja el primer QR per entrar a la xarxa temporal de la Mica i el segon per obrir `http://192.168.4.1/`. Utilitza el PIN de la pantalla. La xarxa es tanca després de cinc minuts sense activitat.

![Els dos codis de la sessió de prova en la pantalla emulada](docs/previews/qr-pair.png)

**Sense el telèfon**, la Mica utilitza la Wi-Fi de 2,4 GHz quan la necessita. Prova les xarxes visibles en l’ordre que hagis desat i apaga la ràdio quan acaba. Pots consultar Casa o parlar amb l’assistent si el teu servidor i el pont són accessibles. El Bluetooth de la placa permet intercanviar dades amb Pocket. Per compartir internet del telèfon cal activar-ne el punt d’accés Wi-Fi.

A **Alarmes compartides** pots crear i ajornar alarmes des del telèfon o el rellotge. Quan hi ha enllaç, **Atura** les silencia als dos dispositius. [Com funciona i què permet cada sistema](docs/pocket.md).

## Apps i mascotes

Obre **Mica Pocket → Rellotge → Taller** o **Panell web → Taller**. Descriu una mascota o tria una foto del teu animal, canvia’n les peces, pinta-hi a sobre i mira com es mou. El taller funciona en local. Pocket també pot demanar una proposta al model que hagis configurat. Pots deixar-la a la portada de Pocket, adoptar-la al rellotge o fer totes dues coses.

![En Troc a la Mica i al taller](docs/previews/troc-result.png)

A Mica Web, prem **Inici → Mascota** i obre **Col·lecció** per provar en Troc, la Xispa i en Nuc. Amb **Taller → Apps** pots instal·lar i retirar fins a vuit miniaplicacions sense tornar a gravar el firmware. Amagar dreceres del sistema només modifica el menú.

A Android, a **Rellotge → Catàleg** pots [instal·lar apps, esferes i mascotes des d’un fitxer o d’un repositori](docs/cataleg.md). A **Sistema** trobaràs les [còpies, l’OTA per Bluetooth, l’actualització per cable i el formatatge](docs/pocket-copies-ota.md).

**[Guia del taller, formats i creació de miniaplicacions](docs/taller.md)** · [Catàleg](apps/) · [Mascotes d’exemple](mascotes/)

## Home Assistant i càmeres

Instal·la **Casa** des de Pocket o des del panell. Tria **Configura → Afegeix a l’inici** i desa els canvis. Si has personalitzat l’inici, llisca fins a **Casa** i toca **Obre**. Amb l’ordre de fàbrica, llisca cap a l’esquerra des de qualsevol esfera. Consulta sensors, confirma l’encesa o l’apagada d’un llum i mira una càmera sense necessitar el telèfon. El vídeo només s’obre quan ho demanes i es tanca als 45 segons.

![Entrada, vídeo, ampliació i captures de la càmera de mostra](docs/previews/camera-pantalles.png)

**[Configura el giny i la càmera](docs/casa.md)**. Al simulador del paquet, obre `Prova-micaOS.html#camera` i prem **Mira → Usa el Wi-Fi**.

## Tria l’assistent

| Vull… | Què he d’obrir |
|---|---|
| Provar la veu sense compte ni subscripció | `Pont/Inicia-el-pont.command` al Mac. Tria **Ordres de veu**. El paquet complet inclou el motor de dictat per a Apple Silicon i Whisper Large v3 Turbo multilingüe en Q5. |
| Parlar per OpenClaw Realtime | A Mica Pont, tria **OpenClaw · Realtime Talk** i consulta les veus del teu Gateway. Al rellotge tria **Veu** o **Text**. Sense telèfon, inicia la conversa per Wi-Fi. [Configura Realtime](docs/openclaw.md#openclaw-realtime). |
| Parlar amb el meu agent OpenClaw | Al pont, **OpenClaw · agent amb veu local**. Vincula una identitat pròpia amb la passarel·la. Activa només les eines que vulguis donar a l’agent. També pots vincular-hi Pocket amb una invitació d’un sol ús. |
| Conversar en local | Al pont, obre Ollama i selecciona un model instal·lat. També hi ha Apple Intelligence en sistemes i idiomes compatibles. |
| Fer servir el telèfon fora de casa | Instal·la **Mica Pocket**, vincula’l per Bluetooth i autoritza el dictat del canell. El paquet conté l’APK d’Android i l’aplicació de macOS. Els projectes d’iPhone i Apple Watch necessiten Xcode i la teva signatura. |

El pont també admet OpenAI, Anthropic, OpenRouter i servidors compatibles. Els proveïdors externs poden cobrar per l’ús. L’ESP32 no executa el model de conversa. El rellotge, els gestos, les reaccions del personatge, les notes, les notificacions locals, els rellotges, la música i el joc funcionen sense compte.

**[Configura el pont i OpenClaw](docs/openclaw.md)** · **[Enllaça Mica Pocket](docs/pocket.md)** · **[Dades i privacitat](docs/privacitat.md)**

## Un primer minut amb la Mica

- Llisca de costat per recórrer les esferes i els ginys. Toca l’hora d’un giny per tornar a l’esfera. Toca o acarona la Mica. Toca la data per veure el dia i llisca cap amunt per obrir **Apps**.
- Toca el micròfon de l’esfera Mica per parlar amb la veu connectada o toca el nom per obrir l’assistent. A **Assistent**, tria **Prem per parlar** o **Conversa en directe**. Amb el pont d’ordres de veu, prova «Posa un temporitzador de cinc minuts». Confirma al rellotge.
- Prem PWR dos cops per entrar a la gravadora. Prem de nou per iniciar una nota. **Pausa** apaga el micròfon i **Reprèn** continua la nota. **Marca** assenyala un moment de la gravació Opus. Prem PWR per acabar.
- Un toc a PWR bloqueja la pantalla. Mantén premut PWR per obrir-la. A **Ajustos → PIN de pantalla** pots protegir-la amb sis xifres. El PIN no xifra la flaix.
- A **Panell web**, escaneja el primer QR per entrar a la xarxa temporal. Toca l’esfera per veure l’adreça i el PIN. Descarrega les notes o instal·la un paquet signat.

| Halo | Analògica | Matriu | Òrbita |
|:---:|:---:|:---:|:---:|
| ![Halo](docs/previews/halo.png) | ![Analògica](docs/previews/analog.png) | ![Matriu](docs/previews/matrix.png) | ![Òrbita](docs/previews/orbit-match.png) |

## Projecte obert

- [Funcions i abast respecte a Nuv1](docs/funcions.md)
- [Compilació, proves i estructura](docs/desenvolupament.md)
- [Validació de placa i criteris de sortida](docs/release-checks.md)
- [Crèdits i dependències](docs/credits.md)

El codi propi es distribueix amb [llicència MIT](LICENSE). Els components de tercers conserven les seves llicències. Projecte independent de Nuv1, Waveshare, Espressif, Google, OpenAI i OpenClaw.

**Si mantens la distribució**, protegeix `private-mica/` amb una còpia xifrada fora del repositori. Hi ha les identitats locals de signatura d’Android i de les actualitzacions. No les incloguis en cap paquet públic.
