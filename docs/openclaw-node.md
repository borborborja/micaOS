# Un sol node OpenClaw a la Mica

Amb **Mica Pocket 0.9.0-rc15.12** per a Android i **micaOS 0.9.0-rc15 · beta 12**, el rellotge conserva la seva identitat. Si tens el mòbil a prop, Pocket porta la connexió al teu servidor per Bluetooth o per la [Wi-Fi local autoritzada](connexions.md#pocket-a-la-wi-fi-de-casa). En perdre el mòbil, la Mica es pot connectar directament al mateix servidor per una Wi-Fi coneguda. No cal un ordinador de pont.

## Primera vinculació

1. [Actualitza Pocket i la Mica](pocket.md). Amb la beta 8, 9, 10 o 11, tria [OTA per Bluetooth](pocket-copies-ota.md). Amb una versió anterior, tria **Actualitza per USB** i mantén **Actualitza i conserva les dades**. Comprova **beta 12** a **Ajustos → Sistema** del rellotge.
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
| **Xat disponible** | Toca **Prova el xat**. Envia una pregunta escrita i espera la resposta abans de provar el dictat. |

El codi de recuperació correspon a `openclaw qr --limited --url wss://openclaw.example.org --setup-code-only`, amb el domini real del servidor. És privat i caduca. No enganxis la clau del gateway. Si el dispositiu o els permisos no coincideixen, cancel·la. No cal esborrar les dades, revocar el node ni oblidar el Bluetooth.

## Parla des del canell

Obre **Assistent**, mantén premuda la mascota i deixa-la anar quan acabis. El límit de cada pregunta és de 15 segons. Toca la capçalera per escollir **Veu** o **Text**. Triar text silencia la resposta. Si fas una pregunta de veu, caldrà transcriure l’àudio igualment.

- **Amb Bluetooth**, autoritza **Ajustos → Veu → Activa la veu en aquesta Mica** a Pocket. Per defecte el telèfon utilitza el reconeixement de veu local. Si el servei d’Android no admet àudio extern, pots activar **Transcriu la veu del canell amb OpenClaw** per enviar la pregunta al VPS i al servei de transcripció que hi hagis configurat. Per sentir les respostes cal una veu instal·lada a Android. Si la Mica et demana obrir Pocket, obre l’app i torna-ho a provar.
- **Amb Wi-Fi directe**, la Mica envia la pregunta a la transcripció de Talk del gateway i després fa una consulta de xat amb el text reconegut. Cal un servei de transcripció configurat al servidor. Si també hi ha síntesi de veu compatible, la Mica pot llegir un fragment de la resposta. Pots tocar **Llegeix** encara que la síntesi falli. Si no hi ha transcripció, utilitza **Escriu**.
- **Per a una conversa amb micròfon obert**, consulta [Realtime Talk amb Mica Pont](openclaw.md#openclaw-realtime). La connexió directa del node és per torns.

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

S’utilitzen els rols `node` i `operator` amb la mateixa identitat i només els permisos de xat `operator.read` i `operator.write`. La Mica només anuncia l’ordre remota `device.info` amb informació estàtica del model. L’agent pot disposar d’eines pròpies al servidor. Revisa’n els permisos i la retenció de l’historial. La conversa d’aquest node utilitza la sessió `agent:main:mica` per les dues vies. No comparteixis aquesta sessió entre usuaris.

Consulta la [guia del QR](https://docs.openclaw.ai/cli/qr), el [protocol de connexió](https://docs.openclaw.ai/gateway/protocol/handshake) i les [opcions de Talk](https://docs.openclaw.ai/nodes/talk). S’ha provat el protocol amb OpenClaw 2026.12.23 en un entorn aïllat, Android emulat i el firmware en QEMU.

## Si la Mica no recull la veu

Obre **Rellotge → Assistent i veu**. Pocket comprova la configuració actual sense enviar cap pregunta. Si el rellotge diu **Falta permís de veu**, toca **Llegeix** per recuperar les instruccions.

1. **Assistent.** Si veus **Sense enviament**, Pocket només resol ordres locals. Tria el proveïdor i prova el xat escrit. Si ja havies vinculat el node i el mòbil n’ha perdut la configuració, comprova si s’ofereix **Activa el node desat**. Revisa el domini i l’identificador abans d’acceptar.
2. **Dictat.** Amb el xat connectat, toca **Comprova el dictat del VPS**. Pocket demana una sessió de transcripció de [Talk](https://docs.openclaw.ai/nodes/talk) i la tanca sense activar cap micròfon ni enviar àudio. Això comprova si el servidor obre el servei. Per provar la captura cal parlar després. Si falta un proveïdor de transcripció, configura’l al VPS o utilitza el dictat local d’Android si el mòbil en disposa. Amb el node actiu pots triar **Transcriu la veu del canell amb OpenClaw** si vols que el VPS i el servei de transcripció configurat rebin l’àudio. El xat de text pot funcionar encara que el servidor no tingui transcripció de Talk.
3. **Permís del rellotge.** Connecta i desbloqueja la Mica. Amb l’assistent triat, toca **Activa la veu en aquesta Mica**. El permís de micròfon del mòbil i el permís per a aquest rellotge es gestionen per separat. Revisa’ls en canviar de proveïdor.

Activa el [diagnòstic als dos dispositius](diagnostic.md), reprodueix el problema i marca l’error. L’informe indica si la pulsació ha arribat al micròfon, quina ruta ha fet servir i si hi ha hagut transcripció.
