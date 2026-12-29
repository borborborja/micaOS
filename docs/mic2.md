# MIC2 · especificació del binari i del protocol

Aquesta guia complementa [MICA2](mica2.md). Va adreçada a qui vol escriure un compilador, un visor o un client de sincronització. Descriu el format que implementen el Taller, la Mica del navegador i el firmware de la RC10. El [compilador de referència](../sdk/mica.js) produeix el mateix programa a partir de la mateixa font. El lector del firmware comprova el programa complet abans d’autoritzar la instal·lació.

## Convencions

- `u8`, `u16` i `u32` són enters sense signe de 1, 2 i 4 bytes, en ordre *little-endian*. Tots els camps van seguits, sense alineació ni farciment implícit.
- `str` és un `u8` amb el nombre de bytes seguit d’aquests bytes en UTF-8. Cap terminador nul. S’apliquen les normes de caràcters i mida del [format font](mica2.md).
- Els índexs comencen a 0, llevat dels colors de les imatges. Els nombres d’aquesta especificació són decimals tret dels prefixats amb `0x` i de les mostres hexadecimals.
- Els valors d’enumeració, instruccions i etiquetes desconeguts són invàlids. El lector exigeix que l’última lectura coincideixi amb el final exacte del programa. Els programes tenen un màxim de 12.288 bytes.
- El CRC-32/ISO-HDLC del programa complet utilitza el polinomi reflectit `0xedb88320`, valor inicial `0xffffffff` i XOR final `0xffffffff`. Per a la cadena ASCII `123456789` dona `cbf43926`. Es transporta fora del programa.

## Capçalera i recursos

| Desplaçament | Tipus | Contingut |
|---|---|---|
| 0 | 4 bytes | ASCII `MIC2`, hexadecimal `4d 49 43 32` |
| 4 | `u8` | 0 esfera, 1 app |
| 5 | `u8` | 0 minuts, 1 segons |
| 6 | `u16` | Versió del document, d’1 a 65.535 |
| 8 | `u8` | Color del catàleg, de 0 a 4 |
| 9 | 8 bytes | Icona de dalt a baix, bit 7 a l’esquerra. Almenys un bit ha de ser 1. |
| 17 | `str` × 3 | Identificador, títol i subtítol, amb màxims respectius de 12, 22 i 30 bytes |

A continuació venen, en aquest ordre, els registres, les imatges i les pantalles.

1. Un `u8` amb el nombre de variables. Val 0 a les esferes i de 0 a 8 a les apps. Segueix un `u16` per valor inicial, en l’ordre de declaració de les claus de `vars`.
2. Un `u8` amb el nombre d’imatges, de 0 a 8. Cada imatge es codifica en l’ordre de declaració de `images`, com s’explica a continuació.
3. Un `u8` amb el nombre de pantalles i les pantalles concatenades en l’ordre de la font. A les esferes és 1 o 2, activa primer i repòs després. A les apps és d’1 a 8.

Cada imatge comença amb tres `u8` per a l’amplada, l’alçada i el nombre de colors. Dimensions d’1 a 128, colors d’1 a 15. Segueix un `u32` per color, amb el valor `0x00RRGGBB`, i les files de píxels de dalt a baix. Cada fila s’inicia en un byte nou. El píxel esquerre ocupa els quatre bits alts i el dret els quatre baixos. L’índex 0 és transparent, l’1 és el primer color i cap índex pot superar el nombre de colors. Si l’amplada és senar, l’últim mig byte de cada fila ha de ser 0. Mida de la imatge en bytes igual a `3 + 4 * colors + ceil(amplada / 2) * alçada`.

## Pantalla i capes

Cada pantalla té aquesta seqüència.

| Tipus | Contingut |
|---|---|
| `u16` | Segons abans del canvi automàtic, d’1 a 3.600. Val 0 quan no hi ha canvi i en totes les esferes. |
| `u8` | Índex de la pantalla de destí. Ha d’existir. Amb temps 0 ha de ser 0. |
| `u8` | Nombre de capes, d’1 a 48, fins a 10 en repòs |
| Variable | Capes concatenades, de darrere cap endavant |
| `u8` | Nombre de zones de toc, de 0 a 12, obligatòriament 0 en repòs |
| Variable | Zones concatenades en ordre de prioritat |

