# Còpies automàtiques d’àudio

Quan atures una gravació, la Mica la pot enviar a **Mica Pocket per a Android**, a **una carpeta WebDAV** o a **tots dos llocs**. D’entrada les còpies estan desactivades. Les gravacions fetes al mòbil o al Mac queden fora d’aquesta cua.

Per estalviar espai, activa **Allibera espai**. Si tries dues destinacions, la Mica mantindrà l’original fins que s’hagin verificat totes dues còpies, amb l’àudio i les marques de temps. La primera vegada, prova-ho amb una nota curta i escolta la còpia abans d’activar l’esborrament.

## On es configura

| Si tens a mà… | Obre… |
|---|---|
| Android | [Mica Pocket](pocket.md) → Notes → Còpies d’àudio. És on pots autoritzar aquest mòbil com a destinació. |
| Mac o iPhone | A Mica Pocket, obre Taller → Còpies per configurar WebDAV. |
| Només el rellotge i un navegador | Obre Panell web al canell. Entra a la xarxa temporal amb el QR i el PIN. Ves a Notes → Còpies automàtiques. |
| L’ordinador amb Bluetooth | [Gestiona la Mica](https://borborborja.github.io/micaOS/Mica-Web.html) → Connecta → Bluetooth → Taller → Rellotge físic → Còpies. |
| L’ordinador amb USB | A Connecta → USB desplega «Gestiona les xarxes Wi-Fi i les còpies per USB». Prem «Llegeix la Mica» a Còpies d’àudio. |
| El rellotge en ús | A Ajustos → Còpies d’àudio mira les pendents de cada destinació, posa la cua en pausa, reprèn-la, reintenta o desactiva les còpies. |

Els canvis de destinació s’aproven **a la pantalla del rellotge**. Revisa les destinacions, el servidor, l’abast, l’opció d’esborrar i el codi. Si no has fet la petició, cancel·la-la. Tanca el panell Wi-Fi o la sessió USB quan acabis. La prova sense placa no envia gravacions als teus comptes.

| Confirma els canvis | Segueix la cua | Atura les còpies |
|---|---|---|
| ![Confirmació de les destinacions](previews/copies-approve.png) | ![Estat de les dues destinacions](previews/copies.png) | ![Avís en desactivar les còpies](previews/copies-disable.png) |

## Tria les destinacions

### Android

1. Enllaça la Mica amb Pocket per Bluetooth. A **Notes → Còpies d’àudio**, activa **Android**. Desa i confirma al canell.
2. Deixa oberta Pocket o activa **Mantén l’enllaç en segon pla**. En aquest últim cas, Android mostrarà una notificació amb la qual pots desconnectar. Després de reiniciar el telèfon o de tancar l’app completament, obre-la i torna a connectar.
3. Les gravacions arriben a **Notes**. Pots escoltar-les, saltar a les marques i exportar-les. Si canvies de mòbil o reinstal·les Pocket, selecciona **Vincula aquest Android** i confirma-ho de nou.

La recepció és privada per a aquesta instal·lació de Pocket i aquesta Mica. El permís temporal **Comparteix les notes** continua sent necessari per explorar i descarregar manualment la biblioteca del canell. Les còpies automàtiques no l’activen. Si esborres els vincles Bluetooth al rellotge i Android era una de les destinacions, es desactiva tota la configuració de còpies. Torna a triar les destinacions i revisa si vols incloure les gravacions pendents.

**Si desinstal·les Pocket o n’esborres les dades, pots perdre la còpia del telèfon.** Exporta les notes que vulguis conservar o afegeix també WebDAV.

### WebDAV sense telèfon

1. A **Ajustos → Wi-Fi**, desa i prova una [xarxa de 2,4 GHz](connexions.md).
2. Crea una carpeta al servidor. Copia l’adreça WebDAV de la carpeta, per exemple `https://nuvol.exemple/remote.php/dav/files/usuari/Mica/`.
3. Activa **WebDAV**, enganxa l’adreça, escriu l’usuari i una contrasenya d’aplicació amb permisos de lectura i escriptura per a la carpeta. Prem **Desa a la Mica** i confirma. En tornar a entrar, pots conservar el destí sense reintroduir la clau. Per substituir-lo, toca **Canvia la carpeta o l’accés**.
4. Si has fet servir la xarxa temporal del panell, tanca-la. La Mica farà servir el Wi-Fi que has desat. Durant aquesta operació el Bluetooth es pausa. Amb l’enllaç en segon pla actiu, Pocket intenta reprendre’l. Si no torna, reconnecta des de l’app.

El servidor ha d’admetre HTTPS amb un certificat de confiança per al rellotge, autenticació bàsica i lectura i creació de fitxers. Utilitza l’adreça definitiva, sense redireccions, paràmetres ni credencials a l’URL. Els límits són 256 bytes per a l’adreça codificada, 80 per a l’usuari i 160 per a la contrasenya. El servidor no necessita instal·lar cap connector de Mica. **WebDAV** desa fitxers. Les [tasques](pomodoro-tasques.md) fan servir **CalDAV**.

## Decideix quan s’allibera espai

| Opció | Efecte |
|---|---|
| Inclou les gravacions actuals | Torna a considerar totes les notes que hi ha al rellotge quan confirmes. Sense aquesta opció, la nova configuració només s’aplica a gravacions posteriors. Si canvies de servidor amb notes pendents, activa-la per incloure-les. |
| Només amb USB | Espera que la Mica estigui endollada. Amb bateria, les còpies s’aturen per sota del 20 %. |
| També amb la Mica bloquejada | Permet les còpies que ja has autoritzat després del primer desbloqueig de cada arrencada. L’accés manual a les notes continua tancat. Sense el permís, una còpia llarga pot haver de tornar a començar si es bloqueja el rellotge. |
| Allibera espai | Suprimeix la nota de la Mica després de verificar totes les destinacions escollides. Sense aquesta opció, l’original queda al rellotge. |
| Pausa | Conserva els destins i la cua. Prem Reprèn per tornar a copiar. |
| Desactiva | Oblida els destins i atura les còpies. Manté els fitxers de cada lloc. |

Les còpies s’envien per blocs. Una nota mono es desa en Ogg Opus i una estèreo, en WAV. Les marques WebDAV van en un fitxer `.marks.txt` amb el mateix nom de base i un instant en mil·lisegons per línia. El nom inclou l’hora disponible, el número de la nota i una empremta del contingut. Al mòbil es desen juntament amb la nota.

## Si la còpia queda pendent

- **Connecta Pocket**. Comprova l’enllaç Bluetooth i que el telèfon sigui el que has autoritzat. Tanca l’accés manual a les notes si el tens obert.
- **Revisa el Wi-Fi, l’hora o l’accés**. Comprova la carpeta, els permisos, el certificat i l’hora de la Mica. Una carpeta només d’escriptura no permet verificar la còpia.
- **Còpia diferent**. La Mica conserva l’original. Aparta el fitxer incomplet del servidor i toca **Reintenta**. La Mica no sobreescriu automàticament un fitxer existent que sigui diferent.
- **Sense espai**. Allibera espai al destí indicat i reintenta. Si el rellotge és ple, encara pots descarregar manualment una nota des del panell.
- **Dues destinacions**. Si una falla, l’altra continua. Les cues donen prioritat a les notes més antigues. Si una falla, la Mica deixa passar les següents mentre espera per reintentar-la. En una interrupció es torna a començar el fitxer pendent. No cal repetir les còpies ja verificades amb la mateixa configuració.

La comprovació compara empremtes SHA-256 de les marques i de l’àudio. Pocket escriu a la seva biblioteca, torna a llegir els fitxers i confirma la transferència. Per a WebDAV, la Mica comprova el fitxer existent o el crea amb [una escriptura condicional](https://www.rfc-editor.org/rfc/rfc9110.html#section-13.1.2) i en torna a llegir el contingut. Això consumeix xarxa i bateria. Les còpies són independents. Si més tard esborres un fitxer d’una destinació, la Mica no el restaurarà automàticament.

## Privacitat

Les còpies no s’envien a l’assistent ni s’inclouen en l’exportació del perfil. **La flaix d’aquesta candidata no està xifrada**. Fes servir una clau revocable i exclusiva. Desactiva les còpies i revoca la clau al servidor si cedeixes o perds el rellotge. Consulta també la [guia de privacitat](privacitat.md).
