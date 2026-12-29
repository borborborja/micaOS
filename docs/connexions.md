# Com connecto la Mica?

[Gestiona la Mica per USB o Bluetooth](https://borborborja.github.io/micaOS/Mica-Web.html) · [Prova el Wi-Fi amb dades de mostra](https://borborborja.github.io/micaOS/Prova-micaOS.html#wifi)

La primera vegada, [instal·la micaOS per USB](guia.md). A partir d’aquí, tria com vols controlar el rellotge. Per donar-li internet, afegeix una Wi-Fi de 2,4 GHz. Pots fer les dues coses directament al canell.

| Si vols… | Obre… | Què hi pots fer |
|---|---|---|
| Gestionar-lo des de l’ordinador | **Installa-micaOS.html → Gestiona la Mica → Connecta** | Tria USB o Bluetooth. Envia un perfil, ajustos, apps, esferes, ginys i xarxes. Per editar el Taller directament al dispositiu, tria Bluetooth. |
| Configurar-lo amb qualsevol mòbil | **Apps → Panell web** a la Mica | Connecta’t a la xarxa temporal amb el QR i el PIN. El navegador parla amb el rellotge. Pots cercar Wi-Fi, configurar-lo, gestionar fitxers i actualitzar-lo. |
| [Actualitzar per Wi-Fi](actualitzacions.md) | **Ajustos → Sistema → Actualitzacions** | A partir de la RC14 pots cercar una versió signada i instal·lar-la directament. Des de la RC13 passa el `.mica` pel panell local. |
| Rebre cites i notificacions durant el dia | **Mica Pocket** al telèfon | Amb Bluetooth i els permisos que concedeixis, sincronitza calendaris, notificacions, alarmes compartides, hora i previsió. També hi ha veu i Taller. |
| [Copiar gravacions automàticament](copies-audio.md) | **Pocket Android → Notes → Còpies d’àudio** o **Panell web → Notes** | Escull el mòbil i/o WebDAV. La Mica puja a WebDAV per Wi-Fi sense necessitat de tenir el mòbil a prop. |
| Fer servir Wi-Fi sense el telèfon | **Ajustos → Wi-Fi** a la Mica | Cerca, desa i comprova les xarxes. La Mica les utilitza quan les necessita. |
| Provar els teus serveis al Mac | **Mica Web.app** | Prova el micròfon, OpenClaw, les càmeres i els calendaris remots. Desa el perfil i passa’l a la placa quan vulguis. |

![Les quatre opcions de Connecta a Mica Web i la guia del panell](previews/web-connecta.png)

## Quina xarxa dona internet?

**Si el punt d’accés el crea la Mica**, el telèfon s’hi connecta per obrir el panell local. És normal que avisi que aquesta xarxa no té internet. Acaba de configurar el rellotge i prem **Tanca la xarxa**.

**Si el punt d’accés el crea el mòbil**, la Mica s’hi connecta com ho faria al router de casa. Funciona sense Pocket i pot consumir dades i bateria. Si fas servir el mateix telèfon per al panell i per compartir internet, primer escriu el nom i la clau del punt d’accés a mà al panell. Desa, tanca la xarxa de la Mica i activa el punt d’accés del telèfon.

1. A [Android](https://support.google.com/android/answer/9059108), activa el punt d’accés Wi-Fi i tria **2,4 GHz** si pots escollir la banda. A l’[iPhone](https://support.apple.com/en-us/119837), permet que altres dispositius s’hi connectin. Si la Mica no el veu, activa **Maximitza la compatibilitat** quan estigui disponible i queda’t a la pantalla de compartir internet durant l’enllaç.
2. Desa la xarxa a la Mica. A casa pots deixar el router com a preferit i situar el mòbil en segon lloc.
3. Per comprovar-ho, tanca el panell, surt de l’abast del router o posa el mòbil primer i toca **Prova ara** al canell. Comprova també el servei que vulguis fer servir. Connectar-se a la Wi-Fi no garanteix que el router tingui sortida a internet.

**Es pot compartir internet per Bluetooth?** L’[ESP32-S3 admet Bluetooth Low Energy](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/bt-architecture/overview.html) i [Wi-Fi de 2,4 GHz](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/product-overview.html). El perfil clàssic PAN que utilitza la [compartició Bluetooth d’Android](https://android.googlesource.com/platform/packages/modules/Connectivity/+/refs/heads/main/Tethering/src/com/android/networkstack/tethering/Tethering.java) queda fora de les capacitats del xip. Pocket i Mica Web poden fer peticions concretes i passar el resultat per Bluetooth. Connectar el cable USB o emparellar el rellotge per si sol tampoc li dona internet.

## Pocket a la Wi-Fi de casa

Disponible des de [Mica Pocket 0.9.0-rc15.12](pocket.md) i el firmware **beta 12**. L’accés local ve desactivat. L’USB només ha de donar corrent al rellotge. Pots endollar-lo al carregador i utilitzar el mòbil sense cable.

1. Vincula la Mica a Pocket per **Bluetooth** i desbloqueja-la. A Android, obre **Rellotge → Wi-Fi amb USB**. També hi arribes tocant la icona de connexió de dalt.
2. Activa **Mantén la Wi-Fi activa**, tria el mínim de bateria i prem **Autoritza i activa**. La primera vegada, el rellotge i el mòbil intercanvien les credencials per Bluetooth. El mínim inicial és del **50 %**. El pots ajustar del 0 al 100 % en passos de cinc punts. Al canell és a **Ajustos → Connexions → Wi-Fi amb USB**.
3. Entra a **Xarxes de la Mica → Llegeix les xarxes** i autoritza la consulta al canell. A la xarxa protegida que vulguis, obre **Accés local**, tria **Casa** o **De confiança** i toca **Desa a la Mica**. Comprova el codi i accepta el canvi al rellotge.
4. Si ho prefereixes, posa l’etiqueta directament a **Ajustos → Wi-Fi → Xarxes conegudes**. Toca la xarxa i després **Només internet**. També pots canviar l’etiqueta des del punt d’accés de la Mica o amb el gestor de la mateixa versió de Mica Web.
5. Connecta el mòbil a la mateixa xarxa local. A **Ajustos → Connexions**, tria **Wi-Fi » Bluetooth** si vols passar a la Wi-Fi encara que tinguis el mòbil al costat. Amb **Bluetooth » Wi-Fi**, Pocket manté el Bluetooth mentre funcioni, pot passar a la Wi-Fi si el perd i torna al Bluetooth quan el detecta. Amb **Quan calgui**, la Wi-Fi té preferència mentre compleixis les condicions d’alimentació.

| Connexions | Bateria mínima | Permís per xarxa |
|---|---|---|
| ![Tria de prioritat amb el botó Wi-Fi amb USB](previews/connections-ca.png) | ![Wi-Fi amb USB activada a partir del 50 %](previews/dock-ca.png) | ![Selector de Casa, De confiança i Només internet](previews/wifi-trust-ca.png) |

**Casa** i **De confiança** donen el mateix permís. **Preferida** indica quina xarxa prova primer el rellotge. Les xarxes que ja tenies desades, les que recuperes d’un perfil i les que canvies de clau comencen amb **Només internet**. Les obertes sempre mantenen aquesta opció. La Mica només anuncia el servei de Pocket a les xarxes autoritzades. Pocket escolta els anuncis i verifica el rellotge abans de deixar el Bluetooth. No cal introduir cap adreça IP ni obrir ports al router.

**Exemple amb el 50 %.** Amb un 49 % el rellotge segueix la prioritat habitual. Endollat i amb un 50 % o més, manté la Wi-Fi activa encara que s’apagui la pantalla o s’aturi la càrrega al 100 %. Si el desendolles o baixa del mínim, es tanca l’accés local i es recupera la prioritat anterior. Si poses en pausa **Usa el Wi-Fi**, es respecta la pausa.

**Comprova la icona** al costat de **Connectada** o **Bloquejada**. Indica el canal que Pocket està utilitzant. Tens els mateixos controls i les mateixes confirmacions. Si vols mantenir-los amb el mòbil en segon pla, activa **Sempre connectada**. Canviar la pantalla, l’esfera o el volum amb el rellotge bloquejat requereix **Sempre actiu** al canell. Les operacions protegides continuen demanant el desbloqueig.

**Per retirar l’accés**, torna a **Només internet** a la xarxa corresponent. Si era la xarxa en ús, l’enllaç local es tancarà. Per retirar el permís del mòbil de totes les xarxes, utilitza **Wi-Fi amb USB → Retira l’accés local**. Es conserven les xarxes i la vinculació Bluetooth.

**Si es queda amb Bluetooth**, obre **Wi-Fi amb USB** i revisa el nivell, l’etiqueta de la xarxa activa i la prioritat. Les xarxes de convidats poden aïllar els dispositius. Deixa que acabi qualsevol transferència abans de canviar de canal. Si cal, recull el [diagnòstic](diagnostic.md) amb el rellotge connectat.

## Tria la prioritat al rellotge

Amb el firmware **USB beta 3** o posterior de [Mica Pocket](pocket.md), obre **Ajustos → Connexions**. A dalt veuràs l’enllaç actiu i, si escau, el nom de la xarxa. Els botons de baix obren Bluetooth i les xarxes desades. El rellotge conserva la tria quan l’apagues.

| Ordre | Com funciona |
|---|---|
| **Bluetooth » Wi-Fi** | Si té un mòbil vinculat, la Mica l’espera 12 segons després de perdre’l. Prova les xarxes conegudes si no torna. Quan es restableix l’enllaç Bluetooth autenticat, la Mica deixa la Wi-Fi en repòs. Si no hi ha cap mòbil vinculat, passa directament a la llista. |
| **Wi-Fi » Bluetooth** | La Mica prioritza una xarxa coneguda. Si no n’hi ha cap a l’abast, utilitza el mòbil vinculat. Pot conservar Bluetooth per a funcions del mòbil, com les notificacions. |
| **Quan calgui** | És la tria inicial. La Wi-Fi s’activa per a les operacions que la necessiten i s’apaga en acabar. Estalvia bateria. |

Amb **Wi-Fi amb USB** activat i el nivell assolit, el rellotge conserva la Wi-Fi encara que el Bluetooth tingui prioritat. Els dos ordres automàtics mantenen la connexió fins i tot amb la pantalla apagada i gasten més bateria. Si no hi ha cap xarxa disponible, la Mica espacia els intents fins a cinc minuts. Pots aturar-los amb **Ajustos → Wi-Fi → Usa el Wi-Fi** sense esborrar la llista. Si desconnectes el mòbil al rellotge, cal tornar a activar Bluetooth. Per rebre la connexió amb Pocket en segon pla, activa **Sempre connectada** al telèfon.

Quan Pocket està enllaçat per Bluetooth o per la Wi-Fi local, pot processar la petició. Per parlar per Wi-Fi sense el telèfon cal configurar [Mica Pont](pocket.md). Si només has configurat Pocket i hi ha Bluetooth, la veu continua al mòbil. Les notes es graven al rellotge i requereixen autorització per transferir-les al mòbil. Per a [còpies per Wi-Fi](copies-audio.md) cal WebDAV. Canviar de prioritat no inicia el micròfon, no autoritza còpies i no trasllada una conversa en curs entre serveis.

## Desa fins a cinc xarxes al canell

| Ajustos → Wi-Fi | Cerca xarxes | Xarxes conegudes |
|:---:|:---:|:---:|
| ![Estat de la connexió, mode automàtic i accés al panell](previews/wifi-status.png) | ![Xarxes de prova amb senyal i protecció](previews/wifi-scan.png) | ![Dues xarxes ordenades amb la preferida al davant](previews/wifi-list.png) |

1. Toca **Cerca xarxes**. Si tens el Bluetooth actiu, confirma que vols interrompre’l durant l’operació. Tria una xarxa o **Una altra xarxa** per escriure’n el nom exacte.
2. Escriu la contrasenya. El botó de baix a l’esquerra alterna minúscules, majúscules, números i símbols. Si el nom o la clau tenen caràcters que no hi surten, utilitza el panell, la web o Pocket. Les xarxes obertes demanen confirmació.
3. Quan deses una xarxa nova des del canell, passa al primer lloc. A **Xarxes conegudes**, toca’n una per accedir a **Fes-la preferida**, **Clau nova** i **Oblida**. Per canviar l’ordre complet, utilitza les fletxes del panell, la web o Pocket.
4. Si vols estalviar bateria o evitar dades mòbils, desactiva **Usa el Wi-Fi** (abans **Automàtica**). Les xarxes es conserven. Torna-la a activar quan vulguis recuperar les connexions directes.

Amb diverses xarxes, la Mica intenta primer les visibles compatibles en l’ordre desat. Si no n’hi ha cap que funcioni i queda temps, intenta les altres, incloses les ocultes. No s’associa a una xarxa oberta desconeguda. La Mica respecta la connexió en curs. Si es perd l’enllaç amb el punt d’accés, en mode automàtic torna a provar la llista.

## Configura-ho amb una pantalla gran

### Des de la web

Obre **Installa-micaOS.html** amb Chrome o Edge per a ordinador i prem **Ja tens micaOS? Gestiona la Mica**. Pots tornar-hi sempre. El botó obre Mica Web sense reescriure el firmware.

- **USB**. Connecta un cable de dades, deixa la Mica engegada i desbloquejada i allibera el port sèrie. Desactiva Bluetooth i tanca el panell. Obre **Connecta → USB → Gestiona les xarxes Wi-Fi per USB**.
- **Bluetooth**. Desconnecta Pocket si l’estàs utilitzant. Obre **Bluetooth → Mostra el PIN Bluetooth** al canell, autoritza la connexió al navegador i prem **Gestiona les xarxes Wi-Fi**. Si el navegador no pot establir l’enllaç, utilitza USB o el panell.
- **Pocket**. Enllaça la Mica i toca **Rellotge → Wi-Fi i punt d’accés → Xarxes de la Mica**. S’obre el mateix editor al Taller. Android [limita l’accés a les xarxes desades](https://developer.android.com/reference/android/net/wifi/WifiManager#getConfiguredNetworks()) i [protegeix les claus](https://developer.android.com/reference/android/net/wifi/WifiConfiguration#preSharedKey). Escriu la clau quan afegeixis cada xarxa.

Prem **Llegeix les xarxes** i autoritza la consulta a la Mica. Pots ordenar, afegir, canviar claus, oblidar o posar en pausa la connexió automàtica. Prem **Desa a la Mica** i confirma al rellotge. Les contrasenyes desades no surten del dispositiu. Si algú ha canviat la llista mentrestant, torna a llegir-la. En desconnectar, l’editor es buida.

![Editor Wi-Fi al Taller amb tres xarxes de laboratori i les fletxes de prioritat](previews/web-wireless-ble.png)

### Des del punt d’accés de la Mica

1. Obre **Apps → Panell web**. Escaneja el primer QR amb el mòbil i mantén la connexió. Toca el QR del rellotge i escaneja el segon, o obre `http://192.168.4.1/`. Introdueix el PIN temporal de sis xifres.
2. A **Ajustos → Wi-Fi i internet** marca **Afegeix una xarxa o canvia’n la clau**. Fes servir **Cerca xarxes** o escriu-ne el nom. Prem **Afegeix a la llista** i ajusta l’ordre.
3. Prem **Desa els ajustos** i **Tanca la xarxa**. Només s’hi pot connectar un client. La sessió es tanca després de cinc minuts sense activitat.

El panell inclou idioma, nom, aspecte, gestos, botó, pantalla, volum, estalvi, llanterna, fus, alarma i so, Wi-Fi, temps i veu. Al **Taller** hi ha l’inici, les apps, les esferes, les mascotes, el menú i Casa. A **Sistema** trobaràs el diagnòstic, informació d’accés i l’actualització. Les notes tenen la seva pestanya. Per privacitat, el PIN de bloqueig es defineix al canell i els permisos de notificacions, calendaris i alarmes del mòbil es concedeixen al telèfon.

### De la prova al rellotge

A **Ajustos → Wi-Fi del rellotge** pots preparar una llista dins del perfil de Mica Web. Aplica els canvis. A **Connecta**, marca expressament les xarxes si les vols copiar. Les xarxes del perfil passen al davant, les altres es conserven i la connexió automàtica s’activa. Si superes les cinc xarxes en total, primer n’has de retirar alguna. Per oblidar una xarxa física utilitza l’editor del dispositiu. Treure-la només del perfil no l’esborra de la Mica.

El gestor de l’instal·lador treballa localment. Per conservar el perfil, descarrega’n una còpia xifrada `.micaweb` abans de tancar. La prova sense connexió simula les xarxes i el telèfon. Utilitza-hi claus fictícies. Per comprovar la veu i les càmeres amb els teus serveis o refrescar subscripcions remotes, obre [Mica Web amb el pont local](mica-web.md) o consulta les opcions de [Pocket](pocket.md).

## Quan alguna cosa falla

- **No trobo la xarxa**. Comprova la banda de 2,4 GHz. Utilitza una xarxa personal amb clau de 8 a 63 bytes o una clau de 64 dígits hexadecimals. El nom pot ocupar fins a 32 bytes. Els portals d’hotel que demanen obrir una pàgina i les xarxes d’empresa amb autenticació individual no estan integrats.
- **El rellotge indica Bluetooth**. Consulta l’ordre actiu a **Ajustos → Connexions**. Les accions que necessiten Wi-Fi poden demanar permís per interrompre’l. Mentre el Bluetooth estigui aturat, les notificacions i els canvis del telèfon hauran d’esperar.
- **Internet funciona però Casa o la veu fallen**. Una adreça privada de casa pot ser inaccessible des del punt d’accés del mòbil. El pont d’OpenClaw ha d’estar en marxa i ser accessible. Casa per HTTP queda limitada a la xarxa autoritzada com a primera i a la subxarxa local. Fes servir HTTPS sempre que puguis. [Guia de Casa](casa.md) · [Guia de veu](openclaw.md).
- **Vinc d’una versió anterior**. La Mica recupera l’única xarxa que ja hi havia. Després de modificar la llista, el format nou necessita la RC12 o posterior. Conserva una còpia privada de la flaix abans d’actualitzar. [Privacitat i còpies](privacitat.md).