Una capa comença amb un `u8` de tipus i un `u32` de color, seguit de quatre expressions en ordre `when`, `x`, `y`, `opacity`. El color és `0x00RRGGBB` o `0x01000000` per a l’accent. Les imatges també inclouen el camp de color encara que utilitzin la seva pròpia paleta. Les expressions següents i els camps finals depenen del tipus. Els camps amb valor inicial es codifiquen sempre.

| Codi | Tipus | Expressions en ordre | Camps finals |
|---|---|---|---|
| 0 | `rect` | `w h radius` | Cap |
| 1 | `circle` | `r` | Cap |
| 2 | `arc` | `r stroke start sweep` | Cap |
| 3 | `line` | `x2 y2 stroke` | Cap |
| 4 | `hand` | `length angle stroke tail` | Cap |
| 5 | `ticks` | `r length stroke start sweep` | `u8` amb el recompte |
| 6 | `bar` | `w h value max radius` | Cap |
| 7 | `text` | `size width` | `u8` de font, `u8` d’alineació i plantilla |
| 8 | `image` | `scale` | `u8` amb índex d’imatge existent |
| 9 | `weather` | `scale` | Cap |
| 10 | `pet` | `scale` | Cap |

Només els tipus 2, 3, 4, 5 i 7 són vàlids en repòs. `ticks` admet d’1 a 60 marques, amb un màxim de 120 per pantalla. En repòs el límit és de 12 per pantalla.

## Expressions de pila

Una expressió és un `u8` de longitud en bytes seguit del programa en notació polonesa inversa. La longitud exclou el prefix. Cada instrucció consumeix un `u8` de codi i els operands immediats de la taula. Els literals, entrades i registres apilen un valor. Cada operació consumeix els operands corresponents i apila un resultat. Per exemple, `a b c choose` equival a `choose(a,b,c)`. El compilador emet com a màxim 40 instruccions i la pila admet 12 valors. Ni desbordament, ni lectura amb la pila buida, ni bytes sobrants. Ha de quedar exactament un valor.

| Codi | Operand immediat | Valor |
|---|---|---|
| 0 | `u8` | Enter de 0 a 255 |
| 1 | `u16` | Enter de 0 a 65.535 |
| 2 | `u32` | De 0 a 1.000.000.000 mil·lèsimes. Divideix per 1.000. |
| 16–39 | Cap | Entrada amb índex `codi - 16` a la llista següent |
| 48–55 | Cap | Registre amb índex `codi - 48`, que ha d’estar declarat |
| 64–76 | Cap | Operacions binàries, en ordre `+ - * / % < <= > >= == != &&` i l’OR lògic |
| 77–84 | Cap | Operacions unàries en ordre negació de signe, negació lògica, `abs floor ceil round sin cos` |
| 85–86 | Cap | Operacions binàries `min max` |
| 87–88 | Cap | Operacions ternàries `clamp choose` |

L’ordre de les entrades és fix.

```text
16 hour      17 hour24     18 minute      19 second
20 day       21 month      22 year        23 weekday
24 battery   25 charging   26 usb         27 valid
28 economy   29 live       30 ambient     31 dnd
32 alarm     33 weather    34 temperature 35 condition
36 language  37 elapsed    38 left        39 linked
```

El lector valida els usos de `second`, `elapsed` i `left` també en branques que quedarien ocultes. La font defineix la saturació i els casos de divisió per zero. La implementació de referència emet el literal més curt possible. Per exemple, `minute * 6` dona `04 12 00 06 42` en hexadecimal. El primer byte indica els quatre bytes següents. Un signe negatiu es representa com a operació unària.

## Text i interpolacions

