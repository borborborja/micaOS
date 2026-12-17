# Dades i privacitat

micaOS pot funcionar sense compte i sense serveis al núvol. Per començar amb el mínim de dades, ajusta l’hora manualment, deixa les ràdios desactivades, posa un PIN i, quan et calgui, tria **Ordres de veu** amb Whisper local al pont. El micròfon del rellotge s’utilitza quan hi ha una gravació o una sessió de veu. Una conversa oberta en mode continu pot recollir el so ambiental. Fes servir **Prem per parlar** si vols delimitar cada torn.

## Què queda desat i què surt

| Operació | Destí | Com es controla |
|---|---|---|
| Hora manual, caràcter i reaccions | Configuració local i estat del rellotge | No requereixen compte ni Wi-Fi. |
| Hora per Wi-Fi | Servidors de temps configurats al firmware | També pots ajustar-la per USB o Bluetooth. |
| Previsió | Les coordenades de la població triada s’envien a Open-Meteo des de la placa o Pocket. | Activa la previsió només si et convé. [Termes i atribució](credits.md). |
| Àudio i marques | Flaix del rellotge o fitxers locals de Pocket | Una còpia descarregada és independent. L’eliminació d’una còpia no elimina les altres. |
| Alertes i trucades | Memòria temporal del rellotge. La resposta negativa identifica la trucada activa. | Tria aplicacions i permisos. Esborra les vinculacions quan deixis de fer servir un telèfon. |
| Alarmes compartides | Hores, zona i so del rellotge. La Mica i Pocket en desen una còpia i una clau d’enllaç. Queden exclosos els textos dels recordatoris. | Compara el codi al primer ús. Retira les alarmes de Pocket abans de canviar de mòbil. Una còpia desconnectada pot continuar sonant fins que es torni a connectar. |
| Altra app d’alarmes d’Android | Amb autorització separada, només es passa al rellotge l’hora de la propera alarma de l’app triada i si es pot aturar. Les dades són temporals. | El servei de notificacions d’Android té accés ampli. Revisa aquest permís als ajustos del sistema. El botó d’aturada només és vàlid per a l’acció de l’app que ha programat l’alarma. |
| Foto de l’animal | La imatge s’obre en local. La recepta desada inclou quatre colors i una graella de taques. | La foto es descarta en aplicar o cancel·lar. La Mica només rep els fotogrames i el nom de la mascota. |
| Apps i mascotes | La Mica conserva una mascota i fins a vuit miniaplicacions amb les seves dades. El nom es pot veure a l’esfera. Els fitxers comparteixen partició amb les notes. | Retira’ls al [taller](taller.md) i confirma-ho al canell. Per retirar el nom, revisa també els ajustos. |
| [Casa i Home Assistant](casa.md) | El servidor, el testimoni, les entitats i el certificat opcional queden a la flaix. La clau té els permisos de l’usuari del servidor. | Tria un usuari dedicat, HTTPS i vinculació Bluetooth. Revoca el testimoni al servidor i desinstal·la Casa per retirar les dades actives. Les còpies de flaix també poden incloure la clau. |
| Càmeres de Casa | El servidor envia JPEG a la memòria temporal del rellotge durant la sessió. No es desen a la Mica ni es comparteixen amb l’IA. El servidor o la càmera poden tenir enregistrament propi. | El vídeo només s’obre quan toques **Mira** i aproves el Wi-Fi. Prem **Atura** o bloqueja la pantalla per tallar-lo. El límit és de 45 segons. HTTP exposa imatges i credencials a la xarxa. |
| Col·lecció de Pocket | Fins a vuit dissenys locals i la selecció de portada. Les imatges importades es redueixen al dispositiu. | Esborra cada disseny al mòbil. Les exportacions desades en altres carpetes, serveis i còpies s’eliminen per separat. |
| Disseny amb IA | **Amb IA** envia el text i les instruccions de disseny al motor triat. Quan utilitzes un agent pot compartir l’historial i els permisos de la sessió. | Revisa la descripció o utilitza **Crea-la en local**. El taller no demana el compte de ChatGPT. |
| Esborranys de cita | Títol i, si es poden determinar, dia i hora. Es desen a Pocket o al pont. L’ICS exportat conté aquestes dades. | Comprova el calendari de destí. Descartar l’esborrany no elimina una cita que ja has importat. |
| [Calendaris](calendari.md) | La Mica conserva en RAM fins a 96 cites en 90 dies amb títol, hores, color i lloc opcional. **Avui** en mostra deu en 24 hores. S’esborren en desconnectar. | Tria les fonts i el rellotge. Pots retirar les cites o fer un enviament manual. |
| Subscripcions iCal i CalDAV | Pocket o Mica Web consulta el servidor per HTTPS. El proveïdor rep l’adreça IP, la sol·licitud i, si escau, el compte i l’interval. L’enllaç privat pot donar accés al calendari. | Revisa la destinació. Pots posar les lectures en pausa, eliminar la font o revocar la contrasenya d’aplicació al servidor. |
| Càmera i son a Apple | La realitat augmentada utilitza la càmera de l’iPhone. L’opció de son de l’Apple Watch consulta intervals de HealthKit per a l’animació. | La càmera només s’activa a **A la taula**. La sincronització amb l’Apple Watch transmet l’aparença. Les dades de son es processen al rellotge d’Apple. |
| Rellotge → pont | Xarxa local, àudio, idioma i accions. Enllaç TLS amb certificat associat al pont i credencial pròpia del rellotge. | Entra i surt de l’assistent. Atura també el pont quan no el necessitis. |
| Mica Pocket → pont | TLS a la xarxa privada amb credencial independent. Text, context autoritzat i, si ho actives, àudio de fins a 15 segons de la pregunta del canell. | Una invitació per telèfon i perfil. L’agent comparteix sessió amb el rellotge. Revoca l’accés al pont quan no calgui. |
| Cerca local per veu | Compara paraules amb les transcripcions activades i llegeix un fragment. | Revisa la selecció a cada dispositiu. El fragment no s’afegeix al context de la IA. Un dictat mal reconegut pot enviar la pregunta al model. |
| Agent amb veu local | L’ordinador transcriu l’àudio i envia el text a la sessió de l’agent. | Configura permisos, eines, memòria i retenció al teu OpenClaw. |
| OpenClaw Realtime Talk | La pregunta de veu es transmet a OpenClaw i al proveïdor configurat, també quan tries **Text**. A Pocket, la captura màxima és de 15 segons des del canell i 24 o 25 segons des del mòbil. | Revisa les eines i els permisos de la sessió. A **Text** el pont no retorna àudio. L’agent pot acabar una tasca encara que pengis. |
| Assistent de text i notes | El model escollit rep la pregunta, el context seleccionat i els fragments que hagis autoritzat. | Utilitza un model local si els continguts han de quedar a l’equip. Revisa cada consulta de notes. |
| Memòria, compra i diari | Dades locals de l’app o del pont corresponent | Les pots editar i esborrar. La inclusió de la memòria en les preguntes s’ha d’activar. |
| Diagnòstic USB | Versions, capacitats, comptadors i estat dels components | `qualify.py` només desa camps admesos i la revisió manual. Revisa qualsevol informe abans de compartir-lo. |

