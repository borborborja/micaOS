# Mica Web

**Obre Mica Web.app al Mac.** S’obrirà una pestanya de Chrome amb una Mica que pots tocar, configurar i connectar als teus serveis. Pots començar sense tenir la placa. Quan t’arribi, instal·la-hi micaOS per USB i copia-hi la configuració per Bluetooth o pel mateix cable.

![Mica Web al Mac, amb l’esfera interactiva i els accessos a Veu, Casa, Taller i Ajustos](previews/mica-web.png)

## Abans de començar

- En un Mac amb Apple Silicon i macOS 14 o posterior, descomprimeix el paquet i obre `Mica Web.app`. La compilació local té signatura ad hoc i està pendent de notarització. Fes servir només una còpia de procedència verificada.
- A la barra de menús del Mac, **Mica → Obre Mica Web** recupera la pàgina si l’has tancada. **Atura el pont i surt** tanca el servei local. Desa primer els canvis. Si tens el paquet complet, deixa l’app al costat de la carpeta `Pont` per aprofitar el model de dictat inclòs.
- El paquet complet i el lleuger també tenen `Obre-Mica-Web.command` per al Mac o Bash a Linux, i `Obre-Mica-Web.cmd` per a Windows. Fora del Mac amb xip Apple, cal Python amb `venv` i connexió per preparar les dependències la primera vegada. Deixa oberta la finestra del terminal.
- El servei escolta a `127.0.0.1` en un port temporal. La primera adreça porta una clau de sessió que la pàgina retira en obrir-se. No la comparteixis. Si caduca, torna a obrir la pàgina des de l’app. Obre **Mica Web** des de l’ordinador on vols utilitzar el micròfon, el Bluetooth o l’USB.
- `Prova-micaOS.html` és la demostració amb exemples ficticis. `Pont/Mica-Web.html` és un recurs de l’aplicació i necessita el servei local.

## Prova el rellotge virtual

Arrossega el ratolí pels costats de l’esfera per canviar-la i llisca des de baix per veure les apps. També pots utilitzar els botons de sota. Si la Mica es bloqueja, mantén premut **PWR**. **Reinicia** torna a engegar la Mica virtual amb la mateixa configuració aplicada.

A **Ajustos**, tria el nom, el personatge, l’esfera, la zona horària, el so i l’alarma diària. Prem **Aplica al rellotge virtual**. A **Taller → Virtual** pots [instal·lar i retirar apps o crear una mascota](taller.md). Revisa el codi i accepta el canvi a l’esfera. La col·lecció de dissenys es conserva amb el perfil.

El navegador executa el codi de les pantalles, els gestos i les miniapps de micaOS compilat a WebAssembly. El Mac aporta la xarxa, el micròfon, el so i el rellotge. La pantalla física, la bateria, els sensors, les ràdios i els botons són simulats. La gravadora de la placa, el seu punt d’accés i la recepció de notificacions del telèfon requereixen maquinari. Mantén la pestanya visible per provar els avisos. Per despertar-te, utilitza una alarma ja verificada.

## Crea una esfera o una app

Llisca avall sobre l’esfera o toca **Dreceres i avisos**. Obre la llanterna, regula la brillantor o prova les tres dreceres del botó. A **Ajustos → Pantalla i so → Gestos de l’esfera** pots canviar què passa quan llisques amunt o avall. Els gestos es guarden al perfil i es poden transferir al rellotge. També pots canviar-los directament a **Menú** del Taller físic per Bluetooth. [Guia dels accessos ràpids](gestos.md).

Prem **Crea esferes i apps** o **Taller → Crea**. Prova les set plantilles, edita la paleta i tria **Edita les capes** per situar cada peça amb el ratolí o el dit. Prova també la vista de repòs. A les apps, els tocs de prova tenen el seu propi estat. Exporta la font `.micaface` o `.micaapp` abans de canviar de destí. El perfil conserva els programes instal·lats. [Manual MICA2, esquemes i exemples](mica2.md).