La font és un índex de 0 a 5 per a `sans bold digits pixel dots segment`. L’alineació és de 0 a 2 per a `left center right`. Una plantilla comença amb un `u8` de recompte, d’1 a 16, seguit dels fragments concatenats. Cada fragment comença amb un `u8`.

| Etiqueta | Contingut | Reserva màxima |
|---|---|---|
| 0 | `str` amb text literal no buit | Longitud UTF-8 |
| 1–5 | Sense operand, en ordre `time date dayName monthName meridiem` | 5, 24, 5, 5 i 2 bytes |
| 6–10 | Una expressió, en ordre `int 02 03 04 clock` | 8 bytes |
| 11–12 | Una expressió, en ordre `fixed1 fixed2` | 12 bytes |

La suma de les reserves no pot passar de 80 bytes. A partir de la font d’índex 2, els literals només poden incloure xifres, guionet, punt, dos punts i espai. En aquest cas l’única paraula especial vàlida és l’etiqueta 1.

## Tocs i accions

Una zona té quatre `u16` en ordre `x y w h`, una expressió `when`, un `u8` amb el nombre d’accions i les accions. Els centres estan entre 0 i 466 i les dimensions entre 16 i 466. El toc coincideix quan `2 * abs(px - x) <= w` i `2 * abs(py - y) <= h` i la condició és certa. L’ordre és significatiu.

| Codi `u8` | Àmbit | Operands immediats i resultat |
|---|---|---|
| 0 | App | `u8` índex de registre i expressió per a `set` |
| 1 | App | `u8` índex de registre i `u16` nombre de cares, d’1 a 65.535, per a `roll` |
| 2 | App | `u8` índex de pantalla per a `goto` |
| 3 | App | Sense operands, `exit` |
| 4–9 | Esfera | Sense operands, en ordre `assistant today alarms weather home menu` |
| 10 | Esfera | `str` amb l’identificador d’app, sense `app.` |

Una esfera exigeix una única acció per zona. En una app el recompte és d’1 a 12 i una instrucció de codi 2 o 3 ha de ser l’última. Els registres d’un toc es modifiquen en ordre. `roll` utilitza un estat de 32 bits de sessió. Si és zero parteix de `0x9e3779b9`. Aplica successivament XOR amb el mateix estat desplaçat 13 bits a l’esquerra, 17 a la dreta i 5 a l’esquerra, sempre amb truncament a 32 bits. El resultat és `1 + estat % cares`.

## Vectors de conformitat

Aquestes fonts i els resultats hexadecimals permeten verificar un compilador independent. Els salts de línia dels blocs de resultats no formen part del binari.

**Esfera de 59 bytes amb CRC `36b96a3b`**

```json
{"format":"MICA2","kind":"face","id":"a","title":"A","version":1,"subtitle":"B","layers":[{"type":"text","text":"{time}"}]}
```

```hex
4d49433200000100003c42899181423c000161014101420000010000000107ffffff00
0200010200e90200e9020064020018030190010001010100
```

**App de 82 bytes amb CRC `47e8ad37`**

```json
{"format":"MICA2","kind":"app","id":"b","version":1,"title":"B","subtitle":"C","vars":{"v":1},"screens":[{"id":"s","layers":[{"type":"text","text":"{v}"}],"taps":[{"x":233,"y":233,"w":80,"h":80,"do":[{"set":"v","value":"v+1"}]}]}]}
```

```hex
4d49433201000100007e425a5a42427e0001620142014301010000010000000107ffffff00
0200010200e90200e90200640200180301900100010106013001e900e90050005000020001
0100000430000140
```

## Protocol del Taller

Les ordres circulen dins del transport de micaOS. Utilitza una sessió autoritzada del panell o l’enllaç del telèfon. Mica Web comprova la imatge del dispositiu abans del traspàs físic. Cada operació necessita un identificador de transacció aleatori no nul de 32 bits, expressat en vuit xifres hexadecimals. A les plantilles següents, `N` representa aquestes vuit xifres. Les respostes comencen per `@N` i han de correspondre al mateix enllaç i transacció. Les peticions no duen un terminador nul.

