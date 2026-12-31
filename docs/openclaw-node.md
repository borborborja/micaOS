# Un sol node OpenClaw a la Mica

Amb **Mica Pocket 0.9.0-rc15.20** per a Android i **micaOS 0.9.0-rc15 · beta 20**, el rellotge conserva la seva identitat. Si tens el mòbil a prop, Pocket porta la connexió al teu servidor per Bluetooth o per la [Wi-Fi local autoritzada](connexions.md#pocket-a-la-wi-fi-de-casa). En perdre el mòbil, la Mica es pot connectar directament al mateix servidor per una Wi-Fi coneguda. No cal un ordinador de pont.

## Primera vinculació

1. [Actualitza Pocket i la Mica](pocket.md). Amb la beta 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 o 19, tria [OTA per Bluetooth](pocket-copies-ota.md). Amb una versió anterior, tria **Actualitza per USB** i mantén **Actualitza i conserva les dades**. Comprova **beta 20** a **Ajustos → Sistema** del rellotge.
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

Si el xat escrit ja funciona, conserva la vinculació. Actualitza Pocket i comprova **Ajustos → Sistema** al rellotge. El xat continu requereix la beta 19 o posterior. Per seleccionar els idiomes al canell cal la beta 20. Si ja hi figura, conserva el firmware. Per enviar un àudio com a missatge i rebre la resposta escrita, prova primer **Nota de veu**.

Amb el [mòbil bloquejat](pocket.md#parla-amb-la-mica-amb-el-mòbil-bloquejat) i **Sempre connectada** pots fer servir **Nota de veu**, **Realtime** i **Dictat Talk**. Pocket manté el perfil que has triat i rep l’àudio de la Mica. El **Dictat d’Android** necessita Pocket obert.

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
| **Nota de veu** | Per defecte el xat rep un WAV mono de 16 kHz. Amb **Whisper al mòbil**, Pocket envia només el text. | Resposta escrita. Si envies el WAV, el servidor ha de poder [interpretar fitxers d’àudio](https://docs.openclaw.ai/nodes/audio). No cal Realtime. |
| **Realtime** | El gateway obre una sessió de [Talk](https://docs.openclaw.ai/nodes/talk) amb el seu proveïdor Realtime. | Veu i transcripció quan el proveïdor les dona. Cal transport `gateway-relay` amb PCM de 24 kHz. El proveïdor pot consultar l’agent. |
| **Dictat Talk** | El servei de transcripció del gateway rep l’àudio i la pregunta escrita va al xat de l’agent. | Text i lectura opcional si hi ha síntesi disponible. Pots provar l’obertura del servei a Pocket sense gravar. |
| **Dictat d’Android** | El mòbil reconeix la veu en local. L’agent només rep text. | Cal Pocket, permís de micròfon i reconeixement local compatible amb àudio extern. Sense mòbil, la Mica et demana que el connectis o canviïs de mode. |

La nota de veu, Realtime i el dictat Talk funcionen per Pocket o directament per Wi-Fi. El servidor i els serveis que hi hagis configurat poden rebre i conservar àudio. El xat utilitza la sessió de l’agent seleccionat, per defecte `agent:main:mica`. Si ja envies àudios per Telegram, comprova que el mateix gateway també pugui transcriure adjunts del xat. Les opcions de cada canal poden diferir.

### Idiomes i transcripció

A [Idiomes de veu](pocket.md#idiomes-de-veu) pots fixar el català o afegir un segon idioma. La configuració de veu és independent de l’idioma de la pantalla.

| Via | Com s’aplica la tria |
|---|---|
| **Nota de veu → Transcripció · Whisper al mòbil** | Pocket escolta la gravació del canell i tria entre els idiomes configurats. Per enviar la pregunta escrita cal connexió amb el node. Si el dictat falla, Pocket atura la consulta i conserva la tria de transcripció local. |
| **Nota de veu → Transcripció · OpenClaw** | El xat rep el WAV i una indicació dels idiomes possibles per retornar la transcripció en la llengua original. La [transcripció dels fitxers adjunts](https://docs.openclaw.ai/nodes/audio) la controla el servidor. Si el seu motor força l’anglès, la indicació pot arribar massa tard. |
| **Dictat Talk**, **Realtime** o **Mica Pont** | S’envia l’idioma principal. El proveïdor determina quins idiomes admet. |
| **Dictat d’Android** | El canvi automàtic depèn de la versió d’Android, del reconeixedor i dels idiomes que tens instal·lats. |

**Quan la Mica es connecta directament per Wi-Fi sense Pocket**, en mode Nota de veu envia l’àudio al servidor encara que hagis triat Whisper al mòbil. Si necessites que el servidor rebi només text, comprova abans que Pocket està connectada i que hi diu **Transcripció · Whisper al mòbil**. Per tornar al servei d’OpenClaw, toca aquest botó i confirma **Envia l’àudio**.

El rellotge envia la pregunta quan deixes anar la mascota. A Realtime també és un torn amb inici i final. Per a una conversa amb micròfon obert, consulta [Realtime Talk amb Mica Pont](openclaw.md#openclaw-realtime). La tria **Veu** o **Text** de la capçalera regula la reproducció de la resposta. Les notes de veu sempre tornen en text.

Si es talla la connexió, comprova el xat abans de repetir una ordre. La Mica no reenvia la mateixa pregunta per un altre mode. Si apareix un error, consulta [què indiquen els registres](diagnostic.md#si-prems-la-mascota-i-no-et-sent).

## Agents i perfils

| Tria qui t’atén | Afegeix un agent | Assigna una mascota | Continua el xat |
|---|---|---|---|
| ![Tres perfils des de Pocket](previews/pocket-agents.png) | ![Llista d’agents del teu servidor](previews/pocket-agent-list.png) | ![Una mascota per perfil al Taller](previews/pocket-pets.png) | ![Xat amb les tasques en curs](previews/pocket-chat.png) |

1. Connecta i desbloqueja la Mica. Amb el node i el xat disponibles, obre **Xat → ⋯ → Agents i mascotes**. També pots tocar el nom del perfil actiu o anar a **Rellotge → Assistent i veu → Agents i mascotes**.
2. Toca **Afegeix un agent** o el nom que vols canviar. Pocket consulta el servidor i marca els agents que ja fas servir. Si n’hi ha més de sis, pots cercar-ne un pel nom o l’identificador. Si en falta algun, toca **Actualitza la llista**. Si el servidor restringeix la consulta, tria **Escriu l’identificador** i copia l’identificador que dona `openclaw agents list`.
3. Pots triar **Afegeix un tercer perfil** per tenir un tercer agent o un altre assistent. **Treu el perfil** retira del rellotge un perfil opcional. En canviar l’agent d’un perfil s’esborra l’historial d’aquell perfil al rellotge. La conversa del servidor es conserva.
4. Toca **Desa a la Mica** i espera la confirmació. Si vols posar-li una mascota ara, toca **Desa i tria la mascota** i confirma **Desa i continua**. Si ja havies desat els canvis, toca **Tria la mascota** o el nom de la mascota actual.
5. Al [Taller](taller.md#porta-la-al-canell), comprova el perfil seleccionat, tria una mascota i toca **Assigna**. Confirma la previsualització al canell. Pots canviar una mascota sense substituir les altres.

Per afegir un proveïdor diferent, desa primer els canvis i selecciona un agent d’OpenClaw. Al tercer perfil, sota **Un altre assistent amb Pocket**, tria el proveïdor que tinguis desat o toca **Configura un assistent**. Després de configurar-lo, toca **Desa com a perfil de Pocket** i confirma els perfils. Les claus d’aquest proveïdor es queden al mòbil i et caldrà tenir Pocket disponible per fer-lo servir.

### Canvia d’agent

A Pocket, toca una altra mascota a la capçalera del xat. Al rellotge, toca una mascota lateral a l’esfera o el nom de dalt dins del xat per passar al perfil següent. Espera la confirmació abans de parlar. La mascota del centre i el nom al costat del micròfon identifiquen qui t’atén. Cada agent d’OpenClaw té la seva sessió al servidor. Quan passes de Pocket a la Wi-Fi directa, fas servir el mateix node.

## Xat continu al canell

Des de la beta 19, el rellotge obre la conversa per defecte. Per triar la vista, obre **Assistent**, toca l’engranatge de dalt i tria **Xat continu → Fet**. Si tens seleccionat **Últim torn**, quan hi hagi missatges anteriors veuràs el botó **Xat** a dalt a l’esquerra. Toca’l per tornar al fil complet.

| Entra a l’assistent | Tria la vista | Recupera el fil | Continua parlant |
|---|---|---|---|
| ![Engranatge a la capçalera](previews/chat-entry.png) | ![Selector de vista](previews/chat-options.png) | ![Botó Xat al costat del nom](previews/chat-last.png) | ![Dues preguntes amb resposta](previews/chat-thread.png) |

1. A l’esfera, mantén premut el nom de la mascota. També pots obrir **Assistent** i mantenir premuda la mascota. Quan digui **Escoltant**, parla i deixa anar el dit.
2. El xat mostra l’espera o la tasca actual. Quan arriba la resposta, veuràs la teva pregunta a la dreta i el text de l’agent a l’esquerra. Si falta la transcripció, hi dirà **Nota de veu**.
3. Llisca pel fil per llegir. Les fletxes salten al principi i al final. Si sona la resposta, pots tocar **Atura la veu** i seguir llegint.
4. Toca **Parla** i després **Envia**, o mantén premut **Parla** fins que acabis la pregunta següent. El text de cada agent queda al seu fil.

| Mentre sona la resposta | Resposta llarga | Amb el teclat |
|---|---|---|
| ![Pregunta i resposta durant la veu](previews/chat-playback.png) | ![Llisca per continuar llegint](previews/chat-long.png) | ![Dues consultes escrites](previews/chat-written.png) |

També pots obrir **Ajustos → Node OpenClaw → Escriu** i enviar una pregunta amb el teclat. Veuràs la conversa del mateix perfil amb el botó **Escriu** a sota. La fletxa de dalt torna a la configuració del node.

Si veus **Llegeix** amb un avís de Pocket, obre’l per consultar què cal revisar. Aquests avisos no s’afegeixen al fil de l’agent. Si encara reps respostes soltes, comprova **Ajustos → Sistema → beta 20** al rellotge. [Actualitza’l des de Pocket](pocket-copies-ota.md) si cal.

## Escriu des del mòbil

A **Xat** veuràs els missatges seguits per defecte. El text pendent es queda al perfil original quan canvies d’agent. Pocket manté a la memòria fins a 24 torns per conversa. Pots tancar el teclat per llegir més missatges.

| Última pregunta i resposta | Xat continu |
|---|---|
| <img src="previews/pocket-chat-last.png" width="240" alt="L’última pregunta i el botó Mostra tot el xat"> | <img src="previews/pocket-chat-thread.png" width="240" alt="Les dues preguntes sobre el tren i les respostes al mateix fil"> |

Les captures fan servir el mateix exemple del tren per comparar les vistes. El mòbil i el rellotge mantenen historials locals independents.

- Per veure només l’últim torn, toca **⋯ → Vista · Xat continu → Última pregunta i resposta**. Toca **Mostra tot el xat** per recuperar els missatges anteriors.
- Amb el micròfon pots triar **Dicta i revisa el text** o **Parla i envia**. Amb el dictat, el text s’afegeix al final de l’esborrany.
- Toca la mascota d’una resposta i tria **Desa al diari** per conservar el text. **Esborra la conversa d’aquest perfil** esborra els missatges temporals d’aquest perfil a Pocket. Les còpies del canell i del servidor són independents.
- Si canvies l’orientació mentre esperes una resposta i s’interromp la consulta, comprova el xat al servidor abans de tornar a enviar l’ordre.

## Què està fent l’agent?

| Via Pocket | Wi-Fi directa | Vista compacta |
|---|---|---|
| ![Consultant una pàgina a través del mòbil](previews/chat-task-mobile.png) | ![Cercant al web sense el mòbil](previews/chat-task-direct.png) | ![Només l’última pregunta i resposta](previews/chat-last.png) |

Quan OpenClaw comunica una tasca del teu torn, la veuràs mentre esperes la resposta. Per exemple, **Cercant al web**, **Consultant una pàgina** o **Llegint un fitxer**. Al canell es mostra l’activitat en curs. A Pocket, toca **Activitat de l’agent** sota una resposta per veure les últimes vuit accions d’aquell torn si l’agent ha fet servir eines.

Això funciona amb els missatges de xat que passen pel node, incloses les notes de veu. Les versions i els permisos del servidor determinen quins esdeveniments arriben. Si el servidor no en comunica, veuràs l’espera habitual. Realtime i altres proveïdors poden no enviar aquests esdeveniments.

Les etiquetes descriuen el tipus d’acció. S’ometen les ordres, els paràmetres, els resultats interns i el raonament del model. L’activitat és temporal i queda fora del diari, les còpies i els registres.

## Historial al rellotge

| Primer agent | Segon agent | Dues preguntes | Historial |
|---|---|---|---|
| ![Mascota actual i accés al gat](previews/agent-main.png) | ![Gat actiu i accés a la Mica](previews/agent-gala.png) | ![Conversa amb el segon agent](previews/chat-second.png) | ![Vista, durada i esborrat del text](previews/chat-settings.png) |

A **Ajustos → Historial del xat**, toca **Vista · Xat continu** o **Vista · Últim torn** per alternar entre el xat continu i l’última pregunta amb la resposta. Aquesta opció és independent de la vista del mòbil i de quant temps conserves el text. Cada perfil mostra fins a vuit preguntes i respostes. Llisca per llegir-les o toca les fletxes per saltar al principi o al final.

En el mode **Nota de veu** amb transcripció al servidor, es demana la transcripció a l’agent juntament amb la resposta, en un sol enviament. Si no arriba la transcripció, hi veuràs **Nota de veu**. El text pot contenir errors de reconeixement.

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