![Quatre plantilles d’esfera interpretades al navegador](previews/esferes-mica2.png)

A **Ajustos → Botó BOOT · dreceres** assigna dos clics, tres clics i la pulsació llarga. Aplica els canvis i prem el botó virtual per provar-los. Per actualitzar només aquestes dreceres al canell, connecta el rellotge i obre **Bluetooth → Botó BOOT**. Comprova al rellotge cada petició abans d’acceptar-la. [Veu, dreceres i prioritats](boto.md).

## Parla amb el teu OpenClaw

1. A **Veu**, tria **OpenClaw Realtime**. Prem **Utilitza l’OpenClaw d’aquest Mac** i comprova l’adreça. L’app pot llegir la passarel·la local o remota i el token configurat a `~/.openclaw/openclaw.json`. El token detectat queda dins del pont. Si la detecció falla, escriu l’adreça i el token inicial als camps de la pàgina. Utilitza `wss://` per a un servidor remot.
2. Deixa el pont a **Només Mac** per fer les proves. Pots triar la sessió, el proveïdor, el model, la veu i la pausa. **Consulta les veus disponibles** llegeix el catàleg d’OpenClaw. Si deixes els camps en blanc s’aplica la configuració del servei.
3. Prem **Connecta OpenClaw**. Si et demana una autorització, comprova la petició de micaOS al teu OpenClaw i aprova només l’equip que reconeguis. Torna a prémer **Connecta**. La [guia del pont](openclaw.md) explica l’aparellament i el motor alternatiu amb dictat local.
4. Escull **Veu i text** o **Només text**. Prem **Parla amb la Mica**, permet l’accés al micròfon al navegador i a macOS i fes una pregunta curta. Prem **Envia**. També pots mantenir premuda la mascota a la pantalla de l’assistent i deixar-la anar per enviar.
5. Cada captura del Mac dura com a màxim 25 segons. **Atura** interromp el torn. Pots esborrar els subtítols del navegador. La retenció de la sessió d’OpenClaw i del proveïdor depèn dels seus ajustos. La sortida només de text també envia l’àudio de la pregunta al proveïdor Realtime.

Si vols que la placa arribi al pont directament per Wi-Fi, atura el pont a **Veu** i obre **Pont local i xarxa del rellotge → Utilitza la IP de xarxa**. Comprova l’adreça privada del Mac, inicia el pont de nou i selecciona’n l’enllaç durant el traspàs. Aquesta modalitat necessita el Mac despert i el port TLS accessible des de la xarxa de confiança. Amb la Mica virtual o el micròfon del rellotge per Bluetooth n’hi ha prou amb **Només Mac**.

## Afegeix Home Assistant i les càmeres

