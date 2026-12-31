# Còpies, restauració i actualitzacions de la Mica

A [Mica Pocket per a Android](pocket.md) **0.9.0-rc15.20**, obre **Rellotge → Sistema** o **Ajustos**. Tria l’operació que vols fer. Amb la beta 20, la còpia completa pot incloure les mascotes dels tres perfils. Les converses temporals i el resum de tasques es mantenen fora de la còpia. Pots restaurar els idiomes de veu de Pocket com una sola opció. Per aplicar-los al rellotge obre [Idiomes de veu](pocket.md#idiomes-de-veu) després de restaurar. El model de Whisper es descarrega a part.

| Còpies i restauració | Actualització i formatatge |
|---|---|
| ![Tria una còpia o crea un JSON o ZIP](previews/pocket-copies.png) | ![Actualització sense cable, amb USB i opcions de formatatge](previews/pocket-actualitzacions.png) |

**Si tens una beta de la 8 a la 19 al rellotge**, connecta la Mica, desbloqueja-la i toca **Rellotge → Comprova la beta 20 · OTA**. També hi arribes des d’**Actualització i formatatge → Actualitza per OTA → Comprova la versió inclosa**. Pocket llegeix la versió instal·lada i verifica la signatura abans de proposar cap canvi.

Revisa el nom i la versió. Toca **Envia per Bluetooth** o **Envia per Wi-Fi** segons l’enllaç de Pocket. Compara el codi i confirma al rellotge. Espera que es reiniciï i comprova **Ajustos → Sistema → beta 20**.

**Si tens la beta 7 o una versió anterior al rellotge**, primer cal [actualitzar una vegada amb USB](pocket.md#actualitza-amb-un-cable-des-dandroid). A **Actualització i formatatge → Actualitza per USB**, deixa seleccionat **Actualitza i conserva les dades**. Després comprova que a **Ajustos → Sistema** de la Mica hi diu **beta 20**. Això activa les còpies del rellotge i la recepció d’actualitzacions per Bluetooth. Ja pots copiar les dades de Pocket per separat abans de fer aquest pas.

## Desa o comparteix una còpia

1. A **Còpies i restauració**, tria **Només configuració · JSON** per portar els ajustos a un altre dispositiu o **Còpia completa · ZIP** per incloure també els fitxers.
2. Marca **Mica**, **Pocket** o totes dues. Per a la Mica pots triar l’enllaç de Pocket o un cable USB de dades amb el rellotge engegat i desbloquejat. Amb molts àudios és preferible el cable. Deixa la Mica a l’esfera i acaba qualsevol gravació abans de començar.
3. Per a dades sensibles, marca **Protegeix amb una contrasenya**. El resultat és un fitxer `.micabackup`. Tria una contrasenya d’entre 10 i 256 caràcters i guarda-la a part. Si la perds, Pocket no pot recuperar-la.
4. Si vols incloure credencials, activa expressament **Inclou claus i xarxes Wi-Fi**. Aquesta opció activa el xifratge. Revisa qui rebrà les claus.
5. Prem **Prepara la còpia**. Si hi inclous el rellotge, comprova que tots dos dispositius mostren el mateix codi i toca **Permet** a la Mica.
6. Toca **Desa una còpia** per escollir una carpeta o **Comparteix…** per obrir el diàleg d’Android i triar una app. La còpia temporal es pot compartir durant una hora. Si la vols conservar, desa-la. Si comparteixes un fitxer protegit, passa la contrasenya per un altre canal.

### Què conté

| Opció | Dades que es poden recuperar |
|---|---|
| Configuració | Ajustos del rellotge com l’idioma, pantalla, volum, retard del bloqueig, dreceres, inici, ordre de connexió, repositoris i recordatoris vigents. Preferències de Pocket com l’idioma, les preferències de [notificacions](notificacions.md) i la configuració compatible de l’assistent. |
| Completa | També les apps i el seu estat portable, esferes, mascota, menú, gravacions i biblioteca musical compatible del rellotge. De Pocket inclou llistes, memòria, notes d’àudio amb els seus adjunts, col·lecció de mascotes i repositoris afegits. |
| Claus i xarxes | Només en un fitxer protegit. Pot incloure les xarxes Wi-Fi amb les claus, les credencials de l’assistent o del pont de Pocket i les subscripcions privades de calendari. El perfil de Casa requereix també una còpia completa de la Mica. |

El JSON i el ZIP normals són llegibles per qualsevol persona que rebi el fitxer. Poden contenir la ubicació, noms de repositoris, recordatoris o notes personals. Per passar només uns ajustos a algú altre, prepara un JSON sense claus i revisa’l abans d’enviar-lo.

Queden fora de la còpia el PIN i el patró, els vincles Bluetooth, els permisos d’Android, la identitat i els tokens del node OpenClaw, les autoritzacions associades al dispositiu i els [registres de diagnòstic](diagnostic.md). Després d’un formatatge cal tornar a vincular els dispositius i el node. Les [còpies automàtiques de veu](copies-audio.md) es gestionen a part.

## Restaura només el que necessites

1. En connectar la Mica amb un cable, per Bluetooth o per la xarxa local, Pocket et proposarà **Vols restaurar una còpia?**. Pots tocar **Ara no** i fer-ho més endavant a **Rellotge → Còpies i restauració → Tria un fitxer**. Connectar el cable no inicia cap escriptura.
2. Obre el JSON, ZIP o `.micabackup` original. Si està protegit, escriu la contrasenya. Pocket comprova el format i els fitxers abans de mostrar la selecció.
3. Per exemple, si només vols el temps de bloqueig, toca **Desmarca-ho tot**, desplega el grup del rellotge i marca el retard. Pots seleccionar grups sencers o elements concrets. Si l’inici utilitza una esfera o un giny personalitzat, recupera també l’esfera o l’app corresponent.
4. Per recuperar dades de la Mica, tria **Bluetooth**, **Wi-Fi** o **USB** segons l’enllaç disponible. Toca **Revisa i restaura**, comprova el resum i toca **Restaura**. Confirma el codi també al rellotge.
5. Comprova els permisos i les connexions després de restaurar. Si has recuperat música, reinicia la Mica.

Els valors marcats substitueixen els actuals. Els fitxers s’apliquen un a un. Una interrupció conserva la part ja desada i pots repetir l’operació. Pocket evita duplicar fitxers idèntics. Si la destinació conté una app incompatible o una col·lecció de música diferent, resol el conflicte abans de repetir-ho. Fes una còpia pròpia abans de canviar dades importants.

## Actualitza sense esborrar

### OTA per Bluetooth des de Pocket

Des de la beta 12, Pocket també pot utilitzar la [Wi-Fi local autoritzada](connexions.md#pocket-a-la-wi-fi-de-casa) per a les còpies i les properes actualitzacions. El nom del canal apareix als botons. Si utilitzes Wi-Fi, deixa la Mica endollada durant tota la transferència i mantén la mateixa xarxa. Les etiquetes de confiança i l’autorització del mòbil queden fora de les còpies.

1. Connecta la Mica per Bluetooth i desbloqueja-la. Tingues com a mínim un 35 % de bateria al rellotge o connecta-hi el carregador.
2. Obre **Actualització i formatatge → Actualitza per OTA**. **Comprova la versió inclosa** verifica la beta de l’APK sense internet. **Cerca a internet** consulta la versió oficial de micaOS. **Tria un fitxer .mica** obre una publicació oficial signada. Pots verificar un paquet fins i tot sense el rellotge connectat.
3. Pocket compara la versió amb la Mica abans d’oferir **Envia per Bluetooth**. Només s’ofereixen versions compatibles més recents. En connectar un rellotge compatible, la portada també indica si Pocket ja porta una beta més nova del mateix canal.
4. Confirma el codi i les vuit xifres de l’empremta a la Mica. Toca **Permet** i deixa Pocket obert amb el rellotge a prop. La transferència pot durar uns minuts.
5. El rellotge prepara la segona partició i verifica el contingut. Confirma **Reinicia** quan acabi. Espera que arrenqui, deixa’l encès almenys 15 segons i torna a mirar **Ajustos → Sistema**. Si es talla la transferència abans d’autoritzar el reinici, torna a començar.

### Wi-Fi des del rellotge

A **Ajustos → Sistema → Actualitzacions → Cerca**, la Mica pot buscar una [actualització oficial per Wi-Fi](actualitzacions.md) sense el mòbil. Les betes de Pocket es distribueixen dins l’APK. Una RC15 oficial amb la mateixa revisió base no substitueix automàticament la beta.

### Formatatge

**El formatatge és irreversible.** Obre **Actualització i formatatge → Opcions de formatatge** i fes una còpia abans de continuar. Pots conservar el firmware i esborrar les dades a **Ajustos → Formata** del rellotge, o triar **Obre el formatatge USB** per reinstal·lar i confirmar escrivint **ESBORRA**. L’OTA conserva les dades. [Passos i precaucions](pocket.md#formata-el-rellotge).