No comparteixis claus ni informació que no vulguis que pugui retenir el proveïdor. Els arxius de conversa d’OpenClaw, els registres del servidor, les còpies de seguretat i els fitxers exportats tenen un cicle de vida propi. Comprova els permisos de les persones que enregistris i avisa-les abans de gravar.

La col·lecció del panell web i la de la prova sense connexió són temporals. El navegador o el sistema poden conservar els fitxers descarregats. Les miniaplicacions MICA1 només poden accedir als seus comptadors i pantalles. Es validen al taller i de nou al firmware. Casa té un paquet reservat que obre un component del sistema. Les funcions de xarxa de Casa només les pot utilitzar aquest component. El CRC de vuit dígits serveix per comparar les dades. Tria fitxers d’origen conegut.

Les esferes i les apps [MICA2](mica2.md) contenen dades i expressions que el firmware valida abans de mostrar-les. Poden llegir els indicadors locals documentats, com l’hora, el nivell de bateria i el temps meteorològic, i les apps poden desar els seus vuit valors. No poden obrir connexions, llegir les credencials, accedir al contingut de l’agenda o dels avisos, encendre una càmera ni engegar el micròfon. Una zona tàctil de l’esfera pot obrir l’assistent. La vista prèvia de l’editor només simula aquestes accions.

