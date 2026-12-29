# MICA2 · crea esferes i aplicacions

MICA2 és un format declaratiu de micaOS. Descrius el que ha d’aparèixer a la pantalla i què passa quan la toques. Un document JSON inclou el dibuix, els estils, els recursos, les fórmules i la interacció. El Taller el compila localment i el rellotge interpreta el resultat amb límits fixos. L’ESP32 no necessita carregar HTML, CSS, JavaScript, imatges externes ni un navegador.

![Meridià, Marea, Refugi i Radar a la mateixa hora, capturades del motor de micaOS](previews/esferes-mica2.png)

| Plantilla editable | Què hi pots aprendre | Mida compilada |
|---|---|---|
| [Meridià](../designs/faces/meridia.micaface) | Esfera analògica de llautó amb graduació de minuts, agulla de segons i versió de repòs | 762 B |
| [Marea](../designs/faces/marea.micaface) | Hora i minuts apilats, indicador circular de bateria i data lateral | 528 B |
| [Refugi](../designs/faces/refugi.micaface) | Paisatge de píxel amb paleta indexada i hora modular | 802 B |
| [Radar](../designs/faces/radar.micaface) | Rellotge de segments amb mascota, temperatura i accés a Casa | 625 B |

![El pot abans i després de desar un compte, i Ritme abans i durant l’interval](previews/apps-mica2.png)

| Plantilla editable | Què hi pots aprendre | Mida compilada |
|---|---|---|
| [El pot](../designs/apps/pot.micaapp) | Reparteix un compte amb propina. Variables, operacions, decimals, resum i persistència | 935 B |
| [Ritme](../designs/apps/ritme.micaapp) | Intervals de vint segons. Temporització, canvi de pantalla, progrés circular i recompte | 879 B |
| [Llanterna](../designs/apps/llanterna.micaapp) | Tres tons i tres intensitats. Opacitat condicional, controls que s’amaguen i pausa per inactivitat | 1.592 B |

![Els tres tons de la llanterna i el mode de pausa](previews/llanterna.png)

La [llanterna integrada](gestos.md) utilitza el mateix programa MIC2 de la plantilla. La pantalla `controls` passa a `feix` al cap de cinc segons. Després de 55 segons sense tocar-la, `feix` passa a `pausa`. Els registres `to` i `nivell` conserven les preferències. Les tres pantalles tenen temporitzador perquè la sessió següent comenci a `controls`. Una app instal·lada amb el mateix identificador substitueix la drecera mentre la tinguis instal·lada. Per crear una variant independent, canvia l’`id`.

Les captures les produeix el motor del rellotge compilat a WebAssembly amb dades de mostra. Les mides corresponen als programes MIC2 de les plantilles, sense les capçaleres de desament ni les dades del transport.

## Primer disseny en cinc minuts

