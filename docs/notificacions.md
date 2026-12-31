# Notificacions del mòbil

Amb **Mica Pocket 0.9.0-rc15.20** i **micaOS beta 20**, pots triar quines aplicacions d’Android t’interessen i gestionar-ne les notificacions al canell. Pocket envia les notificacions per Bluetooth o, si actives [Wi-Fi amb USB](connexions.md#pocket-a-la-wi-fi-de-casa), per la mateixa xarxa local autoritzada. No cal configurar OpenClaw, cap servidor ni cap compte.

| Accés des de Rellotge | Permisos i aplicacions |
|---|---|
| ![Portada de Pocket amb Notificacions del mòbil sota Sempre connectada](previews/pocket-home-android.png) | ![Pantalla de permisos amb dues aplicacions seleccionades a l’emulador](previews/pocket-notificacions.png) |

**Si hi veus «Avisos»**, el rellotge encara té el nom antic del menú. Connecta la Mica per Bluetooth i comprova la versió del rellotge a **Rellotge → Actualització i formatatge**. Instal·lar l’APK només actualitza el telèfon. Pots actualitzar el rellotge sense formatar-lo.

## Activa-les a Pocket

1. [Actualitza Pocket](pocket.md) des de [Borja · Apps](https://borborborja.github.io/fdroid/#cat.micaos.android). Si el rellotge ja té la **beta 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18 o 19**, comprova que tingui almenys un 35 % de bateria o que estigui carregant. Obre **Rellotge → Actualització i formatatge → Actualitza per OTA → Comprova la versió inclosa**. Tria **Envia per Bluetooth** i confirma el codi al canell. Amb una versió anterior, [fes servir el cable USB](pocket.md#actualitza-amb-un-cable-des-dandroid) i conserva les dades.
2. Connecta la Mica per Bluetooth i desbloqueja-la. A Pocket, obre **Rellotge → Notificacions del mòbil**, sota **Wi-Fi amb USB**. També hi pots entrar des d’**Ajustos**.
3. Toca **Tria aplicacions**. Cerca una app pel nom o pel paquet, marca-la i prem **Desa**. La llista inclou les apps amb icona al llançador i, quan hi ha permís, les que tenen notificacions actives.
4. Prem **Dona accés a les notificacions**. Android et mostrarà el permís de Mica Pocket. Aquest permís permet llegir totes les notificacions accessibles del perfil actual. Pocket només envia al rellotge les de les apps que has marcat.
5. Torna a Pocket i prem **Envia les notificacions a aquesta Mica**. Amb l’enllaç actiu pots tocar **Envia una notificació de prova**. Si vols mantenir la connexió amb Pocket en segon pla, activa **Sempre connectada** a la portada del mòbil.

## Llegeix i respon

| Dreceres | Detall | Resposta | Confirmació |
|---|---|---|---|
| ![Notificacions a les dreceres](previews/notificacions-dreceres.png) | ![Text, Respon i Imatge](previews/notificacions-detall.png) | ![Teclat o frases ràpides](previews/notificacions-respon.png) | ![Revisa el text abans de prémer Envia](previews/notificacions-confirma.png) |

A la Mica, **llisca avall des de l’esfera → Notificacions**. Si has personalitzat els [gestos](gestos.md), la indicació a **On són les notificacions?** s’adapta al rellotge connectat. Toca una targeta o el missatge que apareix a l’esfera. Si hi ha més d’una pàgina, toca el text o llisca de costat.

| Opció a Pocket | Què permet |
|---|---|
| **Mostra el text** | Per defecte només hi ha el nom de l’app i «Notificació nova». En activar-ho, s’envia el títol i un extracte del text. Si ho desactives també es desactiven les imatges i les respostes. |
| **Veure imatges** | Si l’app aporta una imatge compatible, toca **Imatge** al rellotge. Pocket prepara una miniatura de fins a 128 × 128 píxels en aquell moment. Els enllaços web i els fitxers privats que Android no permet llegir queden fora. |
| **Respondre** | Si Android ofereix resposta directa amb text lliure, toca **Respon**. Tria una de les quatre frases ràpides o **Escriu una resposta**. Pots revisar el destinatari que indica el títol, l’app i el text abans de prémer **Envia**. El límit és de 120 bytes en UTF-8. «Enviada a l’app» confirma que Android ha lliurat l’acció a l’app d’origen. L’entrega al destinatari depèn d’aquesta app. |
| **Esborra també al mòbil** | Amb **Treu** o **Esborra-ho tot**, pots escollir **Només a la Mica** o **Mica i mòbil**. La segona opció només afecta les notificacions que has vist a la llista en obrir la confirmació i que Android permet retirar. No esborra els missatges d’una conversa. |
| **Permet rebutjar trucades** | Activa **Rebutja** si l’app de telefonia ofereix l’acció. Les trucades i les alarmes no es cancel·len amb l’esborrat de notificacions. |

## Què passa si es desconnecta

La llista del rellotge és temporal. El bloqueig i la desconnexió la buiden. En tornar a connectar o desbloquejar la Mica, Pocket recupera fins a deu notificacions actives sense tornar a avisar per cadascuna. Si has tret una notificació només de la Mica i continua al mòbil, pot tornar a aparèixer. Si l’app l’ha substituït abans que confirmessis una resposta, obre la nova notificació.

Si no t’arriben, comprova **No molestis** al rellotge, l’estat de l’enllaç i el permís d’Android. La prova verifica el canal actiu. Per comprovar una resposta o una imatge, fes servir una notificació que ja ofereixi aquella opció al mòbil. Les notificacions secretes, les marcades com a locals i els resums de grup no es reenvien.

Pots retirar el permís per a aquesta Mica o desmarcar apps en qualsevol moment. Les [còpies de configuració](pocket-copies-ota.md) poden incloure la selecció i les preferències. Cal tornar a autoritzar el rellotge si les restaures. El text, les respostes i les imatges no s’inclouen a les còpies ni als [registres de diagnòstic](diagnostic.md).
