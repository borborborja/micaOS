# Instal·la i actualitza micaOS

**Canal oficial.** El sistema per a la Waveshare ESP32-S3 Touch AMOLED **1.75C** es distribueix en un `.mica` signat. La RC15 ocupa 2,74 MB. El pots baixar amb el mòbil, obrir amb l’instal·lador USB o rebre directament al rellotge per Wi-Fi (OTA).

| Què tens ara? | Quin camí et convé? |
|---|---|
| Una placa nova o un sistema que no arrenca | Obre l’[instal·lador](https://borborborja.github.io/micaOS/) en un ordinador, fes una còpia i utilitza **Instal·la per USB**. |
| RC13 o RC14 amb la mateixa clau | Baixa la RC15 a **[Actualitza](https://borborborja.github.io/micaOS/#actualitza)** i passa el fitxer pel **Panell web** del rellotge. |
| La RC15 o una versió posterior | Obre **Ajustos → Sistema → Actualitzacions**. Només cal internet per Wi-Fi. |
| Un fitxer desat i cap connexió a internet | Des del mòbil, obre el panell del rellotge. Des de l’ordinador també pots obrir **Actualitza → Ja tinc un .mica** a l’instal·lador local. |

La RC15 és la **primera candidata del canal públic de micaOS**. Les RC13 i RC14 eren versions internes. Si en tens una, utilitza el panell Wi-Fi per fer el primer salt. Abans d’actualitzar, exporta les [notes importants](copies-audio.md) i conserva una [còpia de recuperació](guia.md).

## Des de Mica Pocket per a Android

Obre **Rellotge → Actualització i formatatge**. Des de la beta 8 del rellotge pots enviar la versió inclosa a l’APK o una publicació oficial per Bluetooth. Per activar aquesta funció a la beta 7 o anterior, actualitza una vegada per USB conservant les dades. [Còpies, OTA, USB i formatatge](pocket-copies-ota.md).

## Des de Mica Web

El [gestor de la beta 20](mica-web.md) permet enviar el paquet inclòs per Bluetooth o USB a les betes 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 i 19. Obre **Rellotge → Actualització i formatatge**, selecciona la versió inclosa i comprova l’enllaç. Accepta únicament si coincideix el codi del canell. L’actualització es conserva separada del formatatge.

El panell Wi-Fi antic només reconeix paquets oficials. A partir de la beta 10, el panell de la versió de prova també admet un fitxer signat del canal Pocket amb extensió `.micabeta` i revisió posterior. No cal canviar el nom del fitxer.

## Des del rellotge

1. A **Ajustos → Wi-Fi** desa una [xarxa de 2,4 GHz](connexions.md) amb internet. El punt d’accés d’un telèfon també serveix. Comprova l’hora. Connecta l’USB o tingues almenys un **35 % de bateria**. Acaba les gravacions i les transferències.
2. Obre **Ajustos → Sistema → Actualitzacions → Cerca**. Confirma **Usa el Wi-Fi**. El Bluetooth es posa en pausa mentre s’utilitza el Wi-Fi. La cerca demana els primers 132 bytes del fitxer per comprovar la signatura, el model i la revisió.
3. Si hi ha una versió nova, revisa el número, la mida i l’empremta. Prem **Baixa** i espera que es verifiqui. La Mica escriu per blocs a la segona ranura del sistema sense ocupar l’espai de les notes.
4. Quan aparegui **Verificada**, prem **Reinicia**. Mantén l’alimentació fins a tornar a l’esfera. Comprova la versió i que les notes, els ajustos i les apps continuïn disponibles.

| On és | Cerca | Connexió | Nova versió |
|---|---|---|---|
| ![Menú de sistema](previews/system.png) | ![Cerca al rellotge](previews/ota-check.png) | ![Permís per al Wi-Fi](previews/ota-wifi.png) | ![Versió oferta](previews/ota-new.png) |

| Baixada | Abans de reiniciar | Si la signatura falla | Demostració web |
|---|---|---|---|
| ![Indicador de progrés](previews/ota-download.png) | ![Revisa i confirma](previews/ota-review.png) | ![Paquet rebutjat](previews/ota-invalid.png) | ![Menú de prova del simulador](previews/ota-demo.png) |

Les captures les dibuixa el firmware. La RC15, les mides i les empremtes de l’exemple són dades de prova. Al [simulador web](https://borborborja.github.io/micaOS/Prova-micaOS.html) pots consultar el menú en mode de demostració. La descàrrega des del canell i el canvi de ranura necessiten el dispositiu.

**Tu decideixes quan reiniciar.** Si cancel·les, surts de la pantalla o deixes passar 90 segons a la confirmació, es manté el sistema actual. Si es talla la xarxa, torna a cercar i a baixar el paquet. Si la primera arrencada falla abans que el sistema es confirmi, el carregador pot recuperar la versió anterior a l’arrencada següent. Si la Mica no arrenca, utilitza la [recuperació per USB](guia.md).

## Des del mòbil o l’ordinador

![Pestanya Actualitza amb la RC14 servida des d’un web local](previews/web-actualitza.png)

**Amb el panell Wi-Fi, també des de les proves internes**

1. Amb internet, obre **Actualitza → Baixa el .mica** i desa el fitxer. Si tens l’HTML autònom, el pots extreure sense internet. Anota les primeres 16 xifres hexadecimals de l’empremta SHA-256 de l’aplicació.
2. Al rellotge, obre **Apps → Panell web**. Uneix-te a la xarxa temporal amb el primer QR, obre l’adreça del segon i introdueix el PIN. El telèfon pot avisar que aquesta xarxa no té internet.
3. A **Sistema**, tria el `.mica` desat i envia’l. Compara l’empremta amb la de la pantalla del rellotge i confirma-hi la instal·lació. Ha de coincidir la clau pública de la versió d’origen i la nova. La RC13 i la RC14 d’aquest lliurament comparteixen clau.

**Amb l’instal·lador USB**

La versió web consulta `latest.mica` en obrir-se i amb **Cerca de nou**. La versió autònoma `Installa-micaOS.html` conté el sistema i funciona sense connexió. Per utilitzar el teu fitxer tria **Actualitza → Ja tinc un .mica**, comprova la versió i continua amb la instal·lació per USB. Utilitza Chrome o Edge per a ordinador i un cable de dades.

Per preparar una placa buida, l’instal·lador aporta també el carregador, el mapa de particions i el selector d’arrencada. La música és opcional. **No escriguis un `.mica` directament a una adreça de flaix**. Té una capçalera signada i conté l’aplicació. Si el mapa de particions canvia en una versió futura, caldrà un instal·lador compatible. Per gestionar la placa després de l’actualització, obre la versió corresponent de Mica Web o de l’instal·lador perquè puguin verificar-ne l’empremta.

## Si hi ha algun problema

| Avís o situació | Què pots fer |
|---|---|
| Encara no hi ha cap versió publicada | Conserva la versió actual o utilitza un `.mica` de confiança pel panell. |
| No es pot connectar | Revisa la xarxa i l’hora, tanca les altres transferències i torna a cercar. Els portals d’hotel que demanen iniciar sessió poden impedir l’accés. |
| El fitxer ha canviat | Hi pot haver una publicació nova entre la cerca i la baixada. Torna a cercar i revisa la nova oferta. |
| Paquet o signatura incorrectes | Comprova el model, la versió i qui ha signat el fitxer. Les compilacions de desenvolupament amb una clau diferent no serveixen per actualitzar aquesta Mica. |
| La suma del fitxer i la de la pantalla són diferents | La pantalla mostra l’inici del SHA-256 de l’aplicació. La suma de la descàrrega inclou també els 132 bytes de capçalera. Compara sempre el mateix tipus d’empremta. |

## Publica una versió a GitHub

Des de la RC15, el rellotge consulta directament [latest.mica](https://borborborja.github.io/micaOS/latest.mica). El web comprova la mateixa signatura. [GitHub Releases](https://github.com/borborborja/micaOS/releases) conserva una còpia per versió, l’instal·lador autònom i el ZIP del web. Les candidates apareixen com a *Pre-release*. La versió que ofereix Pages es pot descarregar sense iniciar sessió.

### Preparació inicial

1. Integra i revisa el codi i `.github/workflows/firmware.yml` a la branca protegida `main`. Revisa també els canvis a les eines de compilació abans d’autoritzar l’ús de la clau. A **Settings → Pages**, escull [GitHub Actions com a font](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages).
2. Crea l’entorn de signatura `micaos-signing` restringit a `main`, amb revisió per a l’accés als secrets. Protegeix també l’entorn `github-pages`. Desa la clau ECDSA P-256 que correspon a `tools/ota-release.spki` com a [secret de l’entorn](https://docs.github.com/en/actions/how-tos/write-workflows/choose-what-workflows-do/use-secrets) `MICA_OTA_SIGNING_PEM`. Conserva una còpia privada, xifrada i separada. No la posis al repositori, als artefactes, als paràmetres públics ni als registres.
3. Per a un domini propi, defineix la variable de repositori `MICA_UPDATE_URL` **abans de compilar**. Per defecte el flux fa servir `https://PROPIETARI.github.io/REPOSITORI/latest.mica`. Mantén l’URL accessible per als dispositius ja instal·lats. La web llegeix `./latest.mica` des de la seva pròpia carpeta.
4. Si mantens una distribució independent, crea i conserva la teva pròpia clau. Substitueix només la referència pública de `tools/ota-release.spki` pel DER SubjectPublicKeyInfo en base64, en una línia. Una Mica que confia en una altra clau necessitarà una instal·lació USB per passar a aquesta distribució.

### Cada versió

| Acció a GitHub Actions | Què produeix |
|---|---|
| Pujada de codi o petició d’integració | Compilació i proves amb clau de laboratori temporal. Es poden descarregar `latest.mica`, `micaOS-web.zip` per allotjar el web i el paquet de l’instal·lador. Aquesta signatura només serveix amb el firmware de la mateixa prova. |
| **Run workflow → main → sign_candidate** amb versió `-rcN` | Candidata signada amb la identitat protegida. Es pot descarregar des de l’execució. El canal públic es manté intacte. |
| **Run workflow → main → publish_candidate** amb versió `-rcN` | Publica el web, la descàrrega OTA i una versió de prova a Releases si encara no hi ha cap estable. Rebutja una reversió i una etiqueta amb fitxers o codi diferents. |
| **Run workflow → main → publish** amb versió final | Després de les proves i l’aprovació, el flux crea la publicació `micaOS-vVERSIÓ`, torna a baixar `latest.mica`, el compara byte a byte i desplega l’instal·lador i el fitxer a Pages. Finalment comprova l’URL del rellotge amb una petició de capçalera i una de completa. |

Escull com a màxim una de les tres opcions. Incrementa la versió a cada canvi del firmware distribuït i segueix la [validació en placa](release-checks.md) abans de publicar com a estable. Un rellotge estable només ofereix per internet versions estables més noves. El panell local permet reinstal·lar explícitament la mateixa revisió signada. Si falla el desplegament de Pages després de crear la publicació, reprèn la feina de publicació amb el mateix artefacte. El flux rebutja sobreescriure una versió amb bytes diferents.

### Actualitza només el web

Si només has canviat l’instal·lador, executa [micaOS · refresh the web installer](https://github.com/borborborja/micaOS/actions/workflows/pages.yml) des de main. El flux comprova la versió publicada i la signatura, compila el JavaScript i desplega el web. El mateix fitxer OTA continua disponible al rellotge.

### Comprovació local i allotjament propi

També pots baixar el [web de la RC15 per a allotjament propi](https://github.com/borborborja/micaOS/releases/download/micaOS-v0.9.0-rc15/micaOS-web-0.9.0-rc15-pages.zip) amb el mateix fitxer OTA signat. Mantén les respostes sense compressió quan el rellotge demani la versió amb `Accept-Encoding: identity`.

Després de [compilar el projecte](desenvolupament.md), prepara una carpeta nova. L’opció `--pinned` comprova que la identitat és la de la distribució. Omet-la només si estàs provant una compilació amb clau pròpia de laboratori.

```sh
python3 tools/update_site.py stage --pinned --zip build/micaOS-web.zip build/pages
python3 -m http.server 8080 --bind 127.0.0.1 --directory build/pages
```

Obre `http://127.0.0.1:8080/#actualitza` al mateix ordinador. **Baixa el .mica** ha de donar el mateix contingut que `build/pages/latest.mica`. Per publicar a un allotjament propi pots descomprimir `build/micaOS-web.zip` a l’arrel del lloc o en una subcarpeta. Conté només els fitxers preparats a la carpeta de Pages. Serveix l’HTML i l’actualització des del mateix origen HTTPS. El rellotge requereix un certificat de confiança i una resposta directa amb `Content-Length`, sense redireccions, autenticació ni compressió del fitxer. És preferible admetre `Range: bytes=0-131` i respondre amb `206` i el `Content-Range` exacte. Si el servidor respon `200` a la cerca, el rellotge llegeix la capçalera i tanca la connexió. Per a proves amb un domini diferent cal preparar el firmware amb la seva URL HTTPS.

Consulta [com funciona l’arrencada OTA d’ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/ota.html), les [proves de fallada a l’emulador](../tests/qemu/README.md) i els [límits de la protecció de les dades](privacitat.md).
