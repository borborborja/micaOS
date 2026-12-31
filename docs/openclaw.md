# Veu i OpenClaw

**Tens OpenClaw en un VPS i la Mica a mà?** Consulta [Un sol node amb Pocket i Wi-Fi](openclaw-node.md). Amb Pocket per Android i el firmware beta 8 pots escanejar el QR del servidor, parlar amb l’assistent i continuar pel Wi-Fi de la Mica sense tenir un ordinador de pont.

## Conversa amb Mica Pont

Per parlar amb la veu del teu OpenClaw, tria **OpenClaw · Realtime Talk** a Mica Pont. Pots mantenir el Bluetooth amb Pocket o connectar el rellotge per Wi-Fi sense el mòbil. En tots dos casos el pont s’ha d’estar executant en un ordinador accessible. [Configura Realtime](#openclaw-realtime).

La ruta **OpenClaw · agent amb veu local** s’ha provat de punta a punta amb el client C++ del rellotge executat al Mac i àudio de mostra. El rellotge obre una connexió TLS al pont. El pont transcriu l’àudio amb Whisper, detecta les ordres locals i envia les altres preguntes a la sessió d’OpenClaw que hagis triat. La resposta torna com a text i, si hi ha una veu disponible, com a àudio. El pont necessita un ordinador engegat. Si prefereixes portar només el telèfon, pots fer servir [Mica Pocket per Bluetooth](pocket.md).

![Panell de veu i prova local](previews/bridge.png)

## Prova-ho al navegador

Amb [Mica Web](mica-web.md) pots configurar el pont i parlar amb OpenClaw des de la Mica virtual. Si ja l’has obert, fes servir la pestanya **Veu** de la mateixa sessió. Amb el rellotge físic connectat per Bluetooth també pots fer preguntes des del canell amb **Parla des del canell** mentre la pestanya és visible. Per utilitzar el Wi-Fi de la placa, inclou l’enllaç amb el pont en el traspàs del perfil.

Amb **Agent d’OpenClaw amb dictat local** pots fer una pregunta sense activar l’àudio a **Veu → Escriu a la Mica**. Revisa la destinació i prem **Envia la pregunta**. S’utilitza la mateixa sessió privada de l’agent. A **Text i resum** d’una nota pots enviar un fragment seleccionat i revisat. En tots dos casos, l’agent conserva els permisos de la seva sessió. Les preguntes de veu amb **OpenClaw Realtime** segueixen el circuit d’àudio del proveïdor configurat.

## Abans d’obrir el pont

- Posa el rellotge i l’ordinador en una xarxa privada on es puguin veure. La placa necessita Wi-Fi de 2,4 GHz. Una xarxa de convidats pot impedir la comunicació entre dispositius.
- Ajusta l’hora del rellotge. La validació del certificat TLS necessita una data correcta. Tanca Òrbita i el panell web del rellotge. Per passar de Bluetooth a Wi-Fi, toca **Bluetooth · Veu** o **Bluetooth · Text** a l’assistent.
- L’ordinador rep l’àudio al port TCP `8765` per defecte. Si cal, limita l’entrada del tallafoc a la xarxa privada. Mantén el port tancat a internet. Reservar la IP de l’ordinador al router evita repetir l’enllaç quan canviï d’adreça.
- El panell de configuració només escolta a `127.0.0.1` en un port aleatori. La seva adreça inicial conté un secret de sessió. No comparteixis l’URL ni la sortida del terminal.

## Engega i prova el pont sense claus

1. Obre `Pont/Inicia-el-pont.command` al Mac o `Pont/Inicia-el-pont.cmd` a Windows. A Linux executa `bash Pont/Inicia-el-pont.command`. Deixa oberta la finestra del terminal.
2. En un Mac amb xip Apple, el paquet complet inclou el pont, `mica-whisper` i `ggml-large-v3-turbo-q5_0.bin`. Els executables locals tenen signatura ad hoc i no estan notaritzats. Si macOS no els autoritza, verifica l’origen i les empremtes o [compila el projecte](desenvolupament.md). No cal desactivar les proteccions del sistema.
3. En altres sistemes, l’iniciador necessita Python amb `venv` i connexió per preparar les dependències la primera vegada. Es recomana Python 3.12. Per a veu local instal·la [whisper.cpp](https://github.com/ggml-org/whisper.cpp) amb `whisper-cli` i [FFmpeg](https://ffmpeg.org/) al PATH. A **Dictat local** pots baixar el model multilingüe si falta. L’eina comprova l’empremta abans d’acceptar-lo.
4. Escull **Ordres de veu · sense compte**. En un Mac amb una veu instal·lada pots obrir **Prova la veu i el dictat**. Tria l’idioma i prem **Fes la prova**. Es genera i es transcriu una frase de mostra a l’ordinador. Pots reproduir-la. La prova no envia res al rellotge ni obre el micròfon.
5. Comprova la IP local i prem **Inicia el pont**. Quan hi digui **Pont de veu actiu**, segueix l’apartat següent. Aquest estat confirma que el servei escolta. Per validar la veu real, fes una pregunta al rellotge.

A **Dictat local amb Whisper** tens tres opcions multilingües. **Large v3 Turbo · Q5** és el model que s’inclou al paquet complet. Ocupa uns 574 MB. **Small · Q5** ocupa uns 190 MB i **Base** uns 148 MB. El pont només baixa el model que triïs i comprova la mida i l’empremta. Si fas servir el paquet lleuger, descarrega’l abans de voler treballar sense xarxa. El reconeixement de veu pot equivocar-se amb noms propis o hores. Revisa les propostes abans de confirmar.

La veu de macOS es tria segons l’idioma. Pots escriure’n el nom o `-` per rebre només text. Si no hi ha veu disponible, consulta les instal·lades amb `say -v '?'`. La ruta de terminal també permet configurar Piper. **Realtime Talk** rep la veu del proveïdor i pot funcionar sense les eines locals de dictat.

## Vincula el rellotge

**Per USB.** Al panell, prem **Continua per USB**. El navegador obre la configuració amb un permís d’un sol ús de 70 segons. Si no és Chrome o Edge per a ordinador, fes servir l’alternativa del JSON. Desbloqueja la placa, introdueix la xarxa si encara no l’has desada, prem **Enllaça el pont** i tria el port. No cal tornar a instal·lar el firmware.

**Amb un fitxer privat.** Prem **Descarrega el JSON privat**. A `Installa-micaOS.html`, obre **Configura → OpenClaw i altres assistents** i tria el fitxer. També pots importar-lo des del panell web temporal del rellotge. Després de confirmar, elimina la còpia del fitxer de descàrregues. Conté un accés al pont. La clau de l’agent o del proveïdor queda a l’ordinador.

**Al rellotge.** A l’esfera de la Mica, toca el botó del micròfon amb el seu nom. També pots obrir **Apps → Assistent**. Amb l’assistent aturat, toca el nom del mode per canviar entre **Prem per parlar** i **Conversa en directe**. Toca **Truca**, comprova el nom de la xarxa i confirma amb **Usa el Wi-Fi**. En el primer mode, mantén premuda la Mica o BOOT i deixa anar per enviar la frase. En directe, un toc al personatge silencia el micròfon o interromp la resposta. Des de la beta 19, quan el pont envia el text complet, el rellotge l’afegeix al xat de la trucada. En mans lliures, **Micro actiu** indica que el micròfon continua obert. Toca **Silencia** per llegir amb el micròfon apagat. Per acabar, toca la **X** del xat, **Penja** o surt de l’aplicació. El fil temporal del pont desapareix quan acaba la trucada.

Les intervencions per polsació duren fins a 22 segons per Wi-Fi i 15 per Bluetooth. Una trucada Wi-Fi es tanca al cap de 30 minuts. Els subtítols per fragments segueixen aproximadament la durada de l’àudio. La Mica mostra fins a vuit torns amb l’extracte de la pregunta rebut del pont i fins a 1.840 bytes per resposta.

| Consulta | Text al xat | Pregunta següent |
|:---:|:---:|:---:|
| ![Pregunta](previews/agent.png) | ![Lectura mentre sona la veu](previews/chat-bridge.png) | ![Continuació de la trucada](previews/chat-bridge-next.png) |

## OpenClaw Realtime

1. A OpenClaw, configura un [proveïdor de Talk](https://docs.openclaw.ai/nodes/talk) amb el mode `realtime` i el transport `gateway-relay`. Cal àudio PCM16 de 24 kHz. El proveïdor ha de retornar la transcripció de l’assistent perquè funcioni la resposta escrita. Les claus d’aquest servei es configuren a OpenClaw.
2. A Mica Pont, tria **OpenClaw · Realtime Talk**. Escriu l’adreça de l’ordinador que el rellotge i el mòbil puguin veure, el port, la passarel·la i una sessió com `agent:main:mica`. L’adreça local habitual de la passarel·la és `ws://127.0.0.1:18789`. Si és remota, fes servir `wss://`. Posa el token inicial quan el pont encara no tingui identitat pròpia.
3. Prem **Consulta les veus d’OpenClaw** per veure què anuncia el Gateway. Si demana aprovació, comprova la petició a **Dispositius** o amb `openclaw devices list`. Aprova només l’identificador del pont amb els permisos `operator.talk` i `operator.read`. Repeteix la consulta. El catàleg és orientatiu. La comprovació definitiva es fa en obrir una conversa.
4. Si deixes el proveïdor, el model i la veu en blanc, es faran servir els ajustos del Gateway. A **Agent i detecció de veu** pots limitar-lo a **Només conversa** o permetre que consulti l’agent. La pausa de final de frase pot ser de 200 a 2.000 ms. Si el soroll activa el micròfon, prova d’apujar el llindar. Alguns proveïdors gestionen aquests valors internament.
5. Prem **Inicia el pont** i vincula el rellotge per USB o el telèfon amb la invitació d’un sol ús. A l’assistent, amb la trucada aturada, toca la pastilla superior per triar **Veu** o **Text**. A **Veu**, la reproducció és la del proveïdor de Realtime. A **Text**, el pont només retorna la transcripció. El proveïdor pot continuar generant àudio i facturant-ne l’ús. L’entrada és de veu en tots dos modes.
6. Sense mòbil, tria **Wi-Fi sense mòbil** o **Canvia a Wi-Fi**. Si falta la xarxa, desa-la per USB o al panell de la Mica. L’avís indica la xarxa i el consum més alt de bateria. Bluetooth es pausa mentre parles. En penjar, es tanca la Wi-Fi de la conversa i es torna a anunciar la Mica si Bluetooth estava activat. El telèfon ha de tornar a connectar-s’hi. Les alarmes programades al rellotge continuen disponibles.

| Assistent | Resposta i micròfon | Abans de connectar |
|:---:|:---:|:---:|
| ![Assistent per Wi-Fi](previews/assistant.png) | ![Veu o text](previews/voice-settings.png) | ![Avís de bateria](previews/voice-wifi.png) |

El pont utilitza [les crides oficials de Talk](https://docs.openclaw.ai/gateway/protocol/rpc-talk-config-and-agents) per consultar el catàleg, obrir la sessió, transmetre la veu i rebre els esdeveniments. Amb Wi-Fi, el micròfon transmet en directe. Amb Pocket, el telèfon envia un torn quan deixes anar la mascota. Per evitar executar dues vegades la mateixa ordre, Pocket i el pont no tornen a interpretar la transcripció de Realtime com una ordre local. Les eines i les aprovacions les gestiona OpenClaw. Acabar la conversa o interrompre l’àudio no desfà una acció que l’agent ja hagi acceptat.

El rellotge reintenta l’associació a la xarxa i la connexió TLS un cop abans de transmetre una pregunta. El pont només reintenta obrir el sòcol del Gateway abans d’autenticar-se, i pot repetir la consulta de lectura del catàleg mentre s’inicialitza. Un cop enviada la veu, micaOS no la reenvia. Si el servei deixa de respondre, es mostra l’error. **Comprova la sessió a OpenClaw abans de repetir una acció.**

### Amb el rellotge connectat al telèfon

Pots fer servir el mateix agent mantenint l’enllaç Bluetooth del mòbil. Al pont, amb **OpenClaw · Realtime Talk**, **OpenClaw · agent amb veu local**, **Ollama** o **Apple Intelligence**, obre **Enllaça el telèfon amb Mica Pocket**. Confirma la invitació només si vols substituir l’accés d’un altre telèfon del mateix perfil. La invitació `mica-pocket.json` caduca als deu minuts. A Pocket importa-la a **Ajustos → Vincula el pont** i comprova l’empremta que tens davant. [Passos i captures del mòbil](pocket.md).

En els perfils amb dictat local, el telèfon pot demanar el dictat de la pregunta del canell a Whisper del pont. Cal activar-ho expressament. Les ordres locals les interpreta Pocket. L’accés del telèfon permet consultar el mateix model i, en el cas d’OpenClaw, la mateixa sessió d’agent. Mantén l’ordinador engegat i accessible per la xarxa privada. L’adreça `127.0.0.1` només funciona al mateix ordinador.

Si ja tenies un perfil de la candidata anterior, el panell pot oferir **Canvia el certificat**. Fes-ho des d’un ordinador de confiança, reinicia el servei i torna a enllaçar la Mica i Pocket amb la nova identitat. Les notes del perfil es conserven. Els certificats nous del servei es renoven amb la mateixa autoritat local.

## Configura un agent d’OpenClaw

1. Comprova la passarel·la amb `openclaw gateway status`. Crea o tria un agent amb les eines mínimes necessàries. Recomanem una sessió separada per al rellotge. Un nom de sessió diferent separa el fil de conversa, però no redueix els permisos de l’agent.
2. Al panell tria **OpenClaw · agent amb veu local**. Si s’executa a la mateixa màquina, utilitza `ws://127.0.0.1:18789`. Per a una passarel·la remota utilitza `wss://` amb un certificat de confiança. La sessió té forma `agent:main:mica`. Substitueix `main` per l’identificador de l’agent, si és diferent.
3. Introdueix el token inicial al camp de contrasenya del pont i prem **Inicia el pont**. El pont negocia una identitat signada. Si demana aprovació, comprova-la a la passarel·la abans de continuar.

```sh
openclaw devices list
openclaw devices approve ID_DE_LA_PETICIO
```

4. Compara l’identificador del dispositiu, l’hora i els permisos de la petició amb els del pont. Aprova només la petició reconeguda. Torna a prémer **Inicia el pont**. Un cop la passarel·la hagi lliurat el token propi del dispositiu, el pont el pot reutilitzar sense conservar el token inicial al formulari.
5. Fes l’enllaç USB per al perfil escollit. Per comprovar que funciona tot el circuit, pregunta «Quant fan dos més dos?». El bon resultat inclou la transcripció, la consulta a l’agent i la resposta a la pantalla o per l’altaveu.
6. Si vols revocar l’accés d’aquest dispositiu, consulta `openclaw devices list` i fes servir `openclaw devices revoke --device ID_DEL_DISPOSITIU --role operator` a la passarel·la correcta. Al rellotge, a **Panell web**, activa **Desvincula el pont** i desa els ajustos.

El pont d’agent demana `operator.read` i `operator.write`. Fa servir `chat.send` amb `deliver=false`, correlaciona sessió i torn i intenta `chat.abort` quan interromps. Una interrupció no desfà cap acció ja executada. Configura les polítiques d’eines i els permisos a OpenClaw. La confirmació tàctil de micaOS cobreix les ordres locals de la taula següent. Les eines remotes segueixen la política de l’agent.

Consulta la [gestió de dispositius](https://docs.openclaw.ai/cli/devices), la [vinculació signada](https://docs.openclaw.ai/gateway/protocol/handshake) i les [operacions de sessió](https://docs.openclaw.ai/gateway/protocol/rpc-session-control).

## Altres motors

| Motor | Dades i requisits |
|---|---|
| OpenClaw · Realtime Talk | Configura un proveïdor de veu amb transport de passarel·la `gateway-relay` a [Talk](https://docs.openclaw.ai/nodes/talk). Demana `operator.talk` i `operator.read`. Necessita àudio PCM mono de 24 kHz. El proveïdor pot rebre l’àudio i fer consultes a l’agent. Les ordres locals del pont de dictat no s’interposen en aquest mode. |
| Ollama · local | Obre [Ollama](https://ollama.com/). L’adreça habitual és `http://127.0.0.1:11434/v1/chat/completions`. Prem **Cerca models instal·lats**. Si falta un model, el panell permet una [descàrrega explícita](https://docs.ollama.com/api/pull) de [Qwen3 4B Instruct](https://ollama.com/library/qwen3:4b-instruct), d’uns 2,5 GB. Tria un model amb pesos locals. Per restringir també el servei, consulta [el mode local d’Ollama](https://docs.ollama.com/faq). |
| Apple Intelligence | macOS 26 o posterior amb Apple Intelligence activada, model disponible i idioma admès. La disponibilitat depèn del maquinari, el sistema i la regió. |
| OpenAI, OpenRouter, Anthropic | Indica model i clau pròpia. La veu es transcriu al pont. El text de la pregunta i el context autoritzat van al proveïdor. |
| Servidor compatible | Adreça HTTPS completa de Chat Completions, identificador del model i clau si cal. L’HTTP sense TLS només s’accepta a la interfície local de l’ordinador. |
| OpenClaw · Chat Completions | Alternativa si actives expressament [l’API HTTP d’OpenClaw](https://docs.openclaw.ai/gateway/openai-http-api). El token compartit pot atorgar permisos de propietari. Mantén aquest accés privat. Per al rellotge és preferible l’agent amb vinculació revocable. |

En canviar de motor, destinació, IP, sessió o model al panell, torna a enllaçar el rellotge. Cada combinació disposa del seu estat i llibreta. En el mode de terminal, utilitza un directori d’estat diferent per perfil.

## Ordres locals

En el pont amb dictat o en Pocket, les frases reconegudes es resolen abans de consultar el model. Els exemples corresponen al català. També hi ha regles per al castellà, anglès i italià. Les preguntes que no coincideixen poden arribar al model seleccionat. **Ordres de veu** permet provar-les sense cap model de conversa.

| Prova de dir… | Què passa |
|---|---|
| «Afegeix llet a la llista de la compra» | Confirma el contingut abans de desar. «Què hi ha a la llista de la compra?» llegeix la llista. |
| «Recorda’m trucar a l’Anna» | Ho desa a la llista de recordatoris, sense hora ni alarma. |
| «Recorda’m d’aquí a cinc minuts treure el pastís del forn» | Programa l’avís al rellotge després de confirmar. També pots dir la durada al final. L’avís es gestiona des de **Rellotges**. |
| «Posa un temporitzador de quinze minuts» | Pregunta abans d’iniciar o substituir el temporitzador. |
| «Desperta’m a dos quarts de nou» | Una sola alarma per a la pròxima vegada que siguin les 08.30. Comparteix els sis espais dels avisos locals. |
| «Desperta’m cada dia a les 6.45» | Configura l’alarma diària. «Desactiva l’alarma diària» la desactiva després de confirmar. |
| «Quina bateria em queda?» | El rellotge respon amb la dada actual. També pots preguntar per l’hora, el dia i la previsió si està actualitzada. |
| «Busca a les meves notes la biblioteca» | Cerca local de text entre les transcripcions autoritzades. |
| «Recorda que m’agrada la música» | Desa el record al dispositiu que fa de pont. L’ús al model requereix permís explícit. |
| «Apunta al diari un dia fantàstic» | Afegeix una entrada amb data. |
| «Crea una cita per demà a les deu» | Prepara un esborrany. Revisa títol, data i hora abans d’afegir-lo al calendari o d’importar l’ICS. |
| «Què tinc avui?», «Què tinc ara mateix?» o «Quina és la pròxima cita?» | Consulta l’agenda sincronitzada a Pocket. El pont de sobretaula sense agenda indica que cal fer servir Pocket. |

Les escriptures locals des del rellotge requereixen confirmar l’oferta que hi veus. Caduquen als 45 segons. La resposta d’un model no s’interpreta com una ordre local. Al pont, obre la llibreta del perfil per veure, modificar o eliminar contingut. La llista d’avisos amb hora és al rellotge.

![Alarma puntual, alarma diària i confirmació al rellotge](previews/alarm-demo.png)

### Cites amb dia i hora

«Afegeix un acte per demà a dos quarts de nou, Reunió amb la Júlia» prepara el títol, la data de demà i les 08:30 en l’horari local. També pots dir avui, demà passat, un dia de la setmana o una data de la forma `2026-12-29`. Amb un dia de la setmana s’escull la pròxima ocurrència, d’un a set dies en el futur. Si no hi ha una data i una hora futures clares, es conserva el text per completar-lo manualment. Revisa l’hora del pont, especialment quan canviï l’horari d’estiu.

Accepta la proposta al canell, obre l’apartat del calendari del pont i selecciona l’**Esborrany**. Comprova l’inici i el títol abans de baixar l’ICS. Importa’l una vegada al calendari que triïs. Si has fet la petició per Bluetooth, obre [l’esborrany de Pocket](pocket.md) al dispositiu enllaçat.

### Dissenya una mascota amb el model

Després de vincular Pocket al pont, obre **Rellotge → Taller → Mascotes** i escriu la descripció. Prem **Amb IA** per enviar la proposta al model. El text es pot conservar a la sessió de l’agent segons la configuració del servidor. Per crear-la sense enviar res, utilitza **Crea-la en local**. La [guia del taller](taller.md) explica com retocar-la i passar-la al rellotge.

## Notes de veu i transcripcions

1. Obre **Panell web → Notes** a la Mica i descarrega l’Ogg o el WAV. Surt de la xarxa temporal. Al pont de l’ordinador inicia un perfil amb dictat local i obre **Notes de veu i transcripcions**.
2. Tria el fitxer, selecciona l’idioma i prem **Importa i transcriu**. Es pot importar text, Ogg de micaOS o WAV PCM de 16 bits de fins a 400 MiB. El pont processa l’àudio a l’ordinador i l’elimina de la seva carpeta temporal en acabar. Pots cancel·lar el procés. Si recarregues la pàgina durant el dictat, torna al mateix perfil i prem **Recupera el dictat** abans que passin quinze minuts des que s’ha acabat.
3. Revisa el text i el títol. Marca **Inclou la nota en les cerques per veu** només a les que vulguis consultar i prem **Desa la nota**. A **Prova la cerca local**, introdueix una paraula del text. Per exemple, si apareix «biblioteca», també podràs dir al canell «Busca a les meves notes la biblioteca».
4. El pont retorna un fragment literal de la millor coincidència. El pots corregir, exportar com a TXT o retirar de les cerques obrint la nota original. No s’incorpora el text d’aquesta cerca a la conversa amb el model. Per resumir i combinar notes amb IA, obre-les a [Mica Pocket](pocket.md).

| Dictat local a l’ordinador | Fragment de la nota a Pocket |
|---|---|
| ![Transcripció de mostra al panell](previews/bridge-note.png) | ![Text amb accés a la nota local al telèfon](previews/phone-lookup-answer.png) |

## Terminal opcional

Des de la carpeta `Pont` del paquet o `tools/openclaw` del repositori. Crea l’entorn una vegada. L’exemple és per a macOS i Linux, amb una passarel·la local. Substitueix la IP de mostra per la de l’ordinador.

```sh
python3 -m venv "$HOME/.micaos/cli"
. "$HOME/.micaos/cli/bin/activate"
python -m pip install --require-hashes -r requirements.lock
STATE="$HOME/.micaos/agent-rellotge"
python bridge.py --state "$STATE" init --host 192.168.1.40
python bridge.py --state "$STATE" export --out mica-private.json
```

Per a l’alta, prepara `OPENCLAW_GATEWAY_TOKEN` amb el gestor de secrets del sistema. Evita posar-ne el valor a la línia d’ordres o dins un perfil. Executa la comprovació i aprova la petició si la passarel·la ho demana.

```sh
python bridge.py --state "$STATE" check --agent --gateway-url ws://127.0.0.1:18789
```

Un cop vinculat amb un token propi, elimina la variable inicial. Crea un fitxer `agent.json` al costat del model de dictat. Les rutes relatives es resolen a partir de la ubicació del perfil.

```json
{
  "provider": "agent",
  "whisper": "ggml-large-v3-turbo-q5_0.bin",
  "tts": "say",
  "threshold": 350,
  "silenceMs": 820
}
```

```sh
unset OPENCLAW_GATEWAY_TOKEN
python bridge.py --state "$STATE" serve --bind 192.168.1.40 --port 8765 \
  --gateway-url ws://127.0.0.1:18789 --session agent:main:mica --pipeline agent.json
```

L’execució des del codi font necessita els executables de veu al PATH. A Linux, tria `"tts":"none"` per a text, o `"tts":"piper"` amb `"piper":"/ruta/veu.onnx"`, l’executable Piper i FFmpeg. Per a **Realtime Talk**, crea un altre estat amb `init`, fes `check` sense `--agent` i `serve` sense `--pipeline`. Per a un servei HTTP, la clau s’injecta al procés amb `MICA_CHAT_KEY`.

## Si falla

| Missatge o símptoma | Què cal comprovar |
|---|---|
| No apareix la placa | Tanca monitors sèrie, surt de Bluetooth i del panell de la placa, desbloqueja-la i torna a seleccionar el port. |
| Enllaç caducat | Des del pont actiu prem **Continua per USB** una altra vegada. |
| Sense transcripció | Tria **Veu** o un proveïdor de Realtime amb transcripció de sortida. |
| Massa consultes | Espera i comprova les quotes del proveïdor. |
| Temps d’espera esgotat | Revisa la conversa al Gateway. No donis per fet que l’agent s’ha aturat. |
| Sense connexió TLS | Revisa data, IP del pont, certificat, port i aïllament Wi-Fi. Si has canviat el perfil, torna’l a enllaçar. |
| Falta aprovació | Confirma l’identificador a la passarel·la correcta, aprova la petició i repeteix l’inici. |
| Hi ha text però no veu | Comprova el volum, la veu instal·lada i la prova del panell. Si ets a Pocket, revisa el sintetitzador local de l’idioma. |
| La Mica respon en un altre idioma | Comprova l’idioma del rellotge, el model de dictat, la veu i les instruccions que té l’agent. |

Per aturar el servei utilitza **Atura el pont** o Ctrl+C al terminal que l’ha iniciat. Tancar la pestanya no necessàriament atura el servei.