| Petició | Significat |
|---|---|
| `@?N` | Inventari. Una línia H, de zero a vuit A, de zero a quatre F, opcionalment una P i el final `@N=`. |
| `@KN` | Llegeix les dreceres i l’esfera seleccionada. Una línia K i el final `@N=`. |
| `@KN2` | A partir de la RC8, llegeix també la distribució dels gestos. Manté la resposta original si omets el sufix. |
| `@KN3` | A partir de la RC9, retorna els camps de K2 i l’ordre personalitzat de l’inici. |
| `@KN4` | A partir de la RC10, obté l’ordre, l’esfera activa, la disponibilitat de Casa i les identitats dels quatre espais d’esfera. |
| `@+NTLLLLCCCCCCCC` | Comença un fitxer. T és el tipus, LLLL la mida hexadecimal de quatre xifres i CCCCCCCC el CRC hexadecimal de vuit. |
| `@:NOOOO` + bytes | Afegeix d’1 a 158 bytes en ordre. OOOO és el desplaçament hexadecimal de quatre xifres. El primer és `0000`. |
| `@=N` | Tanca la càrrega quan s’hagin enviat exactament tots els bytes. |
| `@SNsCCCCCCCC` | Activa l’esfera de l’espai hexadecimal `s` amb el CRC esperat. |
| `@-NsCCCCCCCC` | Retira l’element de l’espai hexadecimal `s` amb el CRC esperat. |
| `@XN` | Demana cancel·lar una operació pendent de la mateixa sessió. No desfà una escriptura ja completada. |

Els camps numèrics de l’inventari són decimals, excepte els CRC. Les ordres `S` i `-` utilitzen una sola xifra hexadecimal per a l’espai. Les apps són 0–7, la mascota 8, el menú 9 i les esferes instal·lades 10–13, que s’escriuen `a`–`d`. El menú es gestiona amb l’ordre de màscara del sistema. Les esferes integrades no ocupen aquests espais.

```text
@NH|ocultes|lliure|heap|minHeap|psram|nombreApps|mascota|simulat|disponible|malmeses
@NA|espai|id|versió|bytes|crc|títol|tint
@NA|espai|id|versió|bytes|crc|títol|tint|2
@NF|espai|id|versió|bytes|crc|títol|tint|activa
@NP|bytes|crc|fotogrames|nom
@N=
```

Una A amb el sufix `|2` és una app MIC2. Una A sense aquest sufix correspon al catàleg anterior. Les F no sumen a `nombreApps`. Les línies porten com a màxim 143 bytes abans de la separació del transport. `ocultes` i `malmeses` són màscares de bits. `activa` és 0 o 1. Pot no haver-hi cap F activa si s’està utilitzant una esfera integrada. No acceptis identificadors duplicats del mateix tipus, espais repetits, incoherències de recompte ni dues esferes actives.

Tipus de fitxer del Taller relacionats amb aquesta especificació.

- `F` transporta un MIC2 d’esfera. Un cop confirmat i instal·lat, s’activa.
- `A` transporta un MIC2 d’app o un paquet MICA1 compatible. La mena de la capçalera ha de concordar amb la petició.
- `B` transporta fins a 4.096 bytes de JSON de preferències per l’enllaç autenticat de telèfon. L’aplicació de canvis requereix revisió al dispositiu. Els transports per USB i pel panell tenen els seus propis canals de configuració.
- `L` aplica conjuntament l’ordre de l’inici i l’esfera activa per Bluetooth, USB o el panell. Requereix una lectura K4 prèvia i confirmació local.
- `P` i `H` es reserven als formats de mascota i Casa. Un MIC2 enviat per aquests canals no obté privilegis.

Al panell, `POST /studio` rep la capçalera de 23 bytes i el cos sencer en una única petició per a `+`. El servidor genera les trames de continuació i fi. Consulta `GET /studio` per a les respostes, separades per salts de línia. L’accés al panell continua subjecte al PIN, la sessió i l’origen permesos.