1. A **Casa**, escriu l’URL base del servidor, preferentment HTTPS. A Home Assistant, des d’un usuari dedicat amb els permisos mínims, obre el perfil i crea un [testimoni d’accés de llarga durada](https://developers.home-assistant.io/docs/auth_api/#long-lived-access-token). Enganxa’l només al camp de Mica Web. Amb una autoritat privada pots afegir el certificat CA en format PEM.
2. Prem **Cerca les entitats**. Filtra per nom, identificador o **Només càmeres**. Afegeix fins a sis entitats i ordena-les. Les ordres d’encesa i apagada són opcionals. Marca **Mostra el giny** per obrir Casa lliscant des de l’esfera.
3. Prem **Desa Casa** i confirma el codi a l’esfera virtual. Si havies tret Casa, també hauràs de confirmar la instal·lació. Prem **Actualitza** o **Mira** a l’esfera i accepta la connexió. Mica Web fa servir la xarxa del Mac, fins i tot si ja has preparat un altre Wi-Fi per a la placa.
4. **Cada ordre confirmada pot canviar l’estat real de casa teva.** Comença amb un sensor o un llum de prova. Abans d’encendre o apagar, es torna a llegir l’estat. Una ordre amb resultat desconegut no es repeteix automàticament.
5. La càmera s’obre a demanda durant un màxim de 45 segons. La Mica prova MJPEG i pot passar a captures JPEG cada tres segons. Toca la imatge per ampliar-la i **Atura** per tancar-la. La vista també es tanca quan amagues la pestanya. Per a càmeres d’alta resolució prepara un flux secundari de 320 × 240 o tria **Utilitza només captures JPEG**. Consulta els [formats i límits de Casa](casa.md).

L’opció HTTP requereix una IPv4 privada i autorització explícita. Tant el testimoni com les imatges viatgen sense xifrar en aquest tram. En una altra xarxa, la mateixa IP pot correspondre a un equip diferent. Prioritza HTTPS. A la placa, Casa es connecta per Wi-Fi directament a Home Assistant i pot funcionar sense el telèfon i amb el Mac apagat.

## Desa la teva Mica

Prem **Desa el perfil** i introdueix dues vegades una contrasenya de com a mínim deu caràcters. Conserva-la en un lloc segur. Els canvis aplicats es desaran automàticament en aquesta pestanya. A **El meu perfil → Exporta una còpia** obtindràs un fitxer `.micaweb` xifrat. Amb **Importa una còpia** pots dur-lo a un altre Mac. Revisa les adreces que mostra abans de confirmar.

- El fitxer local és `~/.micaos/panel/rellotge.micaweb`. S’hi inclouen les preferències, la xarxa de la placa, les esferes instal·lades, les dreceres de BOOT, les apps amb el seu estat virtual, el menú, Casa amb el testimoni, les mascotes i les opcions de veu. El navegador utilitza AES-GCM de 256 bits i PBKDF2 amb SHA-256, 600.000 iteracions i sal aleatòria. La contrasenya és necessària per recuperar la còpia.
- En obrir un perfil de la RC6 es conserva el doble clic. El triple pren el valor **Menú d’apps** i la pulsació llarga, **No molestis**. Conserva una còpia del perfil anterior si preveus tornar-hi. El perfil actualitzat utilitza més places. Per continuar editant els dissenys, exporta també el fitxer font `.micaface` o `.micaapp` des de **Crea**.
- El perfil exclou les fotos originals, les imatges de càmera, les converses, l’àudio i la clau d’OpenClaw. La mascota creada a partir d’una foto pot conservar-ne els colors. El pont manté la seva pròpia configuració i identitat d’aparellament per separat. En un altre Mac caldrà vincular-lo.
- Si el fitxer queda truncat o és il·legible, tria **Recupera el perfil → Importa una còpia**. En validar la contrasenya i confirmar la importació, es conserva el fitxer malmès al mateix directori amb el nom `rellotge-malmes-….bak`. Si has perdut la contrasenya, necessitaràs una altra còpia amb una contrasenya que recordis.
- Abans de sortir, aplica els canvis d’Ajustos i desa Casa. Si dues finestres modifiquen el mateix perfil, exporta la versió en conflicte abans de recarregar. **Bloqueja** neteja aquesta pestanya. Tanca també les altres pestanyes i atura el pont si comparteixes l’ordinador.
- El xifrat protegeix el fitxer del Mac. La Mica rep els camps seleccionats en el format del firmware. Protegeix físicament el rellotge i les còpies de la flaix. Consulta [Dades i privacitat](privacitat.md).

## Quan arribi la Waveshare

1. Comprova que és la **ESP32-S3 Touch AMOLED 1.75C**. Des de **USB → Obre l’instal·lador**, [fes una còpia dels 32 MiB i instal·la micaOS](guia.md). Completa el primer inici, tanca l’instal·lador i torna a Mica Web. Obre el perfil desat.
2. A **Ajustos → Wi-Fi del rellotge**, prepara una xarxa de 2,4 GHz i aplica-la. Si vols IA per Wi-Fi, comprova també el pont. Tria una de les dues connexions següents.
3. Revisa el resum. El Wi-Fi, l’enllaç amb el pont i el testimoni de Casa s’han de marcar expressament. El rellotge rep una clau de transport i el certificat del pont. La clau de la passarel·la OpenClaw es queda al Mac. Comprova els codis a la pantalla física. Si se’n talla l’enviament, revisa els canvis ja aplicats abans de repetir-lo.
4. Tria les esferes i les apps que vols copiar. Si transfereixes els ajustos, inclou l’esfera activa i les apps assignades al BOOT que no tingui encara la placa. Cada esfera instal·lada queda activada. Amb els ajustos seleccionats, el traspàs recupera l’esfera triada al perfil fins i tot si ocupa una plaça diferent al dispositiu. Es comproven l’identificador i el CRC o la versió més nova conservada al rellotge.
5. Prova els tres gestos, l’hora, l’alarma, el so, una pregunta curta i la vista d’una càmera al rellotge. La transferència conserva les altres apps de la placa. Una actualització pot reiniciar les dades de la miniapp. Les converses, els comptadors virtuals, les fotos i les gravacions queden fora del traspàs.

### Per Bluetooth

Obre **Bluetooth → Connecta** al rellotge desbloquejat. Desconnecta Pocket si ocupa l’enllaç. A Chrome del Mac, prem **Bluetooth → Connecta per Bluetooth** i tria **micaOS**. Si macOS demana el PIN, introdueix les sis xifres que mostra el canell. El nom del dispositiu pot coincidir amb el d’un altre equip. Confirma la placa que tens a les mans.

![Sessió de prova amb el perfil recuperat, l’esfera virtual a l’esquerra i la connexió Bluetooth amb la placa de laboratori a la dreta](previews/mica-bluetooth.png)

- **Copia el perfil al rellotge → Revisa els canvis → Envia al rellotge** permet triar el contingut i comprovar la compatibilitat de la versió. La consulta de l’empremta compara la imatge declarada per la placa amb la de l’instal·lador. Per a les claus, utilitza només un dispositiu de confiança.
- **Taller → Rellotge físic** llegeix l’inventari i l’espai del canell. Pots instal·lar i retirar apps o esferes, activar una esfera, canviar les dreceres i el menú, adoptar una mascota i editar Casa. L’esfera de l’ordinador continua sent una previsualització independent. A **Hora i aparença** pots sincronitzar l’hora i copiar l’aspecte en qualsevol dels dos sentits.
- Per utilitzar el micròfon del rellotge, connecta el pont a **Veu**, torna a **Bluetooth** i marca **Parla des del canell**. Mantén premuda la mascota al rellotge fins a 15 segons. La pregunta completa viatja al pont quan la deixes anar. La resposta segueix el mode de veu o text del rellotge. Si surts d’aquesta pàgina o l’amagues, hauràs de reactivar l’opció.
- Prem **Desconnecta** abans de tornar a vincular el telèfon. Després de deu minuts sense activitat, Mica Web deixa lliure l’enllaç. Per als calendaris, les notificacions i les alarmes compartides en segon pla, utilitza [Mica Pocket](pocket.md).

### Pel cable USB

Desconnecta el Bluetooth, tanca el panell Wi-Fi, atura la gravadora i desbloqueja la Mica. Obre **USB**, tria els camps i prem **Connecta i revisa**. Selecciona la placa amb micaOS en marxa, revisa el resum i toca **Envia al rellotge**. Aquest camí també serveix quan el navegador no admet [Web Bluetooth](https://developer.chrome.com/docs/capabilities/bluetooth) o la mida negociada dels paquets és insuficient. Cal un navegador amb [Web Serial](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API), com Chrome d’escriptori.

La instal·lació i els traspassos s’han comprovat amb maquinari emulat. Consulta les [proves i les validacions físiques pendents](release-checks.md).