La drecera **Ordre de veu** del [botó BOOT](boto.md) és una tria explícita. Si hi ha una connexió de veu disponible, el gest pot iniciar directament la captura. Amb el doble i el triple clic comprova l’indicador d’escolta i prem BOOT un cop per enviar. Amb la pulsació llarga, deixa anar el botó. Si només vols obrir la pantalla i decidir després si parles, tria **Assistent**. Les aplicacions queden vinculades a la drecera pel seu identificador. Revisa-la quan instal·lis una aplicació diferent amb el mateix identificador.

## Micròfon, cites i notes de Mica Web

- Amb la veu connectada, tocar el micròfon a l’esfera Mica inicia una pregunta. Si només vols obrir l’assistent, toca el nom. Realtime i l’agent amb dictat local tracten la pregunta segons el [motor seleccionat](openclaw.md).
- **Escriu a la Mica** només és disponible amb l’agent connectat. S’envia la pregunta quan prems **Envia la pregunta**. La resposta i l’esborrany queden fora del perfil. **Esborra** neteja les còpies visibles del torn actual. Interrompre la connexió no desfà cap acció que l’agent ja hagi fet.
- Obrir una cita i triar **Nota de reunió** prepara la gravadora amb el micròfon apagat. Demana permís abans de gravar altres persones. Fer una pausa tanca la captura. Cal prémer **Reprèn** per seguir. Al cap de quinze minuts en pausa, la nota es tanca.
- Les cites de prova, les gravacions del Mac, les transcripcions i els resums es mantenen a la pestanya. Un reinici del rellotge virtual des de l’app del Mac els conserva. Baixa el que vulguis guardar abans de tancar la pestanya o bloquejar o substituir el perfil. Els fitxers exportats d’àudio, de text, de marques i de calendari poden incloure dades personals i es desen sense xifrar.
- Per llegir la llista i copiar les notes de la placa cal habilitar **Comparteix les notes** al canell. El permís és temporal i es revoca en bloquejar. Esborrar la còpia del navegador conserva l’original del rellotge.
- **Transcriu al Mac** envia l’àudio al servei local. Whisper el processa en una carpeta temporal i el servei la suprimeix en acabar. Per al **Resum amb OpenClaw**, es demana confirmació de la destinació i del text. Si no selecciones un fragment, es proposa tota la nota. L’agent pot retenir el text i utilitzar les eines de la sessió. Revisa’l especialment si prové d’altres persones.
- A la prova sense connexió **Desa el perfil** crea una còpia xifrada del disseny, les apps i l’aspecte. Les dades de mostra i les credencials queden fora. En importar-la al Mac es revisen els canvis abans d’aplicar-los.

## El perfil de Mica Web

El navegador carrega [Mica Web](mica-web.md) des d’un servei que només escolta a `127.0.0.1`. La clau de la sessió s’elimina de la barra d’adreces i queda a `sessionStorage` de la pestanya. Tanca també les còpies de la pestanya i atura l’app a la barra de menús si comparteixes el Mac. L’opció de xarxa del pont de veu obre per separat un servei TLS per al rellotge.

