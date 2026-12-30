# Un sol node OpenClaw a la Mica

Amb **Mica Pocket 0.9.0-rc15.17** per a Android i **micaOS 0.9.0-rc15 · beta 17**, el rellotge conserva la seva identitat. Si tens el mòbil a prop, Pocket porta la connexió al teu servidor per Bluetooth o per la [Wi-Fi local autoritzada](connexions.md#pocket-a-la-wi-fi-de-casa). En perdre el mòbil, la Mica es pot connectar directament al mateix servidor per una Wi-Fi coneguda. No cal un ordinador de pont.

## Primera vinculació

1. [Actualitza Pocket i la Mica](pocket.md). Amb la beta 8, 9, 10, 11, 12, 13, 14, 15 o 16, tria [OTA per Bluetooth](pocket-copies-ota.md). Amb una versió anterior, tria **Actualitza per USB** i mantén **Actualitza i conserva les dades**. Comprova **beta 17** a **Ajustos → Sistema** del rellotge.
2. Connecta la Mica per Bluetooth i desbloqueja-la. A Pocket, obre **Rellotge → Assistent i veu → Configura OpenClaw com a node**. A la beta 9 hi arribes per **Ajustos → Assistent → Configura OpenClaw com a node**.
3. Al servidor on funciona el teu OpenClaw, genera un QR temporal amb l’adreça pública del teu gateway. Substitueix el domini de l’exemple. Cal un certificat de confiança i accés WebSocket segur des del mòbil i des de la xarxa del rellotge.

```sh
openclaw qr --limited --url wss://openclaw.example.org
```

4. A Pocket, prem **Escaneja el QR**. Si tens el terminal al mateix mòbil, afegeix `--setup-code-only` a l’ordre anterior i tria **Enganxa el codi**. Mantén el codi en privat. L’opció **Vincula el pont** és per a les invitacions de Mica Pont.
5. Comprova l’adreça a Pocket i toca **Envia al rellotge**. Espera que Pocket digui **La Mica ha rebut la petició**. A la Mica desbloquejada veuràs el domini, **Cancel·la** i **Vincula**. Si coincideix amb el teu servidor, toca **Vincula**. La pantalla es manté activa fins a 90 segons per decidir. Si bloqueges el rellotge o talles la connexió, la petició es cancel·larà.
6. Si OpenClaw demana aprovació, comprova la petició amb `openclaw devices list`. Revisa que correspongui a la teva Mica i aprova només l’identificador correcte amb `openclaw devices approve <requestId>`. El node i l’accés al xat fan servir la mateixa identitat. Si ha caducat el codi, genera’n un altre.

Quan vegis **Xat disponible**, prova una pregunta a **Xat** de Pocket. Al rellotge també pots escriure des d’**Ajustos → Node OpenClaw → Escriu** i llegir la resposta.

### Si Pocket et diu que revisis la Mica i no hi surt res

Amb la **beta 9 del rellotge**, obre primer **Ajustos → Node OpenClaw** just a sota de **Wi-Fi**. Deixa aquesta pantalla oberta i el rellotge desbloquejat. A Pocket 9, **Revisa a la Mica** envia la petició. A Pocket 10, toca **Envia al rellotge**. Cal actualitzar també el firmware perquè s’obri la confirmació automàticament.

| Què veus | Què pots fer |
|---|---|
| **Comença a Mica Pocket** | La Mica encara no mostra cap petició. Comprova que Pocket digui **Connectada** i envia el codi. |
| El domini i **Vincula** | Compara el domini amb el de Pocket i confirma’l al rellotge. Si no coincideix, cancel·la. |
| **Aprova al VPS** | Comprova la petició al servidor. Mantén el rellotge desbloquejat fins que s’obri el xat. |
| **La Mica no ha confirmat la recepció** | Comprova si hi ha una petició pendent al rellotge, cancel·la-la i torna a enviar el codi. Si ha caducat, genera’n un altre. |

No cal oblidar la Mica a Android ni formatar-la. Enviar el codi, acceptar el servidor i autoritzar la veu són tres passos diferents.

| Obre Assistent i veu | Comprova els tres passos | Vincula el node del VPS |
|---|---|---|
| ![Accés al tauler de Pocket](previews/voice-home.png) | ![Passos abans de connectar la Mica](previews/voice-start.png) | ![Configuració del node amb QR o codi](previews/voice-node.png) |

## Recupera el xat del mateix node

Amb el Bluetooth connectat i la Mica desbloquejada, obre **Rellotge → Assistent i veu**. L’accés del rellotge i el del xat són dos permisos de la mateixa identitat. Mira quin estat et mostra Pocket abans de generar cap codi.

| Estat | Què cal fer |
|---|---|
| **Aprova el xat al VPS** | Al servidor, executa `openclaw devices list`. Compara l’identificador del dispositiu i el de la petició amb els que mostra Pocket. La petició de xat correspon al rol `operator` amb `operator.read` i `operator.write`. Si coincideixen, aprova només aquesta petició amb `openclaw devices approve <requestId>`. Mantén l’enllaç obert. Pocket ho tornarà a provar automàticament. |
| **Node registrat sense xat** | Toca **Recupera el xat**. Executa l’ordre que surt a Pocket al mateix VPS i enganxa-hi el codi temporal nou. Comprova el domini als dos dispositius i confirma a la Mica. Es conserva la identitat del rellotge, també si havies perdut l’enllaç després d’aprovar-lo. |
| **Xat disponible** | Toca **Prova el xat escrit**. Envia una pregunta escrita i espera la resposta abans de provar el dictat. |

El codi de recuperació correspon a `openclaw qr --limited --url wss://openclaw.example.org --setup-code-only`, amb el domini real del servidor. És privat i caduca. No enganxis la clau del gateway. Si el dispositiu o els permisos no coincideixen, cancel·la. No cal esborrar les dades, revocar el node ni oblidar el Bluetooth.

## Parla des del canell

Si el xat escrit ja funciona, conserva la vinculació. Actualitza Pocket i el firmware del rellotge a la beta 17. Per enviar un àudio com a missatge i rebre la resposta escrita, prova primer **Nota de veu**.

Per fer-ho amb el mòbil a la butxaca, activa **Sempre connectada**. Amb la Mica desbloquejada i autoritzada, Pocket pot tramitar **Nota de veu** i **Realtime** encara que Android tanqui la pantalla de l’app. Cal que continuï activa la notificació de connexió. Per utilitzar el dictat a través del mòbil, obre Pocket.

1. Amb la Mica connectada i desbloquejada, obre **Pocket → Rellotge → Assistent i veu → 2 · Veu amb OpenClaw**. Toca **Mode** i tria **Nota de veu · resposta escrita**. Revisa el domini del servidor i confirma amb **Tria aquest mode**.
2. Si encara falta el permís, toca **Activa la veu en aquesta Mica** a l’apartat 3. Cal autoritzar cada rellotge per separat. Deixa Pocket obert durant la primera prova.
3. A l’esfera de la mascota, mantén premut el nom al costat del micròfon. També pots obrir **Assistent** i mantenir premuda la mascota. Quan vegis **Escoltant**, digues «Quin dia és avui?» i deixa-la anar. Pots parlar fins a 15 segons. Llegeix la resposta al xat. Fes lliscar el dit per llegir i mantén premut **Parla** per continuar.
4. Si vols deixar anar el dit mentre parles, toca un cop la icona del micròfon a l’esfera o **Parla** al xat. Espera **Escoltant** i toca **Envia** quan acabis. La creu cancel·la la captura.

Amb Pocket o amb el node directe per Wi-Fi tens fins a 15 segons des que prems el micròfon. El comptador de l’esquerra passa a taronja quan queden tres segons. Les barres reaccionen al so que capta la Mica. Si només apareixen punts i diu **Micro sense senyal**, prova la gravadora. Si la Mica està transferint arxius, espera que acabi i torna a prémer **Parla**. El micròfon no s’activarà sol quan acabi la transferència.

| S’està preparant | Queden tres segons | Sense senyal | Transferència en curs |
|---|---|---|---|
| ![Espera abans de parlar](previews/mic-wait.png) | ![Nivell del micròfon i compte enrere](previews/mic-countdown.png) | ![El micro només retorna zeros](previews/mic-silent.png) | ![Prem Parla després de la transferència](previews/mic-transfer.png) |

Si la consulta passa pel mòbil, obre **Rellotge → Assistent i veu**. A **Últim intent** veuràs si Pocket ha rebut l’àudio, quant dura i si ja té resposta. Consulta el [diagnòstic de veu](diagnostic.md#si-prems-la-mascota-i-no-et-sent) si la conversa no avança.

| Mantén premut | Un toc al micròfon | Perfil del mòbil |
|---|---|---|
| ![Escoltant fins que deixis anar el dit](previews/agent-speaking.png) | ![Envia o cancel·la](previews/chat-send.png) | ![Torna a OpenClaw](previews/agent-pocket-settings.png) |

| Obre **Mode** al segon bloc | Tria **Nota de veu** | Comprova **Veu a punt** a dalt |
|---|---|---|
| ![Node connectat i dictat local no disponible](previews/node-phone-setup.png) | ![Quatre modes de veu a Pocket](previews/node-phone-modes.png) | ![Nota de veu i estat de la Mica](previews/node-phone-selected.png) |

També pots triar el mode des del rellotge a **Ajustos → Node OpenClaw → Veu**. Des d’**Assistent**, toca la capçalera i després el nom del mode. Comprova el servidor i toca **Tria**. La Mica desa la tria per a aquest node. Quan es reconnecti amb Pocket, el mòbil en llegirà el valor. A la primera actualització mantenim el comportament anterior fins que facis una tria explícita. Si només has actualitzat Pocket, el mode s’aplica al mòbil fins que actualitzis el rellotge i hi confirmis la tria.

| Obre **Veu** al node | Toca el mode i confirma | Parla amb la mascota |
|---|---|---|
| ![Pantalla del node amb domini de prova](previews/node-watch-settings.png) | ![Els quatre modes al rellotge](previews/node-watch-modes.png) | ![Assistent preparat per enviar una nota](previews/node-watch-assistant.png) |

| Mode | On va la veu | Resposta i requisits |
|---|---|---|
| **Nota de veu** | El xat de l’agent rep un fitxer WAV mono de 16 kHz. | Text. El servidor ha de poder [interpretar fitxers d’àudio](https://docs.openclaw.ai/nodes/audio). No cal Realtime. |
| **Realtime** | El gateway obre una sessió de [Talk](https://docs.openclaw.ai/nodes/talk) amb el seu proveïdor Realtime. | Veu i transcripció quan el proveïdor les dona. Cal transport `gateway-relay` amb PCM de 24 kHz. El proveïdor pot consultar l’agent. |
| **Dictat Talk** | El servei de transcripció del gateway rep l’àudio i la pregunta escrita va al xat de l’agent. | Text i lectura opcional si hi ha síntesi disponible. Pots provar l’obertura del servei a Pocket sense gravar. |
| **Dictat d’Android** | El mòbil reconeix la veu en local. L’agent només rep text. | Cal Pocket, permís de micròfon i reconeixement local compatible amb àudio extern. Sense mòbil, la Mica et demana que el connectis o canviïs de mode. |

La nota de veu, Realtime i el dictat Talk funcionen per Pocket o directament per Wi-Fi. El servidor i els serveis que hi hagis configurat poden rebre i conservar àudio. El xat utilitza la sessió de l’agent seleccionat, per defecte `agent:main:mica`. Si ja envies àudios per Telegram, comprova que el mateix gateway també pugui transcriure adjunts del xat. Les opcions de cada canal poden diferir.

El rellotge envia la pregunta quan deixes anar la mascota. A Realtime també és un torn amb inici i final. Per a una conversa amb micròfon obert, consulta [Realtime Talk amb Mica Pont](openclaw.md#openclaw-realtime). La tria **Veu** o **Text** de la capçalera regula la reproducció de la resposta. Les notes de veu sempre tornen en text.

Si es talla la connexió, comprova el xat abans de repetir una ordre. La Mica no reenvia la mateixa pregunta per un altre mode. Si apareix un error, consulta [què indiquen els registres](diagnostic.md#si-prems-la-mascota-i-no-et-sent).

## Agents i perfils

| Primer agent | Segon agent | Dues preguntes | Historial |
|---|---|---|---|
| ![Mascota actual i accés al gat](previews/agent-main.png) | ![Gat actiu i accés a la Mica](previews/agent-gala.png) | ![Conversació amb el segon agent](previews/chat-second.png) | ![Retenció i esborrat del text](previews/chat-settings.png) |

1. Connecta i desbloqueja la Mica. Amb el node i el xat disponibles, obre **Rellotge → Assistent i veu → Agents i perfils** o entra a **Xat**.
2. Toca cada camp per triar un agent del servidor. Si el servidor no dona la llista, escriu l’identificador que mostra `openclaw agents list`. Per exemple, `main` i `gala` si tots dos existeixen. Deixa el segon camp buit per fer servir un sol agent.
3. Toca **Desa a la Mica**. El canvi és efectiu quan el confirma el rellotge. Cada agent manté la seva pròpia sessió al servidor. Es conserva el mateix node amb la mateixa identitat quan passes de Pocket a Wi-Fi.
4. A l’inici, la mascota del centre identifica l’agent actiu i el botó del micròfon en mostra el nom. El primer perfil conserva la mascota que has adoptat, el segon és un gat taronja. Toca una miniatura lateral per canviar. Dins del xat, toca el nom de dalt per passar al perfil següent. També pots tocar un perfil al mòbil.

Per afegir un assistent diferent, tria primer un perfil OpenClaw. A **Agents i perfils**, toca **Afegeix un altre assistent**. Tria el proveïdor, configura’l i toca **Desa com a perfil de Pocket**. Torna a **Agents i perfils**, marca’l i desa. El robot lila identifica aquest perfil. Necessita el telèfon amb Pocket disponible i els seus permisos. Les claus de proveïdor es queden al mòbil. Si falta la connexió, torna a un dels agents del node per parlar directament per Wi-Fi.

## Escriu des del mòbil

A **Xat**, comprova el nom destacat abans d’enviar la pregunta. Si tens més d’un perfil, toca’n un altre i espera la confirmació de la Mica. El text pendent es queda al perfil original. Pots tancar el teclat per llegir més missatges o obrir les opcions amb els tres punts.

- El micròfon del mòbil permet **Dicta i revisa el text** o **Parla i envia**. Amb el dictat, el text s’afegeix al final de l’esborrany.
- **Desa al diari** conserva el torn al mòbil. **Esborra la conversa d’aquest perfil** esborra els missatges temporals d’aquest perfil a Pocket. Les còpies del canell i del servidor són independents.
- Si canvies l’orientació mentre esperes una resposta i s’interromp la consulta, comprova el xat al servidor abans de tornar a enviar l’ordre.

## Historial al rellotge

Cada perfil mostra fins a vuit preguntes i respostes. Fes lliscar el dit per llegir-les o toca les fletxes per saltar de torn. En el mode **Nota de veu**, es demana la transcripció a l’agent juntament amb la resposta, en un sol enviament. Si no arriba la transcripció, hi veuràs **Nota de veu**. El text pot contenir errors de reconeixement.

El rellotge manté una còpia breu i independent del context del servidor. Tria **Ajustos → Historial del xat** per conservar-la després de reiniciar o deixar-la només fins al pròxim reinici. El canvi a temporal elimina la còpia desada. També pots esborrar el text d’un perfil o de tots els perfils. Canviar l’identificador d’un perfil elimina el text d’aquell perfil a la Mica.

La còpia desada conté només text, xifrat amb una clau local del rellotge. Queda fora dels registres i les còpies portables. La clau i el fitxer són al mateix dispositiu. Esborrar l’historial de la Mica conserva els xats del servidor i del mòbil. La continuïtat del context depèn de l’agent i del mode de veu triat.

## Prova el canvi de xarxa

1. A Pocket, obre **Rellotge → Wi-Fi i punt d’accés** i desa a la Mica una xarxa de 2,4 GHz amb sortida al servidor. Activa **Sempre connectada** perquè Android mantingui l’enllaç en segon pla.
2. Al rellotge tria **Ajustos → Connexions → Bluetooth » Wi-Fi**. A **Node OpenClaw**, comprova el codi curt del node i la indicació **Bluetooth · Pocket**.
3. Entre preguntes, apaga el Bluetooth del mòbil sense oblidar el rellotge. Espera que aparegui **Wi-Fi · OpenClaw** i fes una altra pregunta. En tornar a activar Bluetooth i reconnectar Pocket ha de tornar la ruta inicial, amb el mateix codi curt.
4. Si el canvi interromp una petició, revisa el que ha fet l’agent abans de repetir-la. La Mica no reenvia l’ordre automàticament.

## Altres assistents i retirada de l’accés

Pots triar OpenClaw per HTTP, Mica Pont, OpenAI, OpenRouter, Anthropic o un servidor propi al selector de Pocket. Desa el canvi. Si la Mica és lluny, posa el node en pausa al mateix rellotge fins que es torni a sincronitzar. La ruta directa per Wi-Fi aquí descrita correspon al node d’OpenClaw. Els altres proveïdors tenen configuració i historial propis.

A **Node OpenClaw** pots pausar, reprendre o desvincular. Treure el node de Pocket retira l’accés del telèfon. Per retirar-lo del tot, desvincula’l també al rellotge i revoca el dispositiu al servidor. Si només has reinstal·lat Pocket, torna a vincular el Bluetooth i comprova si s’ofereix **Activa el node desat**. Un format complet del rellotge elimina les claus i requereix un QR nou.

## Privacitat i límits

La Mica crea la clau Ed25519 i desa les credencials del dispositiu a la memòria NVS. La clau privada no surt del rellotge. Aquesta memòria no ofereix per si sola protecció contra l’extracció física. Pocket transporta els permisos del dispositiu mentre la sessió és activa. No hi enganxis la clau general del gateway. Si comparteixes còpies completes de la memòria flaix pots exposar credencials.

S’utilitzen els rols `node` i `operator` amb la mateixa identitat i només els permisos de xat `operator.read` i `operator.write`. La Mica només anuncia l’ordre remota `device.info` amb informació estàtica del model. L’agent pot disposar d’eines pròpies al servidor. Revisa’n els permisos i la retenció de l’historial. Cada agent del node utilitza la mateixa sessió `agent:<id>:mica` per les dues vies. No comparteixis aquesta sessió entre usuaris.

Consulta la [guia del QR](https://docs.openclaw.ai/cli/qr), el [protocol de connexió](https://docs.openclaw.ai/gateway/protocol/handshake) i les [opcions de Talk](https://docs.openclaw.ai/nodes/talk). S’ha provat el protocol amb OpenClaw 2026.12.23 en un entorn aïllat, Android emulat i el firmware en QEMU.

## Si la Mica no recull la veu

Obre **Rellotge → Assistent i veu**. Pocket comprova la configuració actual sense enviar cap pregunta. Si el rellotge diu **Falta permís de veu**, toca **Llegeix** per recuperar les instruccions.

1. **Assistent.** Si veus **Sense enviament**, Pocket només resol ordres locals. Tria el proveïdor i prova el xat escrit. Si ja havies vinculat el node i el mòbil n’ha perdut la configuració, comprova si s’ofereix **Activa el node desat**. Revisa el domini i l’identificador abans d’acceptar.
2. **Mode de veu.** Prova **Nota de veu** si ja funciona el xat escrit. Si vols provar el dictat del servidor, tria **Dictat Talk → Comprova el dictat del VPS**. Pocket obre una sessió de transcripció de Talk i la tanca sense activar cap micròfon ni enviar àudio. La prova comprova el servei de dictat. Per comprovar la captura cal parlar després. Si no hi ha servei de transcripció, prova **Dictat d’Android** amb un mòbil compatible.
3. **Permís del rellotge.** Connecta i desbloqueja la Mica. Amb l’assistent triat, toca **Activa la veu en aquesta Mica**. El permís de micròfon del mòbil i el permís per a aquest rellotge es gestionen per separat. Revisa’ls en canviar de proveïdor.

Activa el [diagnòstic als dos dispositius](diagnostic.md), reprodueix el problema i marca l’error. L’informe indica si la pulsació ha arribat al micròfon, quina ruta ha fet servir i si hi ha hagut transcripció.
