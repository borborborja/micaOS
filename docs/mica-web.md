# Mica Web

Amb **micaOS 1.0.0** pots gestionar el rellotge des de [Mica Web](https://borborborja.github.io/micaOS/Mica-Web.html) sense instal·lar Pocket. La web actual funciona amb el firmware de la 1.0.0. Per a la primera instal·lació en una placa nova, obre l’[instal·lador USB](https://borborborja.github.io/micaOS/install.html).

## Comença pel rellotge

Desbloqueja la Mica i tria una connexió. Mica Web demana permís al navegador quan prems el botó de connexió. La capçalera indica si treballes amb el rellotge virtual o amb la Mica per USB o Bluetooth.

- **[USB](https://borborborja.github.io/micaOS/Mica-Web.html#usb)**. Tanca l’instal·lador i el panell Wi-Fi, atura la gravadora i desactiva el Bluetooth del rellotge. Connecta un cable de dades. Obre Mica Web amb Chrome o Edge per a ordinador i tria el port de la Mica. Pots passar dels ajustos al catàleg i a les còpies amb el mateix port obert. Si es desconnecta el cable, torna a triar el port i revisa els canvis pendents.
- **[Bluetooth](https://borborborja.github.io/micaOS/Mica-Web.html#bluetooth)**. Desconnecta Pocket si ja està connectat al rellotge. Obre Bluetooth a la Mica i tria-la al navegador. Si et demana un PIN, comprova el que apareix al canell.
- **[Punt d’accés](https://borborborja.github.io/micaOS/Mica-Web.html#wifi-panel)**. Obre **Apps → Panell web** a la Mica. Escaneja el primer QR per entrar a la seva xarxa. Mantén la connexió encara que el mòbil indiqui que no té internet. Toca el QR del rellotge i escaneja el segon o obre [el panell local](http://192.168.4.1/). Introdueix el PIN temporal. Tanca el panell quan acabis per tornar a Bluetooth o al Wi-Fi habitual.

Amb USB o Bluetooth, l’opció **Mantén la connexió** evita la desconnexió després de deu minuts d’inactivitat mentre la pestanya continua oberta. Es desmarca quan desconnectes. El sistema pot suspendre la pestanya en segon pla. Per mantenir l’enllaç al mòbil utilitza **Sempre connectada** a Pocket.

El PIN del panell és temporal. El codi de bloqueig i el PIN de Bluetooth són diferents. Si falles cinc vegades, la Mica tanca la xarxa. Toca **Obre**, connecta’t a la xarxa que mostra el primer QR i toca’l per veure el PIN nou. Per tornar a vincular el mòbil amb Pocket, tria **Bluetooth**.

![La Mica ofereix un PIN nou o el retorn a Bluetooth després de cinc intents](previews/web-pin-limit.png)

| Pestanya | Què hi trobaràs |
|---|---|
| **Rellotge** | Connexió, notificacions, catàleg, taller, actualització, còpies i diagnòstic. |
| **Agenda** | Pots enviar cites per Bluetooth. Al punt d’accés pots carregar un calendari ICS, revisar fins a 96 cites dels pròxims 76 dies i triar si inclous els llocs abans de reemplaçar l’agenda. |
| **Xat** | Ajustos de l’assistent i opcions de connexió. Per conversar des del rellotge, tanca el punt d’accés. Per vincular el node amb el codi temporal, obre [Pocket](openclaw-node.md). |
| **Notes** | Escolta les gravacions i les marques per Bluetooth, USB o des del panell. Per USB, la Mica demana permís de còpia per llegir els fitxers. La web en mostra només les gravacions a la pestanya. |
| **Ajustos** | Pantalla, activació amb el canell, repòs, bloqueig, aparença, prioritat de connexions, xarxes conegudes, inici, ginys, apps, alarma, temps i botons. |

El **[Catàleg](https://borborborja.github.io/micaOS/Mica-Web.html#catalogue)** reuneix esferes, mascotes i apps. Permet instal·lar fitxers locals i desinstal·lar el contingut del rellotge. El catàleg integrat funciona sense internet. Mica Web permet afegir repositoris HTTPS durant la sessió si el servidor autoritza el navegador. Per desar una adreça al rellotge, envia-la per Bluetooth. Des del punt d’accés pots desar una font perquè el rellotge la consulti quan torni a tenir internet. A **Taller → Mascotes**, tria un dels tres perfils per canviar la seva mascota. En importar un full de [ChatGPT Pets](taller.md#importa-una-mascota-de-chatgpt-pets) compara els estils **Píxel** i **Suau** sota la imatge.

## Dades i sistema

- **Xarxes de la Mica** permet marcar una xarxa amb clau com a **Casa** o **De confiança**. La prioritat es configura per separat amb les fletxes. L’autorització inicial del mòbil es fa per Bluetooth des de [Pocket](connexions.md#pocket-a-la-wi-fi-de-casa).

- **[Còpies i restauració](https://borborborja.github.io/micaOS/Mica-Web.html#backup)** permet desar els ajustos compatibles en JSON o incloure els fitxers del rellotge en un ZIP. Per restaurar, obre l’arxiu, marca només els camps i fitxers que vulguis i revisa’ls abans de confirmar. Per als fitxers cal autorització al canell. El ZIP web pot contenir àudios personals i es desa sense xifrar. Per a les dades privades i els fitxers del mòbil utilitza les [còpies protegides de Pocket](pocket-copies-ota.md).
- **Diagnòstic** permet desar l’estat del dispositiu per USB. Per incloure els esdeveniments, tria Bluetooth o el panell Wi-Fi. Activa el registre al rellotge abans de reproduir una incidència. Per incloure els registres del telèfon, genera [l’informe conjunt a Pocket](diagnostic.md).
- A **[Actualització i formatatge](https://borborborja.github.io/micaOS/Mica-Web.html#update)**, prem **Cerca l’actualització oficial** per baixar el paquet i verificar-ne la signatura. Per instal·lar-lo, tria USB o Bluetooth i confirma al rellotge. El [fitxer descarregable de la 1.0.0](https://github.com/borborborja/micaOS/releases/download/micaOS-v1.0.0/Mica-Web-1.0.0.html) conserva el gestor original amb el paquet inclòs i pot tornar a demanar el port per a cada operació. Amb les betes de la 8 a la 20 al canell, selecciona **Tria micaOS 1.0.0 inclòs** i comprova l’enviament per Bluetooth o USB. El panell de la 1.0.0 admet els paquets oficials signats amb extensió `.mica`. Compara el codi i confirma a la Mica. Si encara tens una beta anterior a la 8, fes servir [Pocket per USB](pocket.md#actualitza-amb-un-cable-des-dandroid). El formatatge és independent de l’actualització i requereix confirmació al rellotge.

El PIN i el patró de desbloqueig es configuren al canell. L’accés a les notificacions d’Android i la tria de les aplicacions es gestionen al [telèfon](notificacions.md).

## Mica Web al Mac

**Obre Mica Web.app al Mac.** S’obrirà una pestanya de Chrome amb una Mica que pots tocar, configurar i connectar als teus serveis. Pots començar sense tenir la placa. Quan t’arribi, instal·la-hi micaOS per USB i copia-hi la configuració per Bluetooth o pel mateix cable.

![Mica Web al Mac, amb l’esfera interactiva i els accessos a Veu, Casa, Taller i Ajustos](previews/mica-web.png)

## Quin accés trio si faig servir la versió estable?

Els enllaços següents obren les eines de la versió estable. La descàrrega de la 1.0.0 també inclou el firmware per actualitzar sense internet.

- **Ja tinc el rellotge i vull configurar-lo**. [Obre Mica Web](https://borborborja.github.io/micaOS/Mica-Web.html) amb Chrome o Edge. La web es pot utilitzar amb el fitxer descarregat. Permet enviar configuració, apps i perfils per USB o Bluetooth. A **Connecta** també tens els passos per al panell i per a Pocket. Desa una còpia xifrada si vols recuperar els canvis un altre dia.
- **Vull provar la veu, els calendaris remots o les càmeres**. Obre Mica Web amb el servei local que s’explica a continuació. Disposaràs del mateix gestor i de les connexions als teus serveis.
- **Només vull provar la interfície**. [Prova la Mica amb exemples](https://borborborja.github.io/micaOS/Prova-micaOS.html). La llista de Wi-Fi del simulador és fictícia. Pots exportar-ne el disseny i portar-lo al gestor.

## Abans de començar

- En un Mac amb Apple Silicon i macOS 14 o posterior, descomprimeix el paquet i obre `Mica Web.app`. La compilació local té signatura ad hoc i està pendent de notarització. Fes servir només una còpia de procedència verificada.
- A la barra de menús del Mac, **Mica → Obre Mica Web** recupera la pàgina si l’has tancada. **Atura el pont i surt** tanca el servei local. Desa primer els canvis. Si tens el paquet complet, deixa l’app al costat de la carpeta `Pont` per aprofitar el model de dictat inclòs.
- El paquet complet i el lleuger també tenen `Obre-Mica-Web.command` per al Mac o Bash a Linux, i `Obre-Mica-Web.cmd` per a Windows. Fora del Mac amb xip Apple, cal Python amb `venv` i connexió per preparar les dependències la primera vegada. Deixa oberta la finestra del terminal.
- El servei escolta a `127.0.0.1` en un port temporal. La primera adreça porta una clau de sessió que la pàgina retira en obrir-se. No la comparteixis. Si caduca, torna a obrir la pàgina des de l’app. Obre **Mica Web** des de l’ordinador on vols utilitzar el micròfon, el Bluetooth o l’USB.
- [Mica Web sense connexió](https://borborborja.github.io/micaOS/Prova-micaOS.html) s’obre des de `Prova-micaOS.html`. És la mateixa interfície amb exemples locals per a la veu, els sensors, Casa i Pocket. Pots fer-hi dissenys abans d’instal·lar res al Mac. Per parlar amb el teu agent, gravar amb el micròfon o connectar la placa, obre **Mica Web.app**. `Pont/Mica-Web.html` és un recurs intern de l’app.

## Un rellotge, cinc pestanyes

- **Inici** mostra la cita en curs o la propera, les notes, les dreceres i les notificacions.
- **Veu** connecta OpenClaw i et permet obrir un àudio que ja tinguis.
- **Casa** reuneix Home Assistant, els ginys i les càmeres.
- **Taller** és on crees apps, esferes i mascotes. Indica si estàs treballant amb el rellotge virtual o el físic.
- **Ajustos** inclou el Wi-Fi de la placa, l’idioma, el so, els gestos i el botó BOOT.

A la capçalera tens **Connecta** per triar Bluetooth, USB, Panell Wi-Fi o Pocket i el botó del perfil per desar la feina. A `Prova-micaOS.html`, **Connecta** et permet simular el mòbil, les xarxes i el panell de la Mica.

Arrossega el dit o el ratolí de costat per canviar d’esfera. També pots utilitzar les fletxes amb la pantalla seleccionada. A sota hi ha els botons per anar a l’esfera o les apps, parlar i tornar enrere. Per desbloquejar, mantén premut **PWR**. A l’app del Mac, **Reinicia** torna a engegar el rellotge virtual i conserva la configuració aplicada, les notes i l’agenda de la pestanya. A la prova sense connexió, reiniciar descarta els canvis.

A **Ajustos**, tria el nom, el personatge, l’esfera, la zona horària, el so i l’alarma diària. Prem **Aplica al rellotge virtual**. A **Taller → Virtual** pots [instal·lar i retirar apps o crear una mascota](taller.md). Revisa el codi i accepta el canvi a l’esfera. La col·lecció de dissenys es conserva amb el perfil.

El navegador executa les pantalles, els gestos i les miniapps de micaOS compilats a WebAssembly. El Mac aporta la xarxa, el micròfon, el so i l’hora. La bateria, els sensors, la pantalla física, les ràdios i els botons són simulats. La recepció de notificacions del mòbil i el punt d’accés real requereixen la placa. Deixa la pestanya visible per provar els avisos. Per despertar-te, utilitza una alarma ja verificada.

## Ordena les pàgines de l’inici

A **Inici → Ordena l’inici** o **Taller → Inici**, obre **Afegeix** i arrossega esferes i ginys a la llista. Mou-los pels sis punts o deixa’ls anar a **Treu de l’inici**. Toca l’esfera que vols activar i prem **Sincronitza**. [Prova l’arrossegament](https://borborborja.github.io/micaOS/Prova-micaOS.html#ordena) o [practica els gestos del rellotge](https://borborborja.github.io/micaOS/Prova-micaOS.html#inici).

![El giny Avui abans d’Halo, durant un arrossegament](previews/ordena-inici.png)

Amb el Bluetooth connectat, **Ordena l’inici** obre el rellotge físic. Comprova que **Rellotge físic** estigui seleccionat, compara el codi i confirma al canell. El Taller torna a llegir la distribució abans de donar el canvi per bo. Si hi ha canvis al rellotge i a l’editor, [tria quins vols conservar](gestos.md). El perfil virtual queda separat. Per editar-lo tria **Virtual** al Taller.

Si es talla el Bluetooth mentre edites, mantén oberta la pestanya. **Ordena l’inici** et porta a la connexió perquè puguis recuperar l’esborrany. Torna a connectar la mateixa Mica i entra a **Ordena l’inici** per revisar el resultat. Pots cancel·lar una connexió amb una Mica diferent per conservar el que havies preparat. **Descarta l’esborrany** elimina els canvis pendents del navegador.

Si encara prepares el rellotge virtual, sincronitza l’inici virtual i desa el perfil. Per copiar-lo al físic, inclou els ajustos al traspàs. Si hi ha esferes del Taller a l’inici, inclou-les també o comprova que ja hi siguin instal·lades. La còpia adapta les posicions a les del rellotge de destí. Si deixes Casa fora de la transferència, es respecta la decisió de mostrar-la o amagar-la del rellotge.

## Crea una esfera o una app

Llisca avall sobre l’esfera o toca **Inici → Dreceres** per obrir la llanterna, regular la brillantor o provar les tres dreceres del botó. **Inici → Notificacions** obre la safata. A **Ajustos → Pantalla i so → Gestos de l’esfera** pots canviar què passa quan llisques amunt o avall. [Guia dels accessos ràpids](gestos.md).

Prem **Inici → Esferes i apps** o **Taller → Crea**. Els controls **Rellotge** i **Disseny** alternen entre l’esfera en ús i el que edites a la mateixa pantalla. Si cal confirmar una instal·lació, veuràs el codi al rellotge. Prova les set plantilles, edita la paleta i tria **Edita les capes** per situar cada peça amb el ratolí o el dit.

![El disseny de Marea dins del mateix rellotge a la vista Crea](previews/mica-taller.png)

Prova també la vista de repòs. A les apps, els tocs de prova tenen el seu propi estat. Exporta la font `.micaface` o `.micaapp` abans de canviar de destí. El perfil conserva els programes instal·lats. [Manual MICA2, esquemes i exemples](mica2.md).

![Quatre plantilles d’esfera interpretades al navegador](previews/esferes-mica2.png)

A **Ajustos → Botó BOOT · dreceres** assigna dos clics, tres clics i la pulsació llarga. Aplica els canvis i prem el botó virtual per provar-los. Per actualitzar només aquestes dreceres al canell, connecta el rellotge i obre **Bluetooth → Botó BOOT**. Comprova al rellotge cada petició abans d’acceptar-la. [Veu, dreceres i prioritats](boto.md).

## Parla amb el teu OpenClaw

1. A **Veu**, tria **OpenClaw Realtime**. Prem **Utilitza l’OpenClaw d’aquest Mac** i comprova l’adreça. L’app pot llegir la passarel·la local o remota i el token configurat a `~/.openclaw/openclaw.json`. El token detectat queda dins del pont. Si la detecció falla, escriu l’adreça i el token inicial als camps de la pàgina. Utilitza `wss://` per a un servidor remot.
2. Deixa el pont a **Només Mac** per fer les proves. Pots triar la sessió, el proveïdor, el model, la veu i la pausa. **Consulta les veus disponibles** llegeix el catàleg d’OpenClaw. Si deixes els camps en blanc s’aplica la configuració del servei.
3. Prem **Connecta OpenClaw**. Si et demana una autorització, comprova la petició de micaOS al teu OpenClaw i aprova només l’equip que reconeguis. Torna a prémer **Connecta**. La [guia del pont](openclaw.md) explica l’aparellament i el motor alternatiu amb dictat local.
4. Escull **Veu i text** o **Només text**. Prem **Parla amb la Mica** o toca la icona del micròfon a l’esfera Mica. Autoritza el micròfon al navegador i a macOS i fes una pregunta curta. Prem **Envia**. Si toques el nom s’obre l’assistent. Allà també pots mantenir premuda la mascota per parlar i deixar-la anar per enviar.
5. Cada captura del Mac dura com a màxim 25 segons. **Atura** interromp el torn. Pots esborrar els subtítols del navegador. La retenció de la sessió d’OpenClaw i del proveïdor depèn dels seus ajustos. La sortida només de text també envia l’àudio de la pregunta al proveïdor Realtime.

Si vols que la placa arribi al pont directament per Wi-Fi, atura el pont a **Veu** i obre **Pont local i xarxa del rellotge → Utilitza la IP de xarxa**. Comprova l’adreça privada del Mac, inicia el pont de nou i selecciona’n l’enllaç durant el traspàs. Aquesta modalitat necessita el Mac despert i el port TLS accessible des de la xarxa de confiança. Amb la Mica virtual o el micròfon del rellotge per Bluetooth n’hi ha prou amb **Només Mac**.

### Escriu quan prefereixis silenci

A **Veu**, tria **Agent d’OpenClaw amb dictat local**, comprova l’adreça i la sessió i connecta l’agent. Aquest motor necessita que el model de dictat estigui preparat al Mac. Per a una pregunta escrita, obre **Escriu a la Mica**, escriu fins a 2.000 caràcters i prem **Envia la pregunta**. Retorn afegeix un salt de línia. L’agent pot retenir la pregunta i fer servir les eines de la sessió que has triat.

La pregunta escrita i la resposta es tracten com a text. El micròfon i l’altaveu es mantenen apagats. El rellotge virtual obre la lectura per pàgines i el navegador conserva la resposta del torn actual. Selecciona una frase de la resposta i prem **Prepara una cita** per aprofitar-la a l’agenda. **Esborra** neteja el torn local. Si l’interromps, comprova la sessió abans de tornar-lo a enviar. L’opció **Veu i text** o **Només text** continua aplicant-se a les preguntes parlades.

## Organitza una sessió de feina

A **Taller → Apps**, instal·la [Pomodoro i Tasques](pomodoro-tasques.md) i activa els ginys que vulguis. A **Tasques → Gestiona**, desa els canvis de la llista abans de comparar-la amb CalDAV. Pots provar-ho amb el rellotge virtual o seleccionar el físic connectat per Bluetooth. En copiar el perfil per USB o Bluetooth, selecciona **Llista de tasques** si també vols combinar els pendents i les tasques fetes.

## Consulta el calendari i prepara una cita

A **Inici → Calendari** tens quatre vistes amb les cites de tots els calendaris actius. Prem **Gestiona calendaris → + Subscripció** per afegir un enllaç iCal o una col·lecció CalDAV. Per obrir un fitxer amb cites recurrents prem **Obre un .ics**. Fes servir **Rellotge → Envia a la Mica** després de connectar per Bluetooth. [Com funcionen les fonts i l’enviament](calendari.md).

La targeta d’**Avui** prioritza la reunió en curs o la cita següent amb hora. Si no hi ha actes, busca un recordatori o l’alarma diària. Toca la cita i després **Nota de reunió** per preparar la gravadora. El micròfon continua apagat fins que iniciïs la gravació.

![La reunió següent a l’esfera Avui i a Inici](previews/mica-avui.png)

- El rellotge rep fins a 96 cites en un període de 90 dies. **Avui** resumeix les pròximes 24 hores. Per a les cites amb hora, tria cap avís o 5, 10, 15 o 30 minuts d’antelació. Per sincronitzar el calendari del telèfon amb la placa en segon pla, utilitza [Mica Pocket](pocket.md).
- **Cites puntuals** permet preparar fins a deu esborranys en aquesta pestanya. El botó **Importa cites puntuals** n’extreu actes individuals de fitxers de fins a 1 MiB. Per consultar un calendari complet amb recurrències, fes servir **Obre un .ics** a **Els meus calendaris**. S’admeten fins a 2 MiB.
- Per endur-te una cita al calendari habitual, prem **.ics** al seu costat. Obre el fitxer, revisa l’hora i afegeix-hi els avisos que vulguis. Es descarrega només aquella cita. El fitxer conté el títol i, si l’has indicat, el lloc.
- Bloquejar el rellotge virtual amb **PWR** amaga l’esborrany fins que el desbloqueges. Si bloqueges el **perfil del Mac**, Mica Web avisa abans de perdre cites sense exportar i esborranys. Descarrega les cites que vulguis conservar abans de tancar la pestanya.

## De la veu a una nota

1. A **Inici → Notes**, prem **Grava al Mac** i permet el micròfon. Informa les persones que hi participen i demana’ls permís abans de gravar. Prem **Pausa** per interrompre la captura, **Reprèn** per seguir i **Marca** per assenyalar un moment. Prem **Desa** quan hagis acabat.
2. **Baixa WAV** conserva l’àudio mono de 24 kHz amb les marques. Amb **Marques** pots baixar-les també en CSV. A la pestanya hi caben **12 notes i 30 minuts en total**. Baixa-les abans de tancar o recarregar la pàgina, bloquejar el perfil o substituir-lo. Les notes, els textos, els resums i l’agenda queden fora de les còpies del perfil.
3. Prem **Text i resum**. Tria l’idioma i prem **Transcriu al Mac**. Si cal, prem **Baixa el model de dictat**. Whisper processa l’àudio localment. Pots corregir-lo i **Baixa el text** en desa una còpia. Els fragments destacats són frases del text que selecciona el navegador.
4. Si vols un resum, connecta **Veu → Agent d’OpenClaw amb dictat local** i torna a la nota. Selecciona un fragment o deixa el text sense seleccionar per enviar-lo sencer, fins a 48.000 caràcters. Prem **Resum amb OpenClaw → Revisa l’enviament**. Comprova l’agent i el contingut abans de confirmar. L’agent rep el text confirmat i pot conservar-lo i fer servir les eines de la sessió. L’àudio es queda al Mac.
5. Per convertir una frase de la transcripció o del resum en un compromís, selecciona-la i prem **Prepara una cita**. Revisa el títol, l’hora i la durada. Només s’afegeix quan prems **Afegeix la cita**.

![Transcripció de prova amb Whisper local i accés a Prepara una cita](previews/web-dictat-catala.png)

### Obre una nota gravada al rellotge

- **Per fer [còpies automàtiques](copies-audio.md)**, ves a **Taller → Rellotge físic → Còpies** o a **Connecta → USB**. Pots configurar WebDAV i conservar la vinculació amb Pocket per a Android.
- **Amb Bluetooth**, connecta el rellotge, obre **Bluetooth → Comparteix les notes** al canell i torna a **Connecta → Bluetooth → Notes del rellotge** al Mac. El permís dura deu minuts. Prem **Llegeix la llista**, tria una nota i prem **Obre la nota al Mac**. Es copia l’àudio amb les marques, sense esborrar-lo del rellotge.
- **Amb un fitxer**, per exemple descarregat del panell Wi-Fi, prem **Veu → Obre un àudio**. S’admeten Ogg Opus mono del rellotge de fins a 18 MB i WAV PCM de 16 bits de fins a 87 MB.
- **Veu → Última importació** recupera l’última còpia de la pestanya. Pots escoltar-la, baixar l’original i transcriure’l. Desa el text abans de prémer **Tanca la còpia** o d’obrir una altra nota.

![Una nota del firmware emulat rebuda per Bluetooth virtual i oberta al Mac](previews/web-ble-opus.png)

## Afegeix Home Assistant i les càmeres

1. A **Casa**, escriu l’URL base del servidor, preferentment HTTPS. A Home Assistant, des d’un usuari dedicat amb els permisos mínims, obre el perfil i crea un [testimoni d’accés de llarga durada](https://developers.home-assistant.io/docs/auth_api/#long-lived-access-token). Enganxa’l només al camp de Mica Web. Amb una autoritat privada pots afegir el certificat CA en format PEM.
2. Prem **Cerca les entitats**. Filtra per nom, identificador o **Només càmeres**. Afegeix fins a sis entitats i ordena-les. Les ordres d’encesa i apagada són opcionals. Marca **Mostra el giny** per obrir Casa lliscant des de l’esfera.
3. Prem **Desa Casa** i confirma el codi a l’esfera virtual. Si havies tret Casa, també hauràs de confirmar la instal·lació. Prem **Actualitza** o **Mira** a l’esfera i accepta la connexió. Mica Web fa servir la xarxa del Mac, fins i tot si ja has preparat un altre Wi-Fi per a la placa.
4. **Cada ordre confirmada pot canviar l’estat real de casa teva.** Comença amb un sensor o un llum de prova. Abans d’encendre o apagar, es torna a llegir l’estat. Una ordre amb resultat desconegut no es repeteix automàticament.
5. La càmera s’obre a demanda durant un màxim de 45 segons. La Mica prova MJPEG i pot passar a captures JPEG cada tres segons. Toca la imatge per ampliar-la i **Atura** per tancar-la. La vista també es tanca quan amagues la pestanya. Per a càmeres d’alta resolució prepara un flux secundari de 320 × 240 o tria **Utilitza només captures JPEG**. Consulta els [formats i límits de Casa](casa.md).

L’opció HTTP requereix una IPv4 privada i autorització explícita. Tant el testimoni com les imatges viatgen sense xifrar en aquest tram. En una altra xarxa, la mateixa IP pot correspondre a un equip diferent. Prioritza HTTPS. A la placa, Casa es connecta per Wi-Fi directament a Home Assistant i pot funcionar sense el telèfon i amb el Mac apagat.

## Passa el disseny de la prova al Mac

1. A la prova sense connexió, instal·la els dissenys que vulguis conservar i adopta la mascota. Prem **Desa el perfil**, escriu dues vegades una contrasenya de deu caràcters o més i prem **Baixa el disseny .micaweb**.
2. A **Mica Web.app**, obre el perfil desat si en tens un. A **El meu perfil** o **Desa el perfil**, prem **Importa una còpia**, tria el fitxer i introdueix la contrasenya de la prova. Prem **Revisa la còpia**.
3. Comprova què s’afegeix, què es manté i què se substituirà. Substituir una miniapp pot esborrar les seves dades locals. Quan ho acceptis, el perfil obert es desarà amb la contrasenya habitual. Si treballes sense perfil, prem **Desa el perfil** per conservar el resultat al Mac.

Per reprendre la prova un altre dia a `Prova-micaOS.html`, prem **Desa el perfil → Importa una còpia**, tria el disseny `.micaweb`, escriu la contrasenya i prem **Revisa la còpia**. Si confirmes, la prova es reiniciarà amb el disseny desat i perdràs els canvis i esborranys actuals. Els perfils complets amb connexions s’obren a Mica Web.app al Mac.

La còpia de disseny inclou el nom, l’idioma, l’aparença, l’esfera, l’ordre personalitzat de l’inici, la mascota adoptada, el menú modificat, els gestos, les dreceres i les apps instal·lades. No s’importen els comptadors de prova ni els exemples de xarxa, agenda o alarmes. Es mantenen les connexions, la configuració de Casa, les alarmes personals i les altres apps. Desa les fonts editables dels dissenys a part.

## Desa la teva Mica

Prem **Desa el perfil** i introdueix dues vegades una contrasenya de com a mínim deu caràcters. Conserva-la en un lloc segur. Els canvis aplicats es desaran automàticament en aquesta pestanya. A **El meu perfil → Exporta una còpia** obtindràs un fitxer `.micaweb` xifrat. Amb **Importa una còpia** pots dur-lo a un altre Mac. Revisa les adreces que mostra abans de confirmar.

- El fitxer local és `~/.micaos/panel/rellotge.micaweb`. S’hi inclouen les preferències, la xarxa de la placa, les esferes instal·lades, les dreceres de BOOT, les apps amb el seu estat virtual, el menú, Casa amb el testimoni, les mascotes, les opcions de veu i les subscripcions de Calendari amb les seves credencials. El navegador utilitza AES-GCM de 256 bits i PBKDF2 amb SHA-256, 600.000 iteracions i sal aleatòria. La contrasenya és necessària per recuperar la còpia.
- En obrir un perfil de la RC6 es conserva el doble clic. El triple pren el valor **Menú d’apps** i la pulsació llarga, **No molestis**. Conserva una còpia del perfil anterior si preveus tornar-hi. El perfil actualitzat utilitza més places. Per continuar editant els dissenys, exporta també el fitxer font `.micaface` o `.micaapp` des de **Crea**.
- Una còpia completa de Mica Web pot substituir el perfil després de la teva confirmació. En queden fora les fotos originals, les imatges de càmera, les converses, l’àudio, els textos de notes, els esdeveniments descarregats, els fitxers `.ics`, les cites puntuals i la clau d’OpenClaw. La mascota creada a partir d’una foto pot conservar-ne els colors. El pont manté la seva pròpia configuració i identitat d’aparellament per separat. En un altre Mac caldrà vincular-lo.
- Si el fitxer queda truncat o és il·legible, tria **Recupera el perfil → Importa una còpia**. En validar la contrasenya i confirmar la importació, es conserva el fitxer malmès al mateix directori amb el nom `rellotge-malmes-….bak`. Si has perdut la contrasenya, necessitaràs una altra còpia amb una contrasenya que recordis.
- Abans de sortir, aplica els canvis d’Ajustos i desa Casa. Si dues finestres modifiquen el mateix perfil, exporta la versió en conflicte abans de recarregar. **Bloqueja** neteja aquesta pestanya. Tanca també les altres pestanyes i atura el pont si comparteixes l’ordinador.
- El xifrat protegeix el fitxer del Mac. La Mica rep els camps seleccionats en el format del firmware. Protegeix físicament el rellotge i les còpies de la flaix. Consulta [Dades i privacitat](privacitat.md).

## Quan arribi la Waveshare

1. Comprova que és la **ESP32-S3 Touch AMOLED 1.75C**. Des de **Connecta → USB → Obre l’instal·lador**, [fes una còpia dels 32 MiB i instal·la micaOS](guia.md). Completa el primer inici, tanca l’instal·lador i torna a Mica Web. Obre el perfil desat.
2. A **Ajustos → Wi-Fi del rellotge**, prepara fins a cinc xarxes de 2,4 GHz i aplica els canvis. En enviar-les, les poses al davant de la llista. Per llegir la llista del rellotge, reordenar-la, posar-la en pausa o oblidar xarxes, utilitza **Gestiona les xarxes Wi-Fi** a la pantalla de la connexió. [Instruccions i límits](connexions.md). Si vols IA per Wi-Fi, comprova també el pont. Tria una de les dues connexions següents.
3. Revisa el resum. El Wi-Fi, l’enllaç amb el pont i el testimoni de Casa s’han de marcar expressament. El rellotge rep una clau de transport i el certificat del pont. La clau de la passarel·la OpenClaw es queda al Mac. Comprova els codis a la pantalla física. Si se’n talla l’enviament, revisa els canvis ja aplicats abans de repetir-lo.
4. Tria les esferes i les apps que vols copiar. Si transfereixes els ajustos, inclou l’esfera activa i les apps assignades al BOOT que no tingui encara la placa. Cada esfera instal·lada queda activada. Amb els ajustos seleccionats, el traspàs recupera l’esfera triada al perfil fins i tot si ocupa una plaça diferent al dispositiu. Es comproven l’identificador i el CRC o la versió més nova conservada al rellotge.
5. Prova els tres gestos, l’hora, l’alarma, el so, una pregunta curta i la vista d’una càmera al rellotge. La transferència conserva les altres apps de la placa. Una actualització pot reiniciar les dades de la miniapp. Les converses, els comptadors virtuals, les fotos i les gravacions queden fora del traspàs.

### Per Bluetooth

Obre **Bluetooth → Connecta** al rellotge desbloquejat. Desconnecta Pocket si ocupa l’enllaç. A Chrome del Mac, prem **Connecta → Bluetooth → Connecta per Bluetooth** i tria **micaOS**. Si macOS demana el PIN, introdueix les sis xifres que mostra el canell. El nom del dispositiu pot coincidir amb el d’un altre equip. Confirma la placa que tens a les mans.

![Sessió de prova amb el perfil recuperat, l’esfera virtual a l’esquerra i la connexió Bluetooth amb la placa de laboratori a la dreta](previews/mica-bluetooth.png)

- **Copia el perfil al rellotge → Revisa els canvis → Envia al rellotge** permet triar el contingut i comprovar la compatibilitat de la versió. La consulta de l’empremta compara la imatge declarada per la placa amb la de l’instal·lador. Per a les claus, utilitza només un dispositiu de confiança.
- **Taller → Rellotge físic** llegeix l’inventari i l’espai del canell. Pots ordenar les pàgines de l’inici, instal·lar i retirar apps o esferes, activar una esfera, canviar les dreceres i el menú, adoptar una mascota i editar Casa. L’esfera de l’ordinador continua sent una previsualització independent. A **Hora i aparença** pots sincronitzar l’hora i copiar l’aspecte en qualsevol dels dos sentits.
- Per utilitzar el micròfon del rellotge, connecta el pont a **Veu**, torna a **Bluetooth** i marca **Parla des del canell**. Mantén premuda la mascota al rellotge fins a 15 segons. La pregunta completa viatja al pont quan la deixes anar. La resposta segueix el mode de veu o text del rellotge. Si surts d’aquesta pàgina o l’amagues, hauràs de reactivar l’opció.
- Prem **Desconnecta** abans de tornar a vincular el telèfon. Després de deu minuts sense activitat, Mica Web deixa lliure l’enllaç. Per als calendaris, les notificacions i les alarmes compartides en segon pla, utilitza [Mica Pocket](pocket.md).

### Pel cable USB

Desconnecta el Bluetooth, tanca el panell Wi-Fi, atura la gravadora i desbloqueja la Mica. Obre **Connecta → USB**, tria els camps i prem **Connecta i revisa**. Selecciona la placa amb micaOS en marxa, revisa el resum i toca **Envia al rellotge**. Aquest camí també serveix quan el navegador no admet [Web Bluetooth](https://developer.chrome.com/docs/capabilities/bluetooth) o la mida negociada dels paquets és insuficient. Cal un navegador amb [Web Serial](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API), com Chrome d’escriptori.

La instal·lació i els traspassos s’han comprovat amb maquinari emulat. Consulta les [proves i les validacions físiques pendents](release-checks.md).