En rebre `@N?` mostra a l’usuari que ha de confirmar al rellotge. La finestra de revisió dura 45 segons i els primers 450 ms protegeixen contra tocs accidentals. La recepció caduca amb 15 segons d’inactivitat. El resultat `@N+` indica que s’ha aplicat l’operació. Una acceptació de transport per si sola no acredita la instal·lació. Torna a consultar l’inventari i comprova identificador, versió, CRC i activació. Si es perd l’enllaç abans de llegir el resultat, consulta de nou l’estat abans de repetir una escriptura.

Exemple de seqüència per a l’esfera de conformitat anterior. Cada línia enviada és una trama i l’anotació entre angles representa bytes crus.

```text
→ @+19a702bcF003b36b96a3b
→ @:19a702bc0000<els 59 bytes>
→ @=19a702bc
← @19a702bc?
  confirmació local de l’usuari
← @19a702bc+
→ @?29a702bd
  inventari amb una línia F i CRC 36b96a3b
← @29a702bd=
```

Errors habituals del dispositiu, amb prefix `@N!`.

| Codi | Recuperació |
|---|---|
| `format` o `crc` | Recompila la font, comprova el tipus, els bytes i el CRC. |
| `version` | Consulta l’inventari. Per substituir una peça, envia una versió estrictament superior. |
| `slots` o `faces` | El grup corresponent és ple. L’usuari tria què vol retirar. |
| `stale` | El CRC o l’espai ja no concorda. Torna a llegir l’inventari. |
| `active` o `busy` | Tanca l’app o l’operació que ocupa el recurs. |
| `space`, `ram` o `storage` | Comprova l’espai i l’estat de l’emmagatzematge. No esborris dades automàticament. |
| `declined` o `timeout` | Finalitza el procés. Una nova petició necessita una altra acció de l’usuari. |
| `profile` | Revisa les preferències abans de repetir la configuració. |

## Dreceres i migració de preferències

La resposta a `@KN` té els camps següents, amb els identificadors buits quan el codi és diferent de 16. Conserva els separadors fins i tot si el camp és buit.

```text
@NK|1|doble|idDoble|triple|idTriple|llarg|idLlarg|esfera
@N=
```

La petició `@KN2` afegeix un `2` literal després dels vuit dígits hexadecimals de `N`. A Pocket s’identifica la versió amb `@IN` una vegada per connexió. Mica Web ja n’ha comprovat la versió i l’empremta. Amb la RC7 envia `@KN` i omet `swipes`. Amb la RC8, un exemple de consulta i resposta és el següent.

```text
@K19a702bc2
@19a702bcK|2|16|llanterna|11||13||0|1
@19a702bc=
```

El camp final `swipes` és un enter. El valor `0` assigna avall a dreceres i amunt a Apps, `1` assigna avall a dreceres i amunt a Notificacions, i `2` assigna avall a Notificacions i amunt a Apps. El valor `3` i els valors negatius es rebutgen. Envia `{"swipes":1}` en una actualització parcial de preferències per conservar els altres camps. A Bluetooth s’apliquen les mateixes comprovacions de `B` i cal confirmar al rellotge. Després, torna a consultar `@KN2` i compara el resultat.

L’ID `llanterna` es resol primer a l’inventari d’apps instal·lades. Quan no hi figura, s’utilitza el programa MIC2 integrat a la RC8. No anuncia cap espai addicional ni concedeix permisos a apps de tercers.

Els [codis del botó](boto.md) són de 0 a 16. Per exemple, aquest fragment assigna El pot al doble clic, l’esfera següent al triple clic i l’ordre de veu a la pulsació llarga.

```json
{
  "shortcut": 16,
  "doubleApp": "pot",
  "triple": 12,
  "tripleApp": "",
  "hold": 4,
  "holdApp": ""
}
```

La resposta esperada amb la primera esfera personalitzada activa seria `@19a702bcK|1|16|pot|12||4||4`. L’identificador ha de tenir d’1 a 12 caràcters amb la sintaxi d’ID d’app i pot fer referència a una app pendent d’instal·lar. Per a Casa, aquí s’utilitza `casa`. En una actualització parcial omet els parells que s’han de preservar. Per al codi 16 envia sempre l’identificador. En canviar a un altre codi envia una cadena buida per esborrar-lo.

