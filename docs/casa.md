# Casa i les càmeres de Home Assistant

Amb **Casa** pots obrir el vídeo de l’entrada, veure la temperatura o apagar un llum des del canell. El rellotge parla per Wi-Fi amb el teu servidor de Home Assistant. Un cop configurat pots deixar el telèfon i l’ordinador apagats, sempre que Home Assistant continuï accessible.

**Per provar les teves càmeres abans de tenir la placa**, obre [Mica Web](mica-web.md) i ves a **Casa**. Connecta el teu servidor, tria la càmera i obre-la des de la Mica virtual. Desa el perfil i, quan tinguis el rellotge, tria expressament si vols copiar-hi també la connexió de Casa.

**[Prova la càmera de mostra](https://borborborja.github.io/micaOS/Prova-micaOS.html#camera)**. Toca **Mira → Usa el Wi-Fi** a la pantalla rodona. Toca el vídeo per ampliar-lo. Prem **Atura** i llisca a l’esquerra per provar les captures del pati. El simulador utilitza un jardí de píxels que s’anima en local. No cal introduir-hi cap dada personal.

![La càmera d’exemple al simulador](previews/camera-demo.png)

## Instal·la Casa i afegeix el giny

1. **Desa el Wi-Fi de 2,4 GHz** i l’hora del rellotge des d’[Ajustos → Wi-Fi, Mica Web, Pocket o el panell web](connexions.md). Comprova que el servidor sigui accessible des d’aquesta xarxa. Per HTTP, posa la xarxa autoritzada en primera posició abans de configurar Casa. El rellotge evita cercar el servidor HTTP a les altres xarxes.
2. A **Mica Pocket → Rellotge → Catàleg → Apps**, localitza **Casa** i prem **Instal·la**. Confirma la instal·lació a la Mica. També hi pots arribar des de **Panell web → Taller → Apps**. Si ja tens vuit apps, treu-ne una abans.
3. Al perfil d’un usuari de Home Assistant amb els permisos mínims, obre **Seguretat** i crea un [testimoni d’accés de llarga durada](https://contributors.home-assistant.io/core/internals/auth-api/) exclusiu per al rellotge. Per començar provant sensors i imatges pots fer servir un usuari de només lectura.
4. Prem **Configura** al costat de Casa. Introdueix l’adreça base, per exemple `https://casa.exemple.cat:8123`, i el testimoni complet. No hi afegeixis `/api`, cap ruta ni la paraula `Bearer`. Si fas servir una autoritat de certificació privada, hi pots enganxar **un certificat públic de la CA** en PEM de fins a 2.450 bytes. No hi escriguis mai la clau privada.
5. Als ajustos de cada entitat de Home Assistant, copia’n l’ID i assigna-li un nom curt al Taller. Pots afegir **entre una i sis entitats**. Amb **Puja** posa la més utilitzada en primer lloc. Si vols obrir directament la fitxa de la càmera, posa-la la primera.
6. Activa **Afegeix a l’inici** i prem **Desa al rellotge**. Comprova el servidor, el port, el tipus de connexió, els permisos i el codi que apareixen al canell. Confirma amb **Desa**. Si utilitzaves el panell, surt-ne per alliberar la ràdio.
7. Amb l’ordre de fàbrica, **llisca cap a l’esquerra** des de qualsevol esfera. Si has personalitzat l’inici, llisca fins a **Casa** i toca **Obre**. Mantén premut el giny un segon per [canviar-lo de lloc](gestos.md). Si l’has amagat, el pots recuperar a **Ajustos → Edita l’inici → Afegeix → Ginys → Casa** mentre hi hagi entitats configurades. A dins de Casa, les fletxes i el gest cap a l’esquerra recorren les entitats. Llisca a la dreta per tornar. **Treu de l’inici** amaga el giny i conserva l’app a **Apps**.

Pots [provar tota la instal·lació amb dades de mostra](https://borborborja.github.io/micaOS/Prova-micaOS.html#casa). A la Mica, afegir el giny a l’inici no activa la càmera ni engega el Wi-Fi.

![Del giny als controls, lectura de temperatura i desinstal·lació](previews/casa-pantalles.png)

## Tria què vols fer des del canell

| Exemple d’ID | Com funciona |
|---|---|
| `camera.entrada` | Prem **Mira** i aprova la sessió Wi-Fi. És una vista sense so. |
| `sensor.cuina` | Mostra l’última lectura amb la unitat de mesura disponible. |
| `binary_sensor.porta` | Mostra **Actiu** o **Inactiu** segons l’estat binari. |
| `light.menjador`, `switch.taula`, `fan.estudi`, `input_boolean.prova` | Pots activar **Permet encendre i apagar** per a cadascun. Cada canvi requereix confirmació al rellotge. |

Per consultar els estats prem **Connecta → Usa el Wi-Fi**. Casa demana els sensors i els dispositius seleccionats. Les càmeres queden tancades. Després de 16 segons sense ordres, s’allibera la ràdio. Pots veure l’antiguitat de l’última lectura i prémer **Actualitza**. Durant el Wi-Fi es pausa l’enllaç amb el telèfon i augmenta el consum. La Mica recupera la disponibilitat de Bluetooth en acabar si estava activat. Els avisos i les aturades d’alarma compartides necessiten que el telèfon torni a connectar-se.

Per canviar un llum comprova el nom i l’ID, i confirma **Encén** o **Apaga**. Casa torna a llegir l’estat abans d’actuar i verifica el resultat després. Si algú l’ha canviat, atura l’operació. Davant d’un resultat incert, actualitza l’estat abans de repetir res. Les automatitzacions del servidor poden reaccionar a un canvi d’estat. Utilitza entitats que coneguis i comença per un ajudant de prova.

## Vídeo al canell

La càmera ja ha de funcionar com a [entitat de càmera de Home Assistant](https://www.home-assistant.io/integrations/camera/). Escriu un ID com `camera.entrada`. El rellotge no accepta URL de vídeo externes ni necessita la contrasenya de la càmera.

- **Mira** obre una sessió de fins a **45 segons**, inclòs el temps de connexió. El compte enrere es veu sota la imatge. Toca el centre per alternar la vista completa amb un retall ampliat que omple l’esfera.
- **MJPEG** indica que es rep una seqüència de JPEG del servidor. Amb una [font MJPEG](https://www.home-assistant.io/integrations/mjpeg/) prova un flux secundari de 640 × 480 o 640 × 360 a 3–5 fotogrames per segon. El client limita la descodificació a uns vuit fotogrames per segon. La fluïdesa a la placa encara s’ha de mesurar. Home Assistant també pot generar aquesta seqüència repetint captures d’una càmera lenta.
- **Captures** indica que el rellotge demana una nova imatge JPEG tres segons després de rebre l’anterior. Si no hi ha MJPEG compatible, Casa intenta aquest mode. Pots triar directament **Només captures cada 3 s** al Taller. Una denegació de permisos, una redirecció o un certificat incorrecte tallen la connexió.
- **Atura**, surt de Casa, apaga la pantalla o bloqueja el rellotge per retirar la imatge. Una alarma activa també interromp el vídeo. La Mica no desa ni envia les imatges a Pocket, al pont ni a cap agent d’IA.

![Fitxa, vídeo, ampliació i captures al rellotge simulat](previews/camera-pantalles.png)

### Compatibilitat i incidències

La Mica descodifica JPEG de base de 8 bits i tres components. Límit per imatge de 224 KiB, 1.920 píxels per costat i 2.073.600 píxels en total. El rellotge redueix els fotogrames abans de mostrar-los i demana captures de 400 × 300 quan el servidor ho permet. No hi ha reproductor d’RTSP, H.264, H.265, HLS o WebRTC al rellotge. Si aquesta és la font original, Home Assistant ha de proporcionar MJPEG o captures JPEG. El servidor i la càmera poden tenir polítiques de gravació pròpies.

| Què veus | Què pots comprovar |
|---|---|
| Sense imatge o format JPEG | Obre l’entitat a Home Assistant, tria un flux de menys resolució i prova **Només captures**. Algunes càmeres només donen una miniatura estàtica. |
| Revisa el certificat | Revisa la data del rellotge, el nom exacte del servidor i la cadena de certificats. Utilitza un nom que la xarxa pugui resoldre. |
| Clau o permisos | Revisa si el testimoni continua actiu i si l’usuari pot veure aquesta entitat o executar l’ordre concreta. |
| Xarxa diferent | Torna a desar el perfil des de la xarxa prevista. Per HTTP el rellotge comprova el nom del Wi-Fi i la subxarxa. |
| Límit assolit | Redueix la resolució o la freqüència del vídeo. Revisa també les dimensions de la resposta de l’entitat. |

## Credencials i retirada

Prioritza **HTTPS**. Si el servidor només ofereix HTTP, el Taller demana confirmació expressa. Només s’accepta una IPv4 privada de la mateixa subxarxa i el nom de Wi-Fi desat. Això **no xifra** el testimoni, les imatges ni les ordres. Un nom de xarxa no acredita la identitat del servidor. Per introduir la clau, utilitza preferentment Pocket amb el vincle Bluetooth xifrat. El panell web temporal funciona per HTTP dins del punt d’accés del rellotge.

El testimoni conserva els permisos reals de l’usuari de Home Assistant. La selecció d’entitats limita les operacions de la interfície. El perfil ocupa com a màxim 4.096 bytes a la flaix. La clau no torna al formulari en editar. Només es pot conservar amb el mateix servidor, port i protocol.

Per retirar l’accés, revoca el testimoni a **Home Assistant → Perfil → Seguretat**. Surt de Casa al canell i prem **Desinstal·la** al Taller. La Mica elimina el perfil, la clau activa i el giny. La flaix i les còpies USB poden conservar dades anteriors. Consulta [Privacitat](privacitat.md) i [Validació de placa](release-checks.md).
