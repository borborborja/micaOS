# Pomodoro i Tasques

Pots instal·lar-ne només una, tenir-les totes dues o deixar lliures les dues places. Les apps i els seus ginys funcionen sense telèfon i amb la Wi-Fi apagada.

| Pomodoro | Tasques |
|---|---|
| ![Inici d’un bloc de 25 minuts](previews/pomodoro.png) | ![Llista de pendents amb data i prioritat](previews/tasques.png) |
| [Prova Pomodoro](https://borborborja.github.io/micaOS/Prova-micaOS.html#pomodoro) | [Prova Tasques](https://borborborja.github.io/micaOS/Prova-micaOS.html#tasques) |

## Instal·la les apps

1. A [Mica Pocket](pocket.md) per a Android obre **Rellotge → Catàleg → Apps**. A [Mica Web](mica-web.md) o al [panell Wi-Fi](connexions.md) obre **Taller → Apps**. A la demo obre el catàleg. A Mica Web comprova si estàs treballant amb el rellotge virtual o el físic.
2. Tria **Instal·la** al costat de l’app. Si et demana permís, confirma a la pantalla de la Mica. Obre-la des del menú d’apps del rellotge. També pots assignar-la al [botó BOOT](boto.md).
3. Per tenir-la a una lliscada de l’esfera, prem **Giny a l’inici**, mou la targeta on vulguis i prem **Sincronitza**. Al canell, mantén premuda l’esfera un segon i tria **Afegeix → Ginys**. Tria el giny, afegeix-lo i desa l’ordre.

| Giny Pomodoro | Giny Tasques |
|---|---|
| ![Temps pendent i accions Obre i Reprèn](previews/pomodoro-widget.png) | ![Progrés, tasca següent i botó Completa](previews/tasques-widget.png) |

Pots [amagar o moure el giny](gestos.md) sense perdre les dades. **Desinstal·lar l’app esborra l’estat local i retira el seu giny**. Si tens tasques que vols conservar, revisa quines has enviat al servidor abans de desinstal·lar-la.

## Una sessió de Pomodoro

Prem **Comença** i torna a l’esfera si vols. El giny permet iniciar, posar en pausa i reprendre el compte. En acabar un bloc, la Mica prepara la fase següent i espera que l’engeguis. Només compten les sessions de concentració completades. **Salta** demana confirmació i canvia de fase sense sumar cap sessió.

| Fase | Durada inicial | Interval configurable |
|---|---|---|
| Concentració | 25 minuts | 1–90 minuts |
| Pausa curta | 5 minuts | 1–60 minuts |
| Pausa llarga | 15 minuts | 1–60 minuts |
| Freqüència de la pausa llarga | Cada 4 sessions | Cada 1–12 sessions |

A **Opcions → Durades**, fes servir − i + i desa. Canvia els temps abans de començar una fase o després de reiniciar el cicle. **Reinicia el cicle** torna al primer bloc i conserva el recompte del dia. Pots activar o silenciar el so de final de fase. El silenci, les gravacions i les converses tenen preferència sobre l’avís sonor.

![Controls de durada i nombre de rondes](previews/pomodoro-settings.png)

El compte continua en sortir de l’app. En reiniciar la Mica, recupera el temps transcorregut si disposa d’una hora fiable. Si falta l’hora, queda en pausa. Per veure bé el recompte diari, comprova la data i la zona horària. El simulador del navegador es pot suspendre quan la pestanya queda en segon pla.

## Una llista de Tasques

- **Al rellotge**, toca **Nova tasca**, escriu el títol i confirma’l. Pots alternar lletres, majúscules, accents, números i símbols. Tria una data o deixa-la sense data, indica si és important i prem **Desa**.
- **A la llista**, toca el cercle per completar o reobrir. Toca el títol per editar. Cada pàgina mostra fins a tres files. Llisca entre pàgines i utilitza **Pendents** i **Fetes** per canviar de grup. Treure una tasca demana confirmació.
- **Al giny**, tens el progrés i la primera tasca pendent. Les tasques amb venciment més proper surten primer. La prioritat desfà els empats. **Completa** la marca com a feta. Pots desfer-ho des de **Tasques → Fetes**.
- A **Apps del rellotge** d’Android o al **Taller** del web, prem **Gestiona** al costat de Tasques. Si cal, autoritza la lectura a la Mica. Afegeix o edita diverses files i prem **Desa a la Mica**. L’editor comprova la resposta. Si la llista ha canviat al canell, conserva el que hagis escrit abans de prémer **Desfés** i **Llegeix la Mica**.

| Redacció al canell | Detall | Venciment |
|---|---|---|
| ![Teclat del rellotge](previews/tasques-type.png) | ![Data, prioritat, estat i controls](previews/tasques-detail.png) | ![Selecció de la data](previews/tasques-date.png) |

Hi caben **24 tasques** entre pendents i fetes. Cada títol pot ocupar fins a 80 bytes UTF-8. Els accents poden ocupar més d’un byte. La data és de dia sencer i serveix per ordenar la llista. No programa cap alarma.

## Sincronitza amb CalDAV

Cal una col·lecció HTTPS que admeti tasques [VTODO](https://www.rfc-editor.org/rfc/rfc5545.html#section-3.6.2). Una subscripció iCal de lectura o un calendari que només accepti cites no permet publicar tasques. S’ha provat amb [Radicale](https://radicale.org/). En un servei com [Nextcloud Tasks](https://github.com/nextcloud/tasks), utilitza l’adreça CalDAV de la llista, el teu usuari i una contrasenya d’aplicació si el proveïdor la requereix.

1. Obre **Mica Web.app** o Mica Web amb el pont local, o bé **Pocket** amb la Mica connectada. El dispositiu que executa el Taller necessita accés al servidor. El rellotge pot continuar amb la Wi-Fi apagada.
2. A **Taller → Apps → Tasques → Gestiona** desa els canvis pendents. Obre **Sincronitza amb CalDAV**. Pots triar una subscripció CalDAV de [Calendari](calendari.md) o introduir la URL de la llista. Si tens l’adreça del servidor, prem **Cerca les llistes** i selecciona la col·lecció.
3. Prem **Compara les tasques**. Cada fila mostra què hi ha a cada costat. Revisa especialment les que indiquen **Conflicte**.
4. Selecciona els canvis i prem **Sincronitza**. Quan el destí és el rellotge físic, confirma les lectures i el desament que et demani. Espera el recompte final. Repeteix la comparació quan vulguis incorporar nous canvis.

![Revisió de les dues versions d’una tasca amb CalDAV](previews/web-tasks-caldav.png)

| Situació | Com actua el Taller |
|---|---|
| Acabes de crear una tasca local | Queda privada fins que triïs **Publica a CalDAV**. |
| Hi ha tasques noves al servidor | Proposa baixar pendents fins a omplir la llista. Pots ometre’n o triar també les fetes. |
| Ha canviat una tasca vinculada | Proposa la direcció del canvi, incloent-hi marcar com a feta o reobrir. |
| Les dues còpies són diferents i totes dues han canviat | La deixa pendent. Tria **Baixa a la Mica** o **Envia a CalDAV** si vols resoldre el conflicte. |
| Treus una tasca del rellotge | La còpia del servidor es conserva. A la pròxima comparació, tria **Omet** si no la vols tornar a baixar. |
| Falta la còpia del servidor | Conserva la local. Pots desvincular-la. |
| Vols canviar de col·lecció | Prem **Desvincula i conserva la llista** i desa. Cada llista de la Mica es pot vincular a un sol compte i col·lecció alhora. |

La sincronització és **manual**. El panell del punt d’accés i la demo en un fitxer HTML permeten editar la llista local. Per parlar amb CalDAV utilitza el pont local o Pocket. Les credencials es queden al client. Si les introdueixes manualment, es buiden en sortir de l’editor. La Mica conserva les dades de cada tasca i empremtes per identificar la llista i detectar canvis. Activa el PIN si hi escrius dades sensibles.

### Si hi ha una interrupció

Una altra aplicació pot haver modificat el recurs després de la comparació. El Taller exigeix una versió forta del recurs per modificar-lo i comprova les escriptures. Si una operació falla, **torna a comparar**. Es poden haver desat algunes tasques al servidor abans de la interrupció. Si et falta la versió segura, pots llegir el recurs i editar-lo des del servei d’origen.

El Taller treballa amb una tasca simple per fitxer. Omet recurrències, invitacions, alarmes internes, components de zona horària, tasques cancel·lades, títols que no pot representar i altres estructures incompatibles. Conserva els camps addicionals compatibles de les tasques que edita. Només mostra la part de data del venciment. Si ja hi ha hora, conserva l’hora en canviar el dia. La consulta admet fins a 2 MiB i 2.000 resultats. Si el servidor la rebutja, prova una col·lecció més petita.

## Del simulador al canell

El perfil complet xifrat de Mica Web conserva la llista virtual. L’exportació de dissenys només porta les apps. A **Connecta → USB** o **Bluetooth**, marca **Llista de tasques** per combinar-la amb la del rellotge. És opcional fins i tot si copies l’app. Amb versions diferents de la mateixa tasca, dues col·leccions diferents o més de 24 files en conjunt, revisa les llistes abans de repetir-ho. El traspàs no copia les contrasenyes de CalDAV ni un compte enrere en curs.

Aquesta funció requereix micaOS RC13 o posterior. El codi natiu de les apps forma part del firmware. Cada instal·lació ocupa una de les vuit places del Taller i el registre local corresponent. El temporitzador desa 32 bytes en canviar d’estat. La llista completa ocupa com a màxim 2.973 bytes de contingut, a més de la capçalera i les metadades del sistema de fitxers.
