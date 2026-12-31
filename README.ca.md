<p align="center"><a href="README.md">English</a> &nbsp;·&nbsp; <a href="README.es.md">Español</a> &nbsp;·&nbsp; <strong>Català</strong></p>

[![micaOS 1.0 · Un assistent de veu al canell](docs/showcase/mica-ca.webp)](https://borborborja.github.io/micaOS/)

<p align="center"><a href="https://borborborja.github.io/micaOS/Prova-micaOS.html"><strong>Prova el rellotge</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/micaOS/install.html"><strong>Instal·la per USB</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/micaOS/Mica-Web.html"><strong>Mica Web</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/fdroid/#cat.micaos.android"><strong>Android · F-Droid</strong></a> &nbsp; · &nbsp; <a href="https://github.com/borborborja/micaOS/releases/tag/micaOS-v1.0.0"><strong>Baixa la 1.0.0</strong></a></p>

**micaOS és un sistema operatiu de codi obert per al rellotge [Waveshare ESP32-S3 Touch AMOLED 1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C).** Mantén premut el micròfon de l’esfera, pregunta quan surt el tren i després digues «I el següent?». Veuràs tota la conversa al rellotge. Si surts sense el mòbil, pots gravar notes, consultar l’agenda desada i parlar amb el teu node d’OpenClaw per Wi-Fi.

**Encara no tens la placa?** [Obre el simulador](https://borborborja.github.io/micaOS/Prova-micaOS.html) i llisca el dit per l’esfera. Hi trobaràs la interfície del rellotge amb dades d’exemple. Pots provar-la sense instal·lar res.

## Parla des de l’esfera

<p align="center">
  <a href="docs/showcase/agent-gala-ca.png"><img src="docs/showcase/agent-gala-ca.png" width="23%" alt="La Gala a l’esfera i una drecera a l’agent principal"></a>
  <a href="docs/showcase/agent-speaking-ca.png"><img src="docs/showcase/agent-speaking-ca.png" width="23%" alt="La Mica escolta una pregunta per Bluetooth"></a>
  <a href="docs/showcase/chat-thread-ca.png"><img src="docs/showcase/chat-thread-ca.png" width="23%" alt="Dues preguntes sobre els trens en un mateix xat"></a>
  <a href="docs/showcase/recording-ca.png"><img src="docs/showcase/recording-ca.png" width="23%" alt="Gravació d’una nota de veu amb dues marques"></a>
</p>

- **Reconeix cada assistent per la mascota.** Configura fins a tres perfils. Per canviar d’agent, toca una mascota lateral o el nom a la capçalera del xat. Cada agent d’OpenClaw conserva la seva conversa.
- **Parla o escriu.** Llegeix el fil, consulta les tasques que comunica l’agent i tria quant de temps vols conservar l’historial al rellotge. Per a les notes de veu, pots triar entre [Whisper a Android i la transcripció al teu servidor OpenClaw](docs/openclaw-node.md#idiomes-i-transcripció). Pots fixar un o dos idiomes independentment de l’idioma de la pantalla.
- **Mantén el mateix node amb mòbil o sense.** Dona prioritat al Bluetooth de Pocket i deixa que la Mica passi a una Wi-Fi coneguda de 2,4 GHz quan t’allunyis. També pots configurar un altre proveïdor o un servidor propi a Pocket. Per a aquests perfils et cal el mòbil.

## Fes-te el rellotge a mida

<p align="center">
  <a href="docs/previews/pocket-home-v1.png"><img src="docs/previews/pocket-home-v1.png" width="29%" alt="Portada de Pocket amb Bluetooth, Wi-Fi i notificacions"></a>
  <a href="docs/previews/pocket-cataleg.png"><img src="docs/previews/pocket-cataleg.png" width="29%" alt="Catàleg d’esferes per al rellotge"></a>
  <a href="docs/previews/pocket-pets.png"><img src="docs/previews/pocket-pets.png" width="29%" alt="Taller per assignar una mascota a cada assistent"></a>
</p>

**[Mica Pocket](https://borborborja.github.io/fdroid/#cat.micaos.android)** reuneix la configuració, el catàleg i el taller en una sola aplicació per a Android 13 o posterior. L’aplicació és en català. Al rellotge pots triar català, castellà, anglès o italià.

| Funció | Què hi pots fer |
| --- | --- |
| [Esferes, mascotes i apps](docs/cataleg.md) | Explora el catàleg per Wi-Fi, afegeix un repositori o instal·la un fitxer des de Pocket. Al [Taller](docs/taller.md) pots dissenyar una esfera i importar una mascota amb acabat suau o pixelat. |
| [Notes de veu](docs/copies-audio.md) | Grava sense connexió, marca els moments importants i torna’ls a escoltar. Desa còpies a Android o a WebDAV. |
| [Agenda](docs/calendari.md) | Tria calendaris, programa alarmes, consulta el temps i afegeix [tasques o un temporitzador Pomodoro](docs/pomodoro-tasques.md) a l’inici. |
| [Notificacions](docs/notificacions.md) | Decideix quines aplicacions d’Android arriben al rellotge. Llegeix les notificacions, descarta-les o respon des del canell quan l’aplicació ho permeti. |
| [Botons i pantalla](docs/boto.md) | Assigna dreceres, encén la pantalla quan aixequis el canell i tria quant cal esperar abans de demanar el PIN o el patró. |
| [Home Assistant](docs/casa.md) | Fixa un control a l’esfera, activa una escena o consulta una imatge de la càmera. |

<details>
<summary><strong>Mostra més esferes del rellotge</strong></summary>

<p align="center">
  <a href="docs/previews/charge-aire_litoral.png"><img src="docs/previews/charge-aire_litoral.png" width="23%" alt="Aire · Litoral amb l’indicador de càrrega"></a>
  <a href="docs/showcase/analog-ca.png"><img src="docs/showcase/analog-ca.png" width="23%" alt="Esfera analògica"></a>
  <a href="docs/showcase/matrix-ca.png"><img src="docs/showcase/matrix-ca.png" width="23%" alt="Matriu de punts"></a>
  <a href="docs/showcase/halo-ca.png"><img src="docs/showcase/halo-ca.png" width="23%" alt="Esfera digital amb la previsió"></a>
</p>

</details>

## Instal·la o actualitza

**Ja tens micaOS al canell?** Obre [Mica Web](https://borborborja.github.io/micaOS/Mica-Web.html) i connecta la Mica per [USB](https://borborborja.github.io/micaOS/Mica-Web.html#usb) o [Bluetooth](https://borborborja.github.io/micaOS/Mica-Web.html#bluetooth). Pots canviar els ajustos, instal·lar esferes i fer una còpia del rellotge sense el mòbil. Per rebre les notificacions d’Android necessites Pocket.

1. **Comprova el model.** Aquesta versió és per a la **1.75C** amb pantalla rodona de 466 × 466, 32 MiB de memòria flaix i 8 MiB de PSRAM. Comprova la referència a la placa o a la capsa.
2. **Primera instal·lació.** Connecta un cable USB-C de dades i obre l’[instal·lador](https://borborborja.github.io/micaOS/install.html) amb Chrome o Edge per a ordinador. Prem **Fes una còpia** i desa el fitxer de 32 MiB en un lloc privat. Tria **Instal·la per USB**, selecciona el mateix port i espera que acabi la verificació.
3. **Vincula el mòbil o fes servir el navegador.** Instal·la Pocket des de [Borja · Apps a F-Droid](https://borborborja.github.io/fdroid/#cat.micaos.android) o baixa l’[APK signat](https://github.com/borborborja/micaOS/releases/download/micaOS-v1.0.0/Mica-Pocket-1.0.0.apk). Per configurar la Mica sense cap app, obre el panell web del rellotge i segueix els dos codis QR.

> **Vens de la beta 20 de Pocket?** Actualitza la mateixa aplicació, desbloqueja el rellotge i toca **Rellotge → Comprova micaOS 1.0.0 · OTA**. Compara el codi i confirma al canell. Aquesta via funciona des de les betes 8 a 20 de Pocket. Amb les anteriors, fes servir l’USB i tria **Actualitza i conserva les dades**. El formatatge esborra les dades.

El rellotge també pot cercar [actualitzacions signades per Wi-Fi](docs/actualitzacions.md). Pocket permet [exportar els ajustos en JSON o incloure els fitxers en un ZIP](docs/pocket-copies-ota.md), compartir la còpia i triar què vols restaurar.

## Desenvolupament i col·laboració

Aquí tens el [firmware](HaloWatch/), l’[aplicació d’Android](companion/android/), els [projectes d’Apple](companion/apple/), el [gestor web](browser/), l’[instal·lador](installer/) i el [simulador](simulator/). Per compilar, [prepara les eines](docs/desenvolupament.md) i executa `tools/firmware.sh` per al rellotge o `tools/android.sh` per a Pocket.

[Guia de funcions](docs/recorregut.md) · [Guia de desenvolupament](docs/desenvolupament.md) · [Format d’apps MICA2](docs/mica2.md) · [Privacitat](docs/privacitat.md) · [Resultats de les proves](docs/release-checks.md) · [Comunica un problema](https://github.com/borborborja/micaOS/issues)

Si comuniques un problema, indica les versions de la Mica i de Pocket i revisa el [diagnòstic](docs/diagnostic.md) abans de compartir-lo. Mantén en privat les còpies de seguretat i les claus d’accés.

Basat en [HaloWatch](https://github.com/PopaSpinka/HaloWatch). El codi del projecte es distribueix amb [llicència MIT](LICENSE). Consulta els [crèdits i les llicències de tercers](docs/credits.md).