- Les adreces, les ordres i els testimonis de Casa passen pel servei local per arribar al servidor triat. La imatge de la càmera es demana en obrir-la. A la xarxa privada, HTTP sense TLS deixa el testimoni i la imatge exposats. El perfil pot incloure la contrasenya del Wi-Fi i l’accés a Casa.
- Una còpia completa xifrada de Mica Web inclou els URL i les credencials de subscripció. El servei local els ha de llegir en memòria per fer les peticions HTTPS. La còpia de disseny i la sincronització del rellotge exclouen aquests camps. A Android es protegeixen amb Android Keystore. A Apple la clau de xifrat es desa al clauer del dispositiu. Per retirar l’accés d’una còpia anterior, revoca l’enllaç o la contrasenya al servidor.
- La contrasenya del perfil es processa a la pestanya. `MWEB1` utilitza AES-GCM de 256 bits i PBKDF2 amb SHA-256, 600.000 iteracions, una sal aleatòria i un vector d’inicialització nou per escriptura. El servei desa el text xifrat a `~/.micaos/panel/rellotge.micaweb`. Sense la contrasenya cal començar de nou. Protegeix les còpies exportades i revisa l’origen dels fitxers abans d’importar-los.
- Les converses, les imatges de càmera, les gravacions i el token d’OpenClaw queden fora de la còpia. El pont conserva la seva identitat i els seus ajustos per separat. La detecció d’OpenClaw pot llegir la clau local i utilitzar-la dins del pont. La pestanya només rep l’adreça detectada. El micròfon del Mac necessita permís. Per habilitar el del rellotge s’ha d’activar l’opció cada vegada que es torna a Bluetooth.
- L’emparellament de Bluetooth i la comprovació de la versió tenen funcions diferents. Verifica el PIN del rellotge que tens a les mans. L’empremta anunciada serveix per detectar una imatge incompatible. Un dispositiu maliciós pot declarar una empremta falsa. Per USB utilitza un cable propi i comprova el port seleccionat.
- Els camps marcats s’instal·len al format natiu de la placa. El xifrat del perfil del Mac acaba abans d’aquesta transferència. No desis en núvol públic cap còpia de la flaix, de la identitat del pont ni de les credencials de la placa.

## PIN i accés físic

| PIN de pantalla | Teclat | Avís bloquejat |
|---|---|---|
| ![Privacitat](previews/privacy.png) | ![Desbloqueig](previews/unlock.png) | ![Avís amb text ocult](previews/alert-private.png) |

**El PIN protegeix la interfície. Els fitxers i la configuració de la flaix no estan xifrats.** El sistema conserva un verificador PBKDF2-HMAC-SHA256 amb sal aleatòria de 16 bytes i 24.000 iteracions. Després de quatre intents erronis cal esperar. La penalització creix fins a cinc minuts i el recompte persisteix després de reiniciar. Un atacant amb accés físic pot extreure la flaix, inclosos Wi-Fi, enllaç del pont, marques o àudios. Tracta les còpies USB com a material privat. Si perds la placa, revoca l’accés al pont i canvia les credencials de xarxa afectades.

Amb el PIN actiu, el repòs bloqueja la pantalla i es tanca l’accés a dades privades. En una gravació atenuada encara pots prémer PWR per aturar la captura. No pots reproduir-la sense desbloquejar. Si oblides el PIN, la [recuperació per USB](guia.md) requereix esborrar les dades locals.

El panell del rellotge crea una xarxa Wi-Fi temporal WPA2 amb nom i contrasenya nous i una sola connexió simultània. Es tanca al cinquè PIN erroni o després de cinc minuts sense activitat. La pàgina funciona per HTTP dins d’aquesta xarxa i protegeix les operacions amb un PIN de sis dígits. Obre-la en un entorn privat, comprova el nom de xarxa i l’adreça `http://192.168.4.1`, evita ensenyar els QR i tanca el panell en acabar. Per introduir dades especialment sensibles utilitza USB des d’un ordinador de confiança.

