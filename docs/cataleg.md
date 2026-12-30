# Catàleg d’esferes, mascotes i apps

[Instal·la Mica Pocket](pocket.md) a Android i comprova que a **Ajustos** hi diu **0.9.0-rc15.18**. El catàleg és dins la mateixa aplicació. La portada inclou nou esferes, tres mascotes i catorze apps. Les cinc esferes [Aire](../extras/aire/) es desen al rellotge quan les tries.

## Des del mòbil

1. Obre **Rellotge → Catàleg**. Tria **Esferes**, **Mascotes** o **Apps**. Per exemple, toca **Aire · Litoral** per veure-la de prop.
2. Desbloqueja la Mica i connecta-la per Bluetooth o [per cable](#envia-per-cable). Toca **Instal·la i activa**, **Adopta** o **Instal·la**. Comprova el nom i el codi que apareixen al rellotge i confirma-hi el canvi.
3. Per canviar d’esfera o treure contingut, obre **Catàleg → Instal·lats**. Toca **Activa** o **Desinstal·la**. Pots cancel·lar abans d’enviar l’ordre i també des del rellotge.

Pocket inclou una còpia del [catàleg micaOS](https://raw.githubusercontent.com/borborborja/micaOS/codex/mica-pocket-usb/catalogue/index.micarepo). Pots obrir-la i enviar-ne el contingut sense internet. Amb **Repositoris → Actualitza** pots consultar-ne les novetats. **Còpia inclosa** recupera l’índex original de l’APK.

## Envia per cable

1. Amb la Mica encesa i desbloquejada, connecta-la a Android amb un cable de dades. El mòbil ha d’admetre USB host. Mantén el rellotge en funcionament normal.
2. A **Rellotge → Cable USB detectat**, toca **Envia contingut per USB**. També pots obrir **Catàleg** o **Taller** i tocar **USB**. Accepta el permís d’Android. Espera la marca **USB ✓**. Tanca abans altres aplicacions que facin servir el mateix port.
3. Tria la mascota, l’esfera o l’app. Per a les mascotes, comprova el número de perfil de destinació. Revisa el que vols instal·lar i accepta-ho a la pantalla de la Mica. Espera la confirmació abans de desendollar el cable.
4. Si el cable es desconnecta, revisa **Instal·lats** abans de repetir. Amb **USB** pots tornar a provar la connexió o tornar al canal habitual de Pocket.

Des de la beta 15 pots deixar el Bluetooth de la Mica connectat. Acaba primer les gravacions, les consultes de veu i les altres transferències. Si tens firmware anterior i Pocket diu que el rellotge està ocupat, desconnecta el Bluetooth al rellotge i torna-ho a provar.

Si veus **USB !**, toca’l per tornar-ho a provar o per triar **Bluetooth o Wi-Fi**. En perdre el cable, Pocket atura la transferència. Cal triar expressament el nou canal.

L’enviament fa servir el gestor de contingut de la Mica. Conserva el firmware i les dades del rellotge. Per actualitzar el sistema ves a **Actualització i formatatge**.

## Instal·la un fitxer del mòbil

Obre **Rellotge → Catàleg → Instal·la des d’un fitxer**. Pots triar una app MICA1, una app o esfera MICA2 en font o compilada, una mascota `.micapet` o un full compatible de [ChatGPT Pets](taller.md#importa-una-mascota-de-chatgpt-pets) en PNG o WebP. Es poden obrir fitxers directament sense publicar un repositori.

Revisa el nom, la mida i la vista prèvia disponible. Tria només contingut d’origen conegut. La comprovació de format i CRC ajuda a detectar danys, però no certifica l’autoria. Connecta la Mica i confirma la instal·lació al rellotge. Pots treure l’element a **Instal·lats**.

| Instal·la al Catàleg | Crea al Taller |
|---|---|
| ![Catàleg i selector de fitxers del mòbil](previews/pocket-cataleg.png) | ![Set plantilles d’esferes i apps i vista prèvia](previews/pocket-taller.png) |

## Des del rellotge, sense telèfon

Cal la **beta 5 o posterior**. Per actualitzar el firmware amb el telèfon, segueix la [guia del cable USB](pocket.md#actualitza-amb-un-cable-des-dandroid) i deixa seleccionat **Actualitza i conserva les dades**.

1. Desa una xarxa Wi-Fi de 2,4 GHz amb accés a internet a **Ajustos → Wi-Fi**. Comprova la data i l’hora.
2. Des de l’esfera, entra a **Apps → Catàleg → Explora per Wi-Fi**. Confirma la connexió. Mentre s’usa el Wi-Fi, el Bluetooth es pot interrompre. En acabar es recupera la política de connexió del rellotge.
3. Tria una categoria, passa pàgina amb les fletxes o lliscant i toca el contingut. Per instal·lar una mascota a la beta 18, toca el perfil per canviar el destinatari. Revisa la mida, prem **Instal·la** i confirma. La Mica descarrega l’índex i només el paquet triat. Les miniatures es mostren a Pocket.
4. **Catàleg → Instal·lats** funciona sense cap connexió. Toca l’element i tria **Activa** o **Desinstal·la**. Revisa l’avís abans d’acceptar-lo. Si ho cancel·les, es conserva l’element.

Hi ha lloc per a quatre esferes pròpies, tres mascotes personalitzades i vuit apps. Si desinstal·les l’esfera activa, se’n recupera una de disponible. Quan retires una mascota es recupera el personatge inicial d’aquell perfil. Les altres mascotes es conserven. Desinstal·lar una app elimina les dades locals que hi estan associades. Les opcions de fàbrica es conserven.

## Afegeix un repositori

Qualsevol persona pot allotjar un índex compatible en un servidor HTTPS. Afegeix només fonts de confiança. El servidor rep les peticions d’índex, paquets i miniatures. Les comprovacions de resum detecten canvis respecte de l’índex. L’autor del repositori decideix què hi publica.

- A Pocket obre **Catàleg → Repositoris**, escriu l’adreça i prem **Afegeix**. Toca una font per explorar-la. Pots desar fins a dotze fonts addicionals.
- Si la Mica està connectada i té la beta 5 o posterior, **Envia l’adreça a la Mica** et permet evitar escriure-la al rellotge. Comprova el domini i confirma l’operació a la Mica.
- Al rellotge obre **Catàleg → Repositoris → Afegeix repositori**. El teclat accepta una adreça curta com `example.org/mica`. La Mica hi afegeix `https://` i `/index.micarepo` i comprova l’índex per Wi-Fi. Pots desar quatre fonts més.
- **Treu de Pocket** i **Treu el repositori** només esborren l’adreça de la llista del dispositiu des d’on ho fas. Es conserva el contingut instal·lat. El repositori integrat sempre és disponible a la llista.

## Publica un catàleg propi

Des de l’arrel del projecte, amb Node.js 22 o posterior, crea una carpeta estàtica. Per exemple, aquesta ordre hi inclou una esfera, una mascota i una app.

```sh
node tools/catalogue.cjs "La meva col·lecció" build/exemple \
  extras/aire/aire_litoral.micaface mascotes/Nuc.micapet apps/daus.micaapp
```

Puja `build/exemple/index.micarepo` i la carpeta `build/exemple/data/` a la mateixa ruta pública. Serveix els fitxers per HTTPS amb certificat vàlid, accés directe i resposta 200, sense autenticació, redireccions ni compressió de transport. Actualitza primer `data/` i després l’índex. Conserva els fitxers antics mentre hi hagi clients amb índexs desats.

Amb `--previews carpeta` abans del nom pots incloure miniatures PNG de fins a 466 × 466 i 96 KiB, per exemple `face-aire_litoral.png` o `app-daus.png`. Per reconstruir el catàleg integrat amb les imatges generades pel motor gràfic, executa `tools/simulator.sh`, `node tools/catalogue.cjs --builtin` i `node tests/catalogue.cjs`. Aquest pas també fa servir FFmpeg.

### Format de l’índex

Document UTF-8 d’un màxim de 20 KiB, amb entre 1 i 64 files i finals de línia LF o CRLF.

```text
MICA-REPO|1|nom
tipus|id|versió|bytes|crc32|sha256|color|títol|subtítol|icona|sha256_miniatura
```

La segona línia descriu els camps de cada entrada. El tipus és `face`, `pet` o `app`. L’identificador té fins a 12 caràcters, comença amb una lletra minúscula i admet minúscules ASCII, dígits i guió baix. La versió és un enter d’1 a 65535 i el color va de 0 a 4. Fes servir una versió superior quan actualitzis una app o una esfera amb el mateix identificador. Els resums, el CRC i la icona s’escriuen en hexadecimal minúscul. Si no hi ha icona o imatge, posa-hi `-`.

Els fitxers són `data/<sha256>.bin` i, opcionalment, `data/<sha256_miniatura>.png`. El generador compila les fonts MICA2. El rellotge valida el fitxer abans de demanar confirmació. Els límits d’entrada són 12 KiB per a MICA2, 2 KiB per a MICA1 i 40 094 o 51 326 bytes per a MPX1 i fins a 768 KiB per a MPX2. Per a les mascotes [d’estil suau](taller.md#importa-una-mascota-de-chatgpt-pets) cal la beta 10 o posterior al rellotge. Una adreça admet fins a 192 caràcters i el domini, fins a 80. Utilitza una ruta simple sense consultes, fragments, credencials ni espais.
