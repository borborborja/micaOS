# Mica Pocket

Pots parlar des del canell amb un telèfon, transferir àudios, editar notes, triar quins avisos vols veure i consultar el dia. També pots gravar i preguntar directament a l’aplicació, encara que no tinguis la placa. La interfície de Pocket és en català. L’idioma de la veu i del rellotge es pot canviar.

| Android | Notes | Gravació |
|---|---|---|
| ![Inici de Pocket](previews/phone-home.png) | ![Detall de la nota](previews/phone-note.png) | ![Gravació en curs](previews/phone-recording.png) |

## Instal·la l’aplicació

- **Android 13 o posterior.** Copia `Pocket/Mica-candidate.apk` al telèfon. Obre el fitxer, comprova que el sistema t’ofereix instal·lar **Mica** i accepta el permís per a aquesta font si cal. Retira’l després de la instal·lació. Per conservar les dades, actualitza amb la mateixa identitat de signatura. El paquet s’ha provat en un emulador Android 14.
- **macOS 14 o posterior, Intel o Apple Silicon.** Descomprimeix `Pocket/Mica-Pocket-macOS.zip` i mou **Mica Pocket** a Aplicacions. La candidata té signatura local i no està notaritzada. Verifica la procedència i l’empremta del paquet. Si la teva política de seguretat exigeix una aplicació notaritzada, pots [compilar-la localment](desenvolupament.md). Mantén l’aplicació oberta per utilitzar l’enllaç.
- **iPhone amb iOS 17 o posterior.** Descomprimeix el codi font. En un Mac amb Xcode 26, obre `companion/apple/MicaPocket.xcodeproj` i selecciona **MicaPocket → Signing & Capabilities**. Tria el teu equip i un identificador d’app propi. Selecciona l’iPhone autoritzat i executa **Product → Run**. Aquest camí requereix signatura de desenvolupament. No s’ha compilat per a iPhone ni s’ha publicat a TestFlight.

![Aplicació de macOS](previews/apple.png)

## Enllaça el rellotge

1. Activa Bluetooth al telèfon o al Mac. Al rellotge surt del panell web, d’Òrbita i de qualsevol conversa per Wi-Fi. Obre **Apps → Bluetooth → Connecta**.
2. A Pocket, cerca la Mica i tria el dispositiu. Accepta el permís de dispositius pròxims. Quan el sistema ho demani, introdueix les sis xifres que mostra el rellotge. Aquest codi és independent del PIN de pantalla i del panell web.
3. Amb la connexió establerta comprova l’hora. Canvia el color o el nom a Pocket i espera el retorn de la Mica. Si falla l’enllaç, desconnecta els altres telèfons que el puguin estar utilitzant. Si has restaurat o reiniciat les dades del rellotge, oblida l’antic enllaç als ajustos del sistema i torna’l a crear.
4. Activa només les funcions que faràs servir. Mantén Pocket oberta durant les primeres proves. El sistema operatiu pot suspendre-la en segon pla. L’enllaç Bluetooth real encara s’ha de validar a la placa.

## Veu i conversa

Tria l’idioma de dictat. Instal·la el reconeixement de veu local i una veu per a aquest idioma si el sistema en disposa. Accepta micròfon i reconeixement de veu quan s’indiqui. Alguns telèfons no tenen un motor local capaç de llegir àudio extern. En aquest cas fes servir el xat escrit o el [pont amb Whisper](openclaw.md).

A **Ajustos**, escull el proveïdor, el model i, quan calgui, la URL i la clau. Les credencials es guarden al dispositiu. Per a Apple Intelligence cal un equip i un idioma compatibles amb el model local i la funció activada. Si tries OpenClaw per HTTPS, necessites l’API de conversa activada i protegida en una xarxa privada. La clau de la passarel·la té permisos amplis. Per limitar permisos i revocar el dispositiu de forma independent, és preferible l’enllaç d’agent del pont.

- A **Xat** o **Conversa**, escriu o parla i envia la pregunta. Abans d’afegir una compra o guardar un record, revisa i accepta la proposta. Pots editar la memòria i decidir si vols incloure-la a les preguntes.
- Per parlar des del canell, activa el permís de veu del rellotge. Obre **Assistent**, mantén premut per parlar i deixa anar abans de quinze segons. Mira la transcripció i espera la resposta. Si l’ordre requereix una confirmació, la veuràs al rellotge.
- Prova «Afegeix llet a la llista de la compra» i després «Què tinc a la llista de la compra?». La llista es manté al dispositiu que ha processat l’ordre. Un recordatori sense hora queda a la llista. Els avisos amb compte enrere del rellotge necessiten l’hora configurada i la teva confirmació al canell.
- Si canvies de destí de la conversa, comprova el proveïdor abans d’enviar el missatge següent. El pont, el telèfon i l’agent tenen memòries separades.

## Notes de veu

1. Grava al mòbil o a l’ordinador des de **Notes**. Afegeix marques mentre parles i atura la gravació. A Android, permet les notificacions per veure els controls en segon pla. La durada màxima de captura a Pocket és de dues hores, condicionada per l’espai disponible. En reobrir l’app s’intenta recuperar la part llegible d’una nota interrompuda.
2. Per importar des de la placa, obre **Bluetooth → Comparteix les notes** al rellotge. Demana la llista des de Pocket i tria la nota. Desbloqueja la pantalla i repeteix l’autorització si caduquen els deu minuts. Per a fitxers llargs utilitza **Panell web**, descarrega l’Ogg o el WAV i importa’l a Pocket.
3. Reprodueix l’àudio i revisa les marques. Transcriu al dispositiu quan hi hagi un motor local disponible. Revisa el text i corregeix noms o paraules abans de fer consultes.
4. Demana un resum o tria fins a quatre transcripcions per fer-hi una pregunta. El resum passa pel text per parts. Per a les preguntes es busquen localment els fragments més relacionats. Revisa el destí i el nombre de peticions abans d’acceptar. Fes servir les referències per comprovar les respostes contra la font original. Una transcripció incompleta o una pregunta molt genèrica poden deixar fragments fora.
5. Esborrar una còpia del telèfon no esborra l’original del rellotge ni les còpies que hagis exportat.

## Agenda, temps i avisos

- **Agenda.** Envia els pròxims actes del dia amb permís de lectura. Revisa la data i confirma les noves cites al calendari. El rellotge conserva l’agenda rebuda en memòria durant l’enllaç.
- **Temps.** Autoritza la previsió de la població configurada a la Mica. Les coordenades es consulten a [Open-Meteo](https://open-meteo.com/). No cal donar accés al GPS del telèfon.
- **Android.** A Ajustos, permet l’accés a notificacions i selecciona les aplicacions. Aquest permís del sistema és ampli. La selecció de Pocket restringeix què es transmet. Només pots rebutjar una trucada si l’app d’origen ofereix l’acció corresponent i l’has autoritzat.
- **iPhone.** Comparteix les notificacions del sistema amb la Mica als ajustos Bluetooth de l’iPhone, activa els avisos a Pocket i tria les aplicacions. Les previsualitzacions i el rebuig de trucades són independents. iOS ha d’exposar l’acció negativa mitjançant ANCS. Falta comprovar aquesta funció amb un iPhone real.
- **macOS.** El client no reenvia les notificacions d’altres aplicacions. Pots utilitzar veu, notes, agenda i personalització.

Consulta la [guia de privacitat](privacitat.md) abans de sincronitzar dades sensibles.