1. Obre [Crea sense connexió](https://borborborja.github.io/micaOS/Prova-micaOS.html#crea) o ves a **Mica Web → Taller → Crea** i tria el destí virtual. Per començar, toca **Marea**.
2. Escriu un títol, per exemple «Badia», canvia l’identificador a `badia` i tria els colors. Un identificador diferent conserva l’original. Si vols actualitzar un disseny ja instal·lat, mantén l’identificador i augmenta la versió.
3. A la mateixa pantalla circular, prem **Disseny** per veure el projecte i **Rellotge** per tornar a la Mica en ús. Prova la vista activa i **Repòs**. Canvia l’hora, la bateria, l’estalvi i la disponibilitat de la previsió. Toca la vista per comprovar les zones. A les apps també pots provar pantalles i modificar comptadors. La vista prèvia té el seu propi estat. Cap toc de prova inicia una conversa ni envia ordres a casa.
4. Obre l’editor de codi i modifica el JSON. El Taller comprova el document, mostra els errors i calcula la mida i el CRC. **Desa el fitxer** conserva la font editable. El botó per recuperar l’edició anterior conserva un canvi de projecte durant la sessió. Exporta el fitxer abans de tancar o de canviar de destí.
5. Prem **Instal·la i activa** per a una esfera o **Instal·la** per a una app. Confirma la petició a la pantalla circular. Llisca de costat per recórrer les esferes i els ginys. Mantén premuda l’esfera un segon per [canviar-la de lloc](gestos.md). De fàbrica, lliscar amunt obre el menú d’apps. També pots activar directament una esfera de la llista o assignar [Esfera següent a BOOT](boto.md).
6. Per passar-ho al dispositiu, utilitza el traspàs de [Mica Web](mica-web.md) o connecta’t al **Taller físic** per Bluetooth i importa la font. El [panell del punt d’accés](guia.md) i el Taller de [Pocket](pocket.md) també compilen i instal·len els documents. La vista interactiva del motor és a Mica Web i a la demo.

El perfil desat de Mica Web conserva els programes instal·lats. Guarda també els originals `.micaface` i `.micaapp`. La compilació descarta els noms dels estils i les variables i substitueix les fórmules per instruccions. El binari no permet recuperar fidelment el document font.

## Edita les capes a la vista prèvia

A Mica Web, amb connexió o sense, tria **Edita les capes**. El rellotge de prova atura el temps de l’escena i mostra una creu sobre el punt de referència de la capa. Tria una capa a **Capa seleccionada**. Amb el selector de pantalla pots canviar a **Repòs** o entre les pantalles de l’app. Si toques l’esfera gran del costat estaràs controlant la Mica virtual.

- Arrossega sobre la vista petita per moure la capa seleccionada. No cal encertar la creu. També pots donar focus al llenç i utilitzar les fletxes, o Majúscules i les fletxes per fer passos de deu píxels. Amb Esc pots cancel·lar el desplaçament en curs.
- Canvia les coordenades, la mida, la font o el text als camps. Obre **Més propietats** per editar el color, la visibilitat, l’opacitat i altres atributs de la forma. Aplica el valor amb Retorn o en sortir del camp. Si el compilador troba un error, es conserva la capa anterior.
- Les coordenades amb fórmula es protegeixen de l’arrossegament. Substitueix-les explícitament per nombres si les vols moure amb el dit. En moure una línia es traslladen els dos extrems. Les zones de toc són independents. Ajusta-les a `taps` al JSON.
- **Enrere** i **Endavant** canvien l’ordre de dibuix. **Duplica** i **Afegeix** insereixen la capa després de la seleccionada. **Desfés** recupera fins a 16 edicions de capes del mateix document. En canviar de font o editar les metadades es reinicia aquest historial.
- Prem **Prova el disseny** per tornar al mode tàctil i començar una sessió nova de la vista prèvia. Desa el fitxer i instal·la’l quan et convingui.

## Eines per a desenvolupadors

Des de l’arrel del projecte o del paquet descomprimit es pot utilitzar Node.js sense instal·lar dependències. El CLI i el Taller comparteixen [el compilador](../sdk/mica.js). El navegador no necessita Node.js.

```sh
node sdk/mica.cjs new face badia
node sdk/mica.cjs new app comptador
node sdk/mica.cjs check badia.micaface comptador.micaapp
node sdk/mica.cjs build sortida badia.micaface comptador.micaapp
```

`new` crea un document mínim i protegeix els fitxers que ja existeixen. `check` valida tot el lot i torna un codi diferent de zero si hi ha errors. `build` escriu `sortida/face-badia.mic2` i `sortida/app-comptador.mic2` quan tot el lot és vàlid. Un mateix lot no pot contenir dues versions de la mateixa mena i identificador. Al Taller, importa la font JSON.

Afegeix el camp opcional `"$schema":"./sdk/mica.schema.json"` si el fitxer és a l’arrel. Ajusta la ruta segons el directori. L’[esquema JSON](../sdk/mica.schema.json) serveix per a l’autocompleció i els tipus estructurals. El compilador també comprova noms, referències, caràcters, bytes, fórmules, límits globals i ordre de les accions. El rellotge torna a validar el programa rebut. Consulta l’[especificació del binari MIC2 i del protocol](mic2.md) per escriure un altre compilador o client.

```js
const fs = require("node:fs");
const Mica = require("./sdk/mica.js");
const source = fs.readFileSync("designs/faces/refugi.micaface", "utf8");
const result = Mica.compile(source);
console.log(result.id, result.size, result.crc, result.inputs, result.warnings);
fs.writeFileSync("refugi.mic2", result.bytes);
```

Per conservar la detecció de claus duplicades, passa el text directament a `compile`. També accepta objectes JSON ja construïts. `read(text)` comprova la sintaxi, la mida i els duplicats. `packed(bytes)` identifica la signatura i `info(bytes)` llegeix les metadades de programes prèviament validats. Cap d’aquestes dues últimes funcions valida el cos complet d’un binari aliè.

## Una esfera completa

Desa aquest exemple com a `vespre.micaface`. El text es tenyeix amb el color triat al rellotge, l’arc representa els minuts i el toc central obre l’assistent. En repòs només hi ha l’hora.

```json
{
  "format": "MICA2",
  "kind": "face",
  "id": "vespre",
  "version": 1,
  "title": "Vespre",
  "subtitle": "Minuts en una volta",
  "palette": {"ombra": "#17272A", "clar": "#FFEDD2"},
  "styles": {"ring": {"stroke": 8}},
  "layers": [
    {"type": "arc", "style": "ring", "r": 207, "fill": "ombra"},
    {"type": "arc", "style": "ring", "r": 207, "fill": "accent",
     "sweep": "minute * 6", "when": "valid"},
    {"type": "text", "font": "pixel", "text": "{time}", "fill": "accent",
     "size": 95, "width": 348},
    {"type": "text", "y": 321, "text": "{date}", "fill": "clar", "size": 25}
  ],
  "ambient": [
    {"type": "text", "text": "{time}", "font": "dots", "size": 52}
  ],
  "taps": [
    {"x": 233, "y": 233, "w": 340, "h": 126, "do": [{"open": "assistant"}]}
  ]
}
```

## Una app completa

Desa aquest exemple com a `tirada.micaapp`. Un toc genera un nombre de l’1 al 6 i incrementa el comptador. La variable `dau` conserva l’última tirada. El botó inferior posa el recompte a zero.

```json
{
  "format": "MICA2",
  "kind": "app",
  "id": "tirada",
  "version": 1,
  "title": "Tirada",
  "subtitle": "Un dau de sis cares",
  "icon": "7e42a58181a5427e",
  "tint": 4,
  "vars": {"dau": 1, "cops": 0},
  "screens": [
    {
      "id": "inici",
      "layers": [
        {"type": "text", "y": 80, "text": "Tirades · {cops}"},
        {"type": "rect", "y": 208, "w": 178, "h": 178, "radius": 34, "fill": "accent"},
        {"type": "text", "y": 208, "font": "pixel", "text": "{dau}", "size": 110, "fill": "#081815"},
        {"type": "text", "y": 364, "text": "Reinicia", "font": "bold", "size": 27}
      ],
      "taps": [
        {"x": 233, "y": 208, "w": 178, "h": 178,
         "do": [{"roll": "dau", "sides": 6}, {"set": "cops", "value": "cops + 1"}]},
        {"x": 233, "y": 364, "w": 192, "h": 68,
         "do": [{"set": "cops", "value": 0}]}
      ]
    }
  ]
}
```

## Document i pressupostos de recursos

MICA2 admet JSON UTF-8 sense BOM, comentaris ni comes finals. Les claus distingeixen majúscules de minúscules. Les claus repetides, encara que s’escriguin amb escapes diferents, i els camps desconeguts són errors. La fondària màxima és de 20 objectes o llistes niats.

| Camp comú | Tipus i valor inicial | Significat |
|---|---|---|
| `format` | Obligatori, `"MICA2"` | Versió del llenguatge |
| `kind` | Obligatori, `"face"` o `"app"` | Tipus de document |
| `id` | Obligatori, 1–12 caràcters | Identitat de la peça. `casa` està reservat al sistema. |
| `version` | Enter obligatori, 1–65535 | Augmenta’l per substituir una versió instal·lada. |
| `title` | Obligatori, 1–22 bytes UTF-8 | Nom visible al menú, al catàleg i a la confirmació |
| `subtitle` | Obligatori, 1–30 bytes UTF-8 | Descripció breu |
| `icon` | 16 dígits hexadecimals | Mapa monocrom de 8 × 8. De dalt a baix, dos dígits per fila, bit més alt a l’esquerra. Cal almenys un bit encès. Per defecte `3c42899181423c00` en una esfera i `7e425a5a42427e00` en una app. |
| `tint` | Enter 0–4, inicial 0 | Color de catàleg en ordre menta, préssec, cel, corall, lavanda |
| `refresh` | `"minute"` o `"second"`, inicial `"minute"` | Permís per consumir dades de segons amb la pantalla activa |
| `palette` | Objecte opcional, fins a 32 noms | Colors RGB |
| `styles` | Objecte opcional, fins a 32 noms | Propietats de dibuix reutilitzables |
| `images` | Objecte opcional, fins a 8 imatges | Píxels de 4 bits integrats |
| `$schema` | Cadena opcional de fins a 512 unitats UTF-16 | Pista per a l’editor. El compilador la descarta i no en consulta l’adreça. |

Els noms segueixen `[a-z][a-z0-9_]*` i tenen un màxim de 24 caràcters, llevat de l’identificador del paquet, limitat a 12. `constructor` està reservat a tots els diccionaris. Els identificadors de pantalla són únics dins de l’app. Els noms de variables no poden coincidir amb entrades, funcions o paraules especials del text.

Els títols i subtítols no admeten espais als extrems, barres verticals ni claus. Els textos generals admeten ASCII imprimible i aquests caràcters precompostos addicionals.

```text
ÀÁÈÉÌÍÏÒÓÙÚÜÇÑàáèéìíïòóùúüçñ’¡¿–—−°«»…·
```

Les claus de text delimiten interpolacions. Utilitza una imatge indexada per dibuixar símbols que no siguin a les fonts.

| Recurs | Límit |
|---|---|
| Document font | 65.536 bytes |
| Programa compilat | 12.288 bytes per peça, incloses totes les pantalles i imatges |
| Esferes de l’usuari | 4 addicionals a les 6 integrades |
| Apps instal·lades | 8 en total, compartides entre MICA1, MICA2 i Casa |
| Pantalles d’una app | D’1 a 8 |
| Variables d’una app | De 0 a 8 enters persistents |
| Capes per pantalla | D’1 a 48 actives o d’1 a 10 en repòs |
| Marques de graduació | Fins a 60 per capa i 120 per pantalla activa. En repòs, 12 en total. |
| Zones tàctils | Fins a 12 per pantalla activa |
| Accions per zona | Una en una esfera. D’1 a 12 en una app. |
| Fórmula | 160 caràcters útils, 80 unitats lèxiques, 40 instruccions i 12 valors simultanis a la pila |
| Plantilla de text | Fins a 256 unitats UTF-16, 16 fragments i 80 bytes reservats per al resultat |

El límit del binari és global. Vuit imatges de 128 × 128 no caben juntes en un programa. Redueix la resolució i augmenta `scale`. Els estils estalvien repeticions al document font. Les seves propietats es resolen en compilar cada capa i no creen un motor d’estils al rellotge.

## Esferes, pantalles i capes

Una esfera té `layers` i, opcionalment, `ambient` i `taps` al nivell superior. `ambient` és una segona llista de capes. Si s’omet, s’utilitza el rellotge mínim integrat quan la pantalla sempre activa està habilitada. Les esferes no tenen variables ni temporitzadors propis.

Una app té `screens` i opcionalment `vars` al nivell superior. Cada element de `screens` té `id`, `layers` i els camps opcionals `taps` i `after`. La primera pantalla és la inicial. L’ordre de les capes és de darrere cap endavant. Els píxels que queden fora de la circumferència no són visibles. El fons és negre.

Les coordenades són en píxels sobre un llenç de 466 × 466. L’origen és la cantonada superior esquerra, `x` creix cap a la dreta i `y` cap avall. El centre de referència és (233, 233). Situa els controls dins de la circumferència. Per exemple, un quadrat de 324 × 324 centrat hi cap sencer. Els angles es mesuren en graus, amb 0 a les dotze i sentit horari. Les agulles i els arcs utilitzen el mateix conveni.

| Propietat de capa | Valor inicial | Comportament |
|---|---|---|
| `type` | Obligatori | Una de les onze formes de la taula següent |
| `x`, `y` | 233 i 233 | Centre, inici d’una línia, pivot o punt d’alineació del text. Es limiten entre −466 i 932. |
| `fill` | `"#ffffff"` | Color del text, la figura o el traç. Les capes amb píxels propis fan servir la seva paleta. |
| `opacity` | 100 | Percentatge de 0 a 100. Una opacitat nul·la amaga la capa. |
| `when` | 1 | La capa és visible si l’expressió dona un valor diferent de zero. |
| `style` | Cap | Nom d’un estil. Les propietats escrites a la capa tenen prioritat. |

Totes les propietats numèriques del dibuix accepten un nombre o una expressió entre cometes, amb l’excepció de `count`. Les coordenades, els angles, `when` i `value` admeten valors negatius. Els intervals indicats acoten la geometria que arribarà al motor. Valors de mida nuls poden ocultar una forma.

| `type` | Camps imprescindibles | Opcionals i efecte |
|---|---|---|
| `rect` | `w`, `h` | `radius` inicial 0. Rectangle centrat, fins a 932 × 932. Radi limitat a la meitat del costat més curt. |
| `circle` | `r` | Disc de radi fins a 466. Per a una circumferència buida fes servir `arc`. |
| `arc` | `r` | `start` inicial 0, `sweep` inicial 360, `stroke` inicial 2. Radi fins a 466. Gruix màxim de dues vegades el radi. |
| `line` | `x2`, `y2` | `stroke` inicial 2. Segment des de `x`, `y` fins a `x2`, `y2` amb extrems arrodonits. |
| `hand` | `length`, `angle` | `stroke` inicial 2, `tail` inicial 0. Agulla amb pivot al centre de la capa. Longitud i cua fins a 466. |
| `ticks` | `r`, `length`, `count` | `start` inicial 0, `sweep` inicial 360, `stroke` inicial 2. Marques cap endins, longitud màxima `r`. Amb un arc parcial i més d’una marca s’inclouen els dos extrems. Un cercle complet no repeteix la marca inicial. |
| `bar` | `w`, `h`, `value` | `max` inicial 100, `radius` inicial 0. Omple des de l’esquerra fins a la fracció `value / max` acotada a 0–1. Amb `max` nul o negatiu queda buida. Posa un `rect` a sota per dibuixar el fons. |
| `text` | `text` | `font` inicial `sans`, `size` inicial 24, `width` inicial 400 i `align` inicial `center`. Una sola línia. |
| `image` | `source` | `scale` inicial 1. Nom d’una imatge de `images`, dibuixada pel centre. |
| `weather` | Cap | `scale` inicial 1. Icona nativa de la previsió local. Desapareix si no hi ha dades vàlides. |
| `pet` | Cap | `scale` inicial 1. Postura estàtica de la mascota adoptada. Manté la mida visual de 36 × 39 unitats també amb les imatges suaus MPX2. Si en falta una, es dibuixa un personatge amb l’accent actual. |

`stroke` arriba fins a 64 píxels, o 8 en repòs. `sweep` va de 0 a 360. L’escala de les imatges està limitada a 32 i a un màxim de 932 píxels al costat llarg. Una escala inferior a 0,05 amaga la imatge. La mida nominal del text arriba a 220 píxels o 82 en repòs. L’amplada màxima és 466. El motor redueix l’escala si cal per encabir la línia.

## Paleta, estils i imatges

`fill` admet `"#RRGGBB"`, un nom de `palette` o la paraula reservada `"accent"` per seguir el color del sistema. El resultat es dibuixa en RGB565. Els estils admeten `fill`, `opacity`, `font`, `size`, `width`, `align`, `stroke`, `radius` i `scale`. El conjunt resultant ha de ser vàlid per al tipus de capa. No hi ha cascada ni herència entre estils.

Afegeix aquest recurs al nivell superior d’un document i després incorpora la capa al lloc que vulguis. Amb una escala de 8, aquest dibuix ocupa 56 × 48 píxels.

```json
{
  "palette": {"fulla": "#71E2AB"},
  "images": {
    "brot": {
      "colors": ["fulla", "#D7FFE1"],
      "rows": [".22....", ".211.11", "..1111.", "...11..", "...1...", "...1..."]
    }
  }
}
```

```json
{"type": "image", "source": "brot", "x": 233, "y": 123, "scale": 8}
```

Una imatge té d’1 a 128 files, totes de la mateixa amplada, entre 1 i 128. `.` i `0` són transparents. Els dígits hexadecimals `1` a `f` indexen la llista `colors` a partir d’1. La llista admet d’1 a 15 literals RGB o noms de la paleta. L’accent del sistema és dinàmic i queda exclòs de la taula de colors d’imatge. Cada fila ocupa l’amplada dividida per dos, arrodonida cap amunt. Cada color ocupa quatre bytes al binari.

## Entrades que pot consultar un disseny

Són valors de només lectura que el sistema ja coneix. La font no pot engegar cap ràdio ni sol·licitar una lectura nova d’un sensor. Els indicadors lògics valen 0 o 1.

| Nom | Valor |
|---|---|
| `valid` | Hi ha una hora local vàlida. Si falta, les xifres de calendari i hora valen 0. |
| `hour` | Hora tal com es mostra al sistema. De l’1 al 12 en anglès i de 0 a 23 en les altres llengües. |
| `hour24` | Hora de 0 a 23 independentment de la llengua |
| `minute`, `second` | De 0 a 59. `second` necessita `refresh` de segons i val 0 quan `live` és fals. |
| `day`, `month`, `year` | Dia del mes, mes d’1 a 12 i any complet |
| `weekday` | De diumenge 0 a dissabte 6 |
| `battery` | Percentatge de 0 a 100. El valor −1 indica que no hi ha cap lectura vàlida. |
| `charging`, `usb` | Càrrega en curs i presència d’alimentació USB |
| `economy` | Mode d’estalvi activat |
| `live` | El document demana segons, la vista és activa i l’estalvi està desactivat. |
| `ambient` | La capa pertany a la vista de repòs. |
| `dnd` | No molestis activat |
| `alarm` | Alarma diària local habilitada. No informa de l’hora ni del text d’altres alarmes. |
| `weather` | Hi ha previsió disponible per a l’interval actual. |
| `temperature` | Temperatura en °C arrodonida a l’enter més proper. Comprova `weather` per distingir 0 °C d’una lectura absent. |
| `condition` | 0 sol i núvols, 1 clar, 2 núvols, 3 precipitació. Utilitza’l quan `weather` val 1. |
| `language` | 0 anglès, 1 castellà, 2 català, 3 italià |
| `elapsed` | Segons des de l’entrada a la pantalla actual de l’app. Fins a 1.000.000. |
| `left` | Segons fins a `after` o 0 quan no hi ha temporitzador |
| `linked` | L’enllaç amb el client del telèfon està connectat. El simulador pot emular aquest estat. |

`elapsed` i `left` només són vàlids en una app amb `"refresh":"second"`. En mode d’estalvi, `elapsed` s’arrodoneix cap avall a minuts complets i `left` cap amunt. L’acció temporal es comprova independentment de la xifra dibuixada. Les lectures absents s’han de preveure en el disseny.

```json
[
  {"type": "text", "text": "{battery}%", "when": "battery >= 0"},
  {"type": "text", "text": "--", "when": "battery < 0"},
  {"type": "text", "text": "{temperature}°", "y": 313, "when": "weather"}
]
```

## Expressions

Un literal JSON o una cadena amb una fórmula pot alimentar una propietat. Utilitza un punt decimal i fins a tres decimals. A les fórmules cal posar el zero davant del punt. Els literals arriben a 1.000.000. Per als negatius hi ha la negació unària. No s’hi admeten assignacions, propietats amb punt, índexs, bucles, sintaxi de JavaScript ni codi extern.

Precedència de més forta a més feble. Els operadors binaris del mateix nivell s’agrupen d’esquerra a dreta.

1. Parèntesis, valors, variables, entrades i crides de funció.
2. `-` unari i `!`.
3. `*`, `/` i `%`.
4. `+` i `-`.
5. `<`, `<=`, `>` i `>=`.
6. `==` i `!=`.
7. `&&`.
8. `||`.

| Funció | Resultat |
|---|---|
| `abs(x)` | Valor absolut |
| `floor(x)`, `ceil(x)` | Enter inferior o superior |
| `round(x)` | Arrodoniment a l’enter més proper. En cas d’empat s’allunya de zero. |
| `sin(a)`, `cos(a)` | Sinus i cosinus de l’angle en graus |
| `min(a,b)`, `max(a,b)` | Mínim i màxim |
| `clamp(x,lo,hi)` | Limita `x` a l’interval de `lo` a `hi`. Posa el límit inferior primer. |
| `choose(c,a,b)` | Retorna `a` si `c` és diferent de zero i `b` en cas contrari. |

Els càlculs utilitzen coma flotant de 32 bits. Després de cada operació el resultat se satura entre −1.000.000 i 1.000.000. El divisor amb valor absolut inferior a 0,000001 produeix zero tant a la divisió com al residu. El residu segueix `fmod`, amb el signe del dividend. Les comparacions i operacions lògiques donen 0 o 1. Les dues branques de `choose` i els dos operands lògics s’avaluen sempre. Per evitar problemes de precisió, compara enters o utilitza una tolerància.

| Objectiu | Expressió |
|---|---|
| Agulla de les hores amb minuts | `hour24 * 30 + minute / 2` |
| Arc de bateria amb lectura absent | `clamp(battery, 0, 100) * 3.6` |
| Punt a 160 píxels del centre | `233 + 160 * sin(minute * 6)` per a `x` i `233 - 160 * cos(minute * 6)` per a `y` |
| Una capa només de nit | `hour24 >= 20 \|\| hour24 < 7` |
| Icona de bateria baixa intermitent en actiu i fixa en estalvi | `battery >= 0 && battery < 15 && (!live \|\| second % 2 == 0)` |

Per canviar de color segons una condició, superposa dues capes amb colors constants i condicions `when` complementàries. Per evitar repintats, prioritza un indicador fix davant d’un parpelleig.

## Text, fonts i formats

`align` accepta `left`, `center` i `right`. L’eix vertical és el centre de la línia. Selecciona `sans` o `bold` per als textos generals i `digits`, `pixel`, `dots` o `segment` per als nombres. Les quatre últimes fonts admeten dígits, espais, punt, dos punts, guionet, l’hora i valors numèrics. Les etiquetes i les unitats com % o ° necessiten una capa amb font general.

Al camp `text` es poden barrejar fragments literals i valors entre claus. Les paraules especials no són variables per a fórmules. Amb l’hora sense sincronitzar, `{time}` mostra `--:--` i les altres paraules mostren `--`.

| Interpolació | Resultat o exemple | Reserva |
|---|---|---|
| `{time}` | Hora i minut amb zeros, com `10:08` | 5 bytes |
| `{date}` | Data breu del sistema, com `DS, 19 SET` | 24 bytes |
| `{dayName}`, `{monthName}` | Abreviatures locals del dia de la setmana i el mes | 5 bytes cadascuna |
| `{meridiem}` | `AM` o `PM` | 2 bytes |
| `{expr}` o `{expr:int}` | Enter truncat cap a zero | 8 bytes |
| `{minute:02}`, `{cops:03}`, `{year:04}` | Enter amb amplada mínima i zeros a l’esquerra | 8 bytes |
| `{left:clock}` | Segons no negatius expressats com minuts i segons, per exemple `02:09` | 8 bytes |
| `{expr:fixed1}` i `{expr:fixed2}` | Una o dues xifres decimals amb arrodoniment i punt, com `13.20` | 12 bytes |

La reserva de cada format se suma als bytes UTF-8 dels literals. El compilador rebutja una plantilla que podria superar els 80 bytes encara que avui les xifres ocupin menys. Les fórmules del text admeten el mateix llenguatge que les propietats, per exemple `"{euros * (100 + propina) / 100:fixed2} EUR"`.

## Zones tàctils i privilegis

Cada zona de `taps` declara el centre `x`, `y`, l’amplada `w`, l’alçada `h` i una llista `do`. El centre ha de ser un enter de 0 a 466 i les dimensions han de ser enters de 16 a 466. Són rectangles fixos amb els límits inclosos. El camp opcional `when` és una expressió i pren el valor 1 si s’omet.

La primera zona habilitada que conté el toc consumeix l’esdeveniment. Un `when` a la capa no canvia el de la zona. Si amagues un botó, utilitza la mateixa condició als dos llocs. Les zones de 60–80 píxels d’alçada solen ser més fàcils de tocar. Deixa marges per tornar enrere. Els avisos, els gestos de navegació i els controls del sistema tenen prioritat.

Una esfera només admet una acció `open` per zona. Aquestes són totes les destinacions.

| `open` | Pantalla |
|---|---|
| `assistant` | Assistent. Requereix una acció addicional per començar a parlar. |
| `today` | Avui |
| `alarms` | Rellotges |
| `weather` | Previsió |
| `home` | Casa, si està instal·lada |
| `menu` | Menú d’apps |
| `app.pot` | App instal·lada amb identificador `pot`. Substitueix `pot` per l’identificador desitjat. |
| `app.llanterna` | [Llanterna](gestos.md) des d’una zona de l’esfera. La RC8 obre la integrada quan no hi ha cap còpia pròpia amb aquest identificador. |

Si falta la destinació d’una app o de Casa, s’obre el menú. Utilitza `home` per a Casa. El fet d’obrir una pantalla no concedeix permisos de xarxa, càmera ni veu al disseny.

```json
{"x": 233, "y": 354, "w": 210, "h": 66, "do": [{"open": "app.ritme"}]}
```

## Estat i accions de les apps

`vars` associa noms a enters inicials de 0 a 65.535. Declara’ls tots al document. En un toc, les accions s’executen en ordre sobre una còpia de l’estat. Cada expressió veu els canvis anteriors del mateix toc. Al final s’aplica el conjunt. Només s’admet un `goto` o un `exit` i ha de ser l’última acció.

| Forma JSON | Efecte |
|---|---|
| `{"set":"cops","value":"cops + 1"}` | Assigna el resultat, limitat a 0–65.535 i truncat cap a zero. |
| `{"roll":"dau","sides":6}` | Escriu un enter pseudoaleatori d’1 a `sides`, amb els dos extrems inclosos. `sides` és un enter d’1 a 65.535. Serveix per a usos lúdics. |
| `{"goto":"resum"}` | Obre la pantalla `resum` i posa el temps d’entrada a zero. Pot tornar a la mateixa pantalla. |
| `{"exit":true}` | Tanca l’app. |

El camp opcional `"after":{"seconds":20,"goto":"final"}` dins d’una pantalla canvia de vista quan han passat 20 segons. El temps admès és d’1 a 3.600 segons. Els destins han d’existir. La transició es comprova en primer pla, té prioritat sobre un toc simultani i inicia el temps de la pantalla nova. Si el rellotge ha estat en repòs, la transició es comprova quan l’app torna a rebre actualitzacions. No es reprodueix tota una cadena d’intervals perduts. Per despertar el rellotge amb un avís utilitza els temporitzadors o les alarmes del sistema.

El sistema conserva els registres i l’última pàgina estable. Si surts d’una pantalla amb `after`, l’obertura següent comença a la primera pantalla. La llavor aleatòria i el temps transcorregut són de sessió. Les escriptures es marquen només quan canvien la pàgina persistent o els registres i s’agrupen amb un retard de cinc segons. Una interrupció d’alimentació abans del desament pot perdre els últims canvis. A la demo, les dades s’esborren en recarregar.

## Estalvi i repòs

`"refresh":"minute"` és la política inicial. La capa temporal no exigeix una animació per fotograma. El motor calcula quines entrades utilitza cada pantalla i conserva els resultats mentre aquestes entrades i l’estat no canviïn. Encara que l’hora sigui la mateixa, una dada com la bateria, un canvi de color, una instal·lació o un toc poden provocar una actualització. Les transicions del sistema poden redibuixar la composició sense tornar a avaluar les fórmules.

- Activa `"refresh":"second"` únicament per a funcions que realment ho necessiten. Protegeix una agulla de segons amb `"when":"valid && live"`. L’estalvi desactiva els segons i la vista de repòs sempre els rebutja. Una expressió que menciona `second` dins d’una condició inactiva també necessita el permís.
- El sistema governa l’atenuació, la pantalla sempre activa, el petit desplaçament del dibuix en repòs i l’apagada. `ambient` es limita a `text`, `line`, `arc`, `hand` i `ticks`. Els colors es redueixen i hi ha límits addicionals de gruix, mida i quantitat. En repòs no hi ha zones tàctils de l’autor.
- Per a una AMOLED, deixa negres les superfícies que no necessitis il·luminar. Redueix el nombre de píxels clars, el gruix de les agulles i les àrees que canvien. Una hora petita amb dues agulles fines és una bona alternativa per a `ambient`. Prova que sigui llegible amb la brillantor baixa.
- El programa no pot sol·licitar que es mantingui encesa la pantalla, iniciar un servei persistent, planificar despertars ni obrir connexions pel seu compte. Els dibuixos especials es preparen en PSRAM quan cal. Les capes retenen la geometria i indiquen al motor què ha canviat.

Les proves automàtiques compten les avaluacions del motor en minuts estables, segons actius i mode d’estalvi. El cost elèctric depèn del dibuix, la lluentor, les ràdios i l’ús de la placa. Encara cal mesurar-lo al dispositiu físic.

## Instal·lació, actualització i privacitat

- El document font es queda al client. El programa MIC2 transporta només les dades que necessita el rellotge. La mida i el CRC es comproven abans d’aplicar el canvi. El CRC detecta errors de transmissió. No acredita qui ha creat el document.
- El rellotge verifica el contingut i demana confirmació per instal·lar, actualitzar, retirar o activar des del Taller. Comprova l’identificador, el nom, la versió i el codi. La instal·lació d’una esfera l’activa. Si retires l’esfera activa, es recupera la Mica integrada.
- Per substituir una peça, mantén `kind` i `id` i augmenta `version`. **Actualitzar una app reinicia les seves dades**. Desinstal·lar-la també les esborra. Per fer proves sense perdre-les, crea un identificador nou. La font d’una esfera i la d’una app poden tenir el mateix identificador.
- Les apps de text `MICA1` continuen disponibles al [Taller](taller.md). Comparteixen l’extensió `.micaapp`. El taller distingeix la capçalera `MICA1` del document JSON `MICA2`. El CLI d’aquesta guia valida MICA2. El format d’actualització de firmware `.mica` és independent.
- Les apps d’autor no tenen instruccions per accedir a les notes, els contactes, els missatges, el calendari privat, les credencials, els fitxers, la veu o la xarxa. Tampoc poden enviar accions a Casa ni demanar a OpenClaw que executi una ordre. Les entrades disponibles són les de la taula. La propietat `permissions` seria un camp desconegut.
- Instal·la la mateixa versió de micaOS i del Taller quan utilitzis un format nou. Atura una gravació o una altra transferència abans d’instal·lar. La Mica conserva una reserva d’espai al sistema de fitxers i rebutja el canvi si no hi ha prou memòria.

## Abans de compartir un disseny

1. Valida el document i comprova tots els avisos. Prova les llengües, mitjanit, migdia, els canvis de dia, la bateria absent, els percentatges 0 i 100, i l’absència de temps meteorològic.
2. Prova el mode d’estalvi i la vista de repòs. Evita incloure informació sensible en una esfera que pugui quedar visible.
3. Recorre totes les pantalles. Comprova que els extrems de les zones no capturen altres botons. Si la peça inclou comptadors, comprova el zero, la saturació i la recuperació després de tancar.
4. Instal·la una versió de prova amb un identificador separat. Verifica la tornada a una esfera integrada i la retirada de l’app. Per validar l’autonomia, compara amb la mateixa brillantor, temps de pantalla, ràdios i càrrega de treball en una placa real.
5. Distribueix la font editable, la llicència que hagis triat, una captura i la versió mínima de micaOS que hagis provat. Conserva una còpia local. Si comparteixes aquest repositori, els exemples segueixen la llicència del projecte.
