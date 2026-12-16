# micaOS

Un rellotge de codi obert amb un assistent de veu, esferes i apps personalitzables i una gravadora per a la [Waveshare ESP32-S3 Touch AMOLED 1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C). Basat en [HaloWatch](https://github.com/PopaSpinka/HaloWatch). La pantalla, el personatge i les interaccions s’executen a la placa. Pots connectar la veu a OpenClaw, a un model local o al mòbil.

**0.9.0-rc8 · Candidata per instal·lar i validar.** S’ha compilat per a l’ESP32-S3 i s’ha provat en emulació. Falta validar en una 1.75C real el panell, el tàctil, l’àudio, l’autonomia, les ràdios i l’actualització. Consulta les [proves i els criteris de producció](docs/release-checks.md).

| Mica | OpenClaw | Gravadora | Avui |
|:---:|:---:|:---:|:---:|
| ![Esfera de píxels](docs/previews/mica.png) | ![Veu](docs/previews/voice.png) | ![Nota amb marques](docs/previews/recording.png) | ![Agenda](docs/previews/today.png) |

Les captures les genera el mateix codi gràfic del firmware amb dades de prova.

## Prova la Mica abans que arribi la placa

Descomprimeix **Mica Web.app** i obre-la en un Mac amb Apple Silicon i macOS 14 o posterior. A **Veu**, connecta el teu OpenClaw i prova el micròfon del Mac. A **Casa**, podràs triar entitats i veure una càmera de Home Assistant. A **Taller**, instal·la les miniapps, canvia el menú o crea una mascota. Desa un perfil xifrat per recuperar-ho un altre dia.

Quan tinguis el rellotge, instal·la el firmware per USB. Des de la mateixa pestanya de Chrome, connecta la placa per Bluetooth o USB i tria què vols copiar-hi. El Taller permet canviar entre la Mica virtual i el dispositiu físic connectat per Bluetooth. [Guia de Mica Web i alternatives per a altres ordinadors](docs/mica-web.md).

[![Mica Web amb l’esfera de píxels i el tauler de configuració](docs/previews/mica-web.png)](docs/mica-web.md)

## Dreceres, avisos i llanterna

Des de qualsevol esfera, **llisca cap avall** per obrir el [panell de dreceres](build/Prova-micaOS.html#dreceres). Des d’aquí pots encendre la [llanterna](build/Prova-micaOS.html#llanterna), regular la brillantor, activar el silenci o l’estalvi i accedir a les tres accions del botó BOOT. Toca la campana per [llegir els avisos](build/Prova-micaOS.html#avisos).

![Panell, llista d’avisos, lectura i dreceres de BOOT](docs/previews/panells.png)

Per defecte, lliscar amunt obre **Apps**. A **Gestos de l’esfera** pots assignar els avisos al gest cap amunt o cap avall. La llanterna integrada deixa lliures les vuit places d’app. Pots [editar-ne el programa](designs/apps/llanterna.micaapp) i instal·lar la teva pròpia versió. [Guia de gestos i llanterna](docs/gestos.md).

## Dissenya la Mica i assigna les dreceres

![Captures de Meridià, Marea, Refugi i Radar generades amb el motor del rellotge](docs/previews/esferes-mica2.png)

Si només vols crear esferes i apps, descomprimeix `Mica-SDK-0.9.0-rc8.zip` i obre `Comenca-aqui.html`. Toca una plantilla per editar-la al navegador sense connexió. El kit inclou el simulador, les set fonts, l’esquema, el compilador i els manuals. Desa els dissenys abans de tancar. Per enviar-los a la placa utilitza Mica Web o Mica Pocket.

A **Mica Web → Taller → Crea** o al botó **Crea esferes i apps** de la demo, tria una de les set plantilles, edita les capes a la vista prèvia i guarda la font. El Taller compila el JSON a un programa de dibuix de fins a 12 KiB. Hi ha quatre places per a esferes d’usuari, a més de les quatre integrades, i vuit per a apps. [Guia MICA2](docs/mica2.md) · [Exemples](designs/) · [Esquema JSON](sdk/mica.schema.json) · [Protocol](docs/mic2.md).

```sh
node sdk/mica.cjs new face badia
node sdk/mica.cjs new app comptador
node sdk/mica.cjs check badia.micaface comptador.micaapp
```

A **Ajustos → Botó BOOT**, configura per separat els dos clics, els tres clics i la pulsació llarga. També pots canviar-los a Mica Web, al punt d’accés, a Pocket, a l’instal·lador USB i a la [demo sense connexió](build/Prova-micaOS.html#boto). Prova **El pot** amb dos clics, **Esfera següent** amb tres i **Ordre de veu** mantenint premut. [Dreceres i veu](docs/boto.md).

## Instal·lació en cinc passos

1. **Comprova la placa.** Cal la **1.75C**, ESP32-S3, 32 MiB de flaix i 8 MiB de PSRAM. L’instal·lador comprova el xip i la mida de la flaix. La referència exacta s’ha de llegir a la placa o a la caixa. No facis servir una 1.75 sense la C.
2. Descomprimeix el paquet i obre **`Comenca-aqui.html`** per accedir als manuals. Per veure com funciona sense connectar res, obre `Prova-micaOS.html`. Per instal·lar, obre **`Installa-micaOS.html`** amb Chrome o Edge per a ordinador. Tots dos HTML funcionen sense connexió. Si només tens el repositori, [genera’ls amb aquestes instruccions](docs/desenvolupament.md).
3. Connecta un cable USB-C de dades. Tanca els monitors sèrie. Prem **Fes una còpia** i tria el port de la Waveshare. Comprova que s’ha desat el fitxer de 32 MiB. Conserva’l amb el nom original en un lloc privat. Pot contenir àudios i credencials.
4. Prem **Instal·la per USB**, selecciona el mateix port i espera el resultat de la verificació. L’opció de música és voluntària i substitueix la biblioteca d’exemple. Si el port no apareix, mantén premut BOOT mentre connectes l’USB amb la placa apagada. Deixa’l anar quan aparegui el port.
5. Quan arrenqui, obre **Configura** i prem **Comprova la placa**. Envia l’hora o completa nom, idioma, esfera i Wi-Fi de 2,4 GHz. També pots configurar l’hora a mà des de la pantalla de benvinguda. A la primera arrencada espera que la gravadora acabi de preparar l’espai. Amb **Prova guiada de la 1.75C** pots verificar l’empremta activa i desar un informe dels components.

L’actualització habitual per Wi-Fi utilitza `micaOS-0.9.0-rc8.mica`. Per a la primera instal·lació utilitza l’HTML per USB. [Guia del rellotge, còpies i recuperació](docs/guia.md).

## Amb el telèfon o sense?

Pots fer servir la Mica de dues maneres. **Mica Pocket** manté l’enllaç Bluetooth amb el telèfon. En triar els calendaris i les aplicacions, pots veure fins a deu cites de les pròximes 24 hores, rebre avisos i parlar des del canell. El **Panell web** és una xarxa Wi-Fi temporal que crea el mateix rellotge. Serveix per configurar-lo, escoltar i baixar les notes o instal·lar una actualització. El primer QR et connecta a la xarxa i el segon obre `http://192.168.4.1/`. Introdueix el PIN que mostra el rellotge. La xarxa es tanca després de cinc minuts sense activitat.

![Els dos codis de la sessió de prova en la pantalla emulada](docs/previews/qr-pair.png)

El dispositiu fa servir una connexió cada vegada. En sortir del panell pots reactivar el Bluetooth. Amb la Wi-Fi de casa pots parlar amb l’assistent per mitjà del pont de l’ordinador sense necessitar el mòbil. Al simulador, els botons **Mica Pocket** i **Panell web** permeten provar els dos recorreguts amb dades de mostra.

A **Alarmes compartides** pots crear i ajornar alarmes des del telèfon o el rellotge. Quan hi ha enllaç, **Atura** les silencia als dos dispositius. [Com funciona i què permet cada sistema](docs/pocket.md).

## Apps i mascotes

Obre **Mica Pocket → Apps i mascotes** o **Panell web → Taller**. Descriu una mascota o tria una foto del teu animal, canvia’n les peces, pinta-hi a sobre i mira com es mou. El taller funciona en local. Pocket també pot demanar una proposta al model que hagis configurat. Pots deixar-la a la portada de Pocket, adoptar-la al rellotge o fer totes dues coses.

![En Troc a la Mica i al taller](docs/previews/troc-result.png)

Al simulador, prem **Crea una mascota** i obre **Col·lecció** per provar en Troc, la Xispa i en Nuc. Amb **Gestor d’apps** pots instal·lar i retirar fins a vuit miniaplicacions sense tornar a gravar el firmware. Amagar dreceres del sistema només modifica el menú.

**[Guia del taller, formats i creació de miniaplicacions](docs/taller.md)** · [Catàleg](apps/) · [Mascotes d’exemple](mascotes/)

## Home Assistant i càmeres

Instal·la **Casa** des de Pocket o des del panell. Tria **Configura → Afegeix a l’inici** i desa els canvis. Llisca cap a l’esquerra des de l’esfera per obrir el giny. Consulta sensors, confirma l’encesa o l’apagada d’un llum i mira una càmera sense necessitar el telèfon. El vídeo només s’obre quan ho demanes i es tanca als 45 segons.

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

El pont també admet OpenAI, Anthropic, OpenRouter i servidors compatibles. Els proveïdors externs poden cobrar per l’ús. L’ESP32 no executa el model de conversa. El rellotge, els gestos, les reaccions del personatge, les notes, els avisos locals, els rellotges, la música i el joc funcionen sense compte.

**[Configura el pont i OpenClaw](docs/openclaw.md)** · **[Enllaça Mica Pocket](docs/pocket.md)** · **[Dades i privacitat](docs/privacitat.md)**

## Un primer minut amb la Mica

- Llisca a la dreta per canviar d’esfera. Cap a l’esquerra obriràs Casa si tens el giny activat. Toca o acarona la Mica. Toca la data per veure el dia i llisca cap amunt per obrir **Apps**.
- A **Assistent**, tria **Prem per parlar** o **Conversa en directe**. Amb el pont d’ordres de veu, prova «Posa un temporitzador de cinc minuts». Confirma al rellotge.
- Prem PWR dos cops per entrar a la gravadora. Prem de nou per iniciar una nota. Toca la pantalla per marcar el moment i prem PWR per aturar. Les marques es poden exportar amb l’àudio.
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