## Identitats i revocació

- Al pont mantén privada la carpeta `~/.micaos`. L’enllaç conté certificat i secret de la placa. Protegeix qualsevol fitxer `mica-private.json` i suprimeix les còpies temporals. El panell de control s’obre a la interfície local de l’ordinador. La connexió del rellotge necessita accés al port TLS a la LAN.
- `mica-pocket.json` dona accés a una única activació durant deu minuts. Transfereix-lo en privat, valida l’empremta de l’autoritat local i elimina el fitxer després. En activar-lo s’emet una nova credencial que es protegeix al mòbil. El pont en conserva un resum SHA-256. **Revoca l’accés** invalida el telèfon del perfil i la invitació pendent. També s’invaliden quan generes una altra invitació. En el mode d’agent, les eines i els permisos de la sessió compartida continuen depenent d’OpenClaw.
- Els nous certificats del servei tenen una validesa de 90 dies i es renoven amb la mateixa autoritat local quan els queden 30 dies o menys. Protegeix la clau privada d’aquesta autoritat. Si la substitueixes, cal tornar a establir la confiança al rellotge i al telèfon.
- Les notes transcrites que deses a l’ordinador són en una base de dades local `notes.sqlite3` del perfil. Els àudios importats es processen en carpetes temporals. Elimina també les descàrregues de l’original si ja no et calen. Ni la base de dades ni els TXT que exportes es xifren per si sols.
- Si es perd un enllaç, atura el pont. A [OpenClaw](openclaw.md), revoca el dispositiu que correspongui. Conserva una còpia xifrada del quadern si cal. Aparta la carpeta de l’enllaç afectat de `~/.micaos/panel/links`, genera una identitat nova i torna a configurar els rellotges autoritzats. No exposis la passarel·la ni el port del pont a Internet.
- A Pocket les claus d’API s’associen al destí i es protegeixen amb Android Keystore o el clauer d’Apple. Els àudios, la biblioteca i el text són dades de l’aplicació. Protegeix l’usuari del sistema i les còpies de seguretat. Desactiva permisos de notificacions, calendari, dispositius propers i micròfon que no utilitzis.
- Les ordres locals provenen de frases de l’usuari, amb confirmació per als canvis. Un agent remot pot tenir eines pròpies. Limita-les a l’agent triat i exigeix aprovació de les accions externes a la passarel·la. Interrompre una resposta no desfà cap operació ja completada.

## Actualitzacions i distribució

Els paquets `.mica` es validen amb ECDSA P-256 i SHA-256. El carregador de l’aplicació comprova dispositiu, mida, signatura, revisió mínima i empremta abans d’escollir la ranura següent. També cal confirmar a la pantalla. La política admet reinstal·lar la mateixa revisió. El canal USB de recuperació continua disponible. No s’han activat Secure Boot, xifrat de flaix ni canvis irreversibles d’eFuse.

Si mantens la versió, **guarda una còpia xifrada i separada de `private-mica/`**. Inclou la clau privada d’OTA i la identitat d’Android amb el fitxer de contrasenya. No copiïs aquesta carpeta als lliuraments ni a Git. Perdre la clau d’OTA obliga a canviar la confiança de cada rellotge per USB. Perdre la d’Android pot obligar a reinstal·lar l’aplicació. Consulta les [instruccions de compilació](desenvolupament.md).

Abans d’una sèrie comercial, avalua el model d’amenaces, la protecció de dades en repòs, l’aprovisionament únic per unitat, la rotació de claus i una recuperació de fàbrica segura. Revisa les [guies de seguretat d’Espressif](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/security/security.html) i valida qualsevol canvi irreversible amb plaques de prova dedicades.