### Esferes i ordre de l’inici

`face` és l’índex de l’esfera activa. Els valors de 0 a 3 són les esferes inicials. Del 4 al 7 corresponen a esferes del Taller. La RC9 afegeix les integrades opcionals 8 i 9. La relació amb l’inventari és `face = espai - 6`. Per transferir una configuració, instal·la primer els paquets que calguin, torna a consultar `@?N`, resol les identitats al dispositiu de destí i aplica l’esfera al final. No copiïs el número d’espai de la Mica virtual a cegues. En acabar verifica `@KN`.

Des de la RC9 pots enviar `{"face":0,"pages":"0D1289"}` en una operació de preferències. Consulta `@KN3` quan acabis. Aquest exemple conserva les dreceres i els gestos de l’exemple K2.

```text
@K19a702bc3
@19a702bcK|3|16|llanterna|11||13||0|1|0D1289
@19a702bc=
```

`pages` és una cadena ASCII de fins a 18 caràcters únics. Omet el camp per conservar la distribució. La cadena buida indica el mode automàtic de les primeres quatre esferes més les instal·lades, amb la drecera de Casa si està fixada. En aquest cas la línia K3 acaba amb una barra vertical. La distribució explícita ha d’incloure almenys una esfera. Si envies també `face`, ha de formar part de `pages`. Si omets `face` i l’anterior queda fora de la llista, el rellotge tria la primera esfera de l’ordre nou.

| Codi | Pàgina |
|---|---|
| `0`, `1`, `2`, `3` | Mica, Halo, Agulles, Matriu |
| `4` a `7` | Esferes instal·lades als espais decimals 10 a 13 |
| `8`, `9` | Brisa, Anells |
| `D`, `W`, `A`, `L` | Avui, Temps, Notificacions, Notes de veu |
| `R`, `B`, `V`, `H` | Rellotges, Bateria, Assistent, Casa |

Resol **totes** les esferes de la cadena per identificador i CRC al destí, també les inactives. Si en falta una, instal·la-la abans o atura el traspàs. L’estat del giny Casa depèn de la fixació de la seva configuració local. Consulta `@DN` després de configurar-la. Si està fixada i no hi figura, s’insereix `H` en segon lloc. Si no està fixada es descarta `H`. La resposta K3 retorna l’ordre efectiu. Els permisos de xarxa es gestionen per separat.

En arrencar, el firmware llegeix `prefs4` de 152 bytes. Si falta o és invàlid, intenta migrar `prefs3` de 132 bytes, `prefs2` de 132 bytes i després `prefs` de 88 bytes. En migrar inicialitza l’ordre automàtic. La versió 3 conserva els gestos i la llanterna. La migració des de la versió 2 preserva les tres dreceres i els identificadors. La versió 1 conserva el doble clic de 0 a 3 i inicialitza el triple clic a menú i la pulsació llarga a No molestis. Les migracions des de les versions 1 i 2 inicialitzen els tres camps de gestos i llanterna amb `swipes=0`, to blanc i nivell 3. Es conserven els registres antics per si es torna al firmware anterior. Els perfils xifrats MWEB1 de deu espais poden incorporar-se a la disposició de catorze. La restauració comprova els registres en una instància temporal abans de substituir la sessió.

### Canvi d’ordre amb revisió, RC10

Primer llegeix l’inventari. Amb `@KN4` obtens una línia `@NK|4|face|pages|pin|ids|stamp` seguida del final `@N=`. És una consulta independent dels gestos i del botó.

- `pin` val `0` si Casa no té entitats disponibles, `1` si el giny està disponible però ocult i `2` si està fixat. No s’envien les entitats, el servidor ni el testimoni de Casa.
- `ids` conté quatre camps separats per comes, un per espai d’esfera del 10 al 13. Cada camp és el CRC32 del cos en vuit xifres hexadecimals minúscules o `-` si és buit. Compara’ls amb l’inventari.
- `stamp` és el CRC32 dels bytes ASCII entre `K` i el final d’`ids`, tots dos inclosos. Detecta canvis simultanis. L’autenticació continua a càrrec de l’enllaç i l’autorització al canell.
- Si `pages` és buit, construeix l’ordre inicial amb `0123` i les esferes instal·lades per ordre d’espai. Amb `pin=2` insereix `H` després de `0`. Una vegada personalitzat l’ordre, `pages` indica totes les pàgines visibles.

Envia el tipus `L` amb un cos ASCII `L1|stamp|face|pages` de 15 a 32 bytes sense terminador. La llista ha de ser explícita, vàlida i incloure l’esfera activa. Incloure `H` fixa el giny. Ometre’l l’amaga i conserva la configuració de Casa. No es canvien els botons, les dades de xarxa ni la resta de preferències.

Aquest intercanvi afegeix Brisa i Avui, posa Brisa al principi i l’activa. Cada consulta i cada escriptura tenen un identificador nou. Entre la confirmació i l’última consulta el Taller també actualitza l’inventari.

```text
→ @Kdeadbeef4
← @deadbeefK|4|0||0|-,-,-,-|d1e3b8eb
← @deadbeef=
→ @+19a702bcL001467fb688b
→ @:19a702bc0000L1|d1e3b8eb|8|80123D
→ @=19a702bc
← @19a702bc?
  comprova 67fb688b i confirma al canell
← @19a702bc+
→ @K29a702bd4
← @29a702bdK|4|8|80123D|0|-,-,-,-|26558e5c
← @29a702bd=
```

El firmware comprova `stamp` abans de proposar el canvi i de nou en acceptar-lo. `!stale` indica una distribució modificada o una pàgina indisponible. Conserva l’esborrany, actualitza l’inventari i K4 i mostra les diferències. Si ha canviat el contingut d’un espai utilitzat, cal tornar a triar l’esfera. Després de `+` verifica la llista completa, l’esfera activa, els quatre CRC i l’estat de Casa. Si s’interromp la connexió, torna a llegir abans de repetir una escriptura.

## Emmagatzematge intern

Les capçaleres MW pertanyen al sistema de fitxers i a les còpies de perfil. Els paquets enviats pel Taller comencen per `MIC2` o pel format anterior corresponent. No s’envien les capçaleres MW ni les variables guardades com a part d’una instal·lació nova.

| Desplaçament | MW1 · 24 bytes | MW2 · 36 bytes |
|---|---|---|
| 0–2 | ASCII `MW1` | ASCII `MW2` |
| 3 | Espai, `u8` | Espai d’app, `u8` |
| 4–5 | Mida del cos, `u16` | Mida del cos, `u16` |
| 6–11 | Registres 0–2, tres `u16` | Registres 0–2, tres `u16` |
| 12 | Índex de pàgina `u8` | Índex de pàgina `u8` |
| 13–15 | Reservat, escriptura a zero | Reservat, escriptura a zero |
| 16–19 | CRC del cos, `u32` | Inici dels registres 3–7, cinc `u16` fins al byte 25 |
| 20–23 | CRC dels bytes 0–19 | Continuació dels registres |
| 24–27 | Ja forma part del cos | Final dels registres i dos bytes reservats a zero |
| 28–31 | Cos | CRC del cos, `u32` |
| 32–35 | Cos | CRC dels bytes 0–31 |

MW2 s’utilitza per a les apps MIC2. Les esferes, les miniapps MICA1, el menú i la mascota mantenen MW1. El fitxer conté exactament una capçalera i el cos indicat. El muntatge comprova el tipus, la mida, l’espai, els CRC, la validesa del programa i els registres. Les apps amb pantalla temporal tornen a la pàgina 0 quan es restauren. L’escriptura de l’element es fa amb un fitxer temporal i canvi de nom. L’elecció de l’esfera activa és una preferència separada. Una sèrie de diversos canvis no és una transacció única. Si una operació falla, conserva l’inventari verificat del que s’ha completat.
