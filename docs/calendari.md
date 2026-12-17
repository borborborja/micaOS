# Calendari

[Prova el calendari al navegador](https://borborborja.github.io/micaOS/Prova-micaOS.html#calendari) · Disponible des de micaOS RC11

A la Mica, obre **Apps → Calendari**. També hi pots entrar des del giny **Avui** o assignar **Calendari** a una [drecera del botó](boto.md). Pots consultar els dies del mes sense tenir cap compte. Per veure les cites, tria els calendaris a Pocket o a Mica Web i sincronitza’ls per Bluetooth.

| Mes | Setmana | Dia | Llista |
|---|---|---|---|
| ![Mes amb punts de color els dies que tenen cites](previews/calendar-month.png) | ![Setmana amb el dijous seleccionat](previews/calendar-week.png) | ![Cites d’un dia](previews/calendar-day.png) | ![Cites a partir de la data seleccionada](previews/calendar-list.png) |

## Al canell

- **Mes**. Un punt marca els dies amb cites. Toca un número per obrir aquell dia.
- **Setmana**. Tria un dia per veure’n les cites a sota. Torna’l a tocar per obrir **Dia**.
- **Dia**. Llisca de costat per canviar de dia. Toca una cita per veure la data, l’horari, el títol i, si l’has compartit, el lloc.
- **Llista**. Mostra les cites des del dia seleccionat. Llisca verticalment o prem **Més** per passar de pàgina.

Les fletxes superiors canvien de període, de pàgina a la llista o de cita al detall. Toca la data de dalt per tornar a avui. Des del detall, prem **Torna**. **Fora del període** indica que el dia no forma part de l’última lectura. Amb **Calendari parcial** hi pot haver altres cites al telèfon o al servidor.

![Detall d’una reunió al rellotge](previews/calendar-detail.png)

## Calendaris d’Android, iPhone o Mac

1. A [Mica Pocket](pocket.md), obre **Calendari i agenda → Tria calendaris**. Autoritza l’accés i marca els calendaris personals, familiars o de feina que vols consultar.
2. Tria si vols incloure el lloc al rellotge i si vols un avís visual 5, 10, 15 o 30 minuts abans de les cites amb hora. Pots deixar els avisos desactivats.
3. Desa la selecció. Prem **Obre Calendari · iCal i CalDAV** per veure-la. També pots obrir el calendari i afegir subscripcions sense tenir el rellotge connectat.
4. Vincula i desbloqueja la Mica. Prem **Sincronitza ara** o **Envia a la Mica**. Revisa el nombre de cites confirmades. L’enviament automàtic s’activa per a la Mica vinculada. Revisa’l quan canviïs de dispositiu.

Pocket utilitza els calendaris que el sistema operatiu ja sincronitza. Si el proveïdor necessita iniciar sessió al navegador, pots afegir el compte al sistema i marcar-ne el calendari a Pocket. Evita afegir dues vegades la mateixa font. Les coincidències de títol, inici, final i tipus de cita s’agrupen.

| Cites de tres fonts a Pocket | Fonts i enviament de Pocket |
|---|---|
| ![Llista de cites d’un calendari local, un iCal i un CalDAV](previews/pocket-calendar-events.png) | ![Dues subscripcions i un calendari local, amb el lloc omès i nou cites sincronitzades](previews/pocket-calendar-subscriptions.png) |

Les captures corresponen a la interfície de Pocket en una finestra de prova de 398 píxels a macOS, amb dades fictícies.

## Les tasques de CalDAV

Calendari llegeix les cites. Si el teu servidor també admet `VTODO`, pots instal·lar [Tasques](pomodoro-tasques.md) i seleccionar la mateixa subscripció des del Taller. Les tasques se sincronitzen a petició. Revisa els canvis abans d’enviar-los. L’agenda no escriu cites al servidor.

## Subscriu-te per iCal o CalDAV

A Pocket entra a **Obre Calendari · iCal i CalDAV**. A [Mica Web](mica-web.md) obre **Inici → Calendari**. Prem **Gestiona calendaris → + Subscripció**.

| Tipus | Com s’afegeix |
|---|---|
| **iCal** | Enganxa l’adreça de subscripció del calendari. Ha de retornar un calendari `.ics`. Els enllaços `webcal://` s’obren amb HTTPS. Si és un enllaç privat, tracta’l com una contrasenya. |
| **CalDAV** | Escriu l’adreça HTTPS del servidor, l’usuari i, si cal, una contrasenya d’aplicació. Prem **Cerca calendaris** i tria un resultat. Si coneixes l’adreça completa de la col·lecció, la pots enganxar directament. |

Posa-hi un nom, tria un color i prem **Comprova i desa**. Per afegir una altra col·lecció del mateix compte, repeteix el procés. Pots tenir fins a **vuit subscripcions** per perfil. A **•••** pots editar, posar en pausa, reactivar o eliminar una font. Eliminar-la de la Mica conserva intacte el calendari del servidor.

S’admet la lectura anònima o amb usuari i contrasenya mitjançant Basic sobre HTTPS. Si el proveïdor exigeix OAuth, Digest o un altre sistema d’accés, utilitza els calendaris del sistema operatiu. Per protegir les dades d’accés, una redirecció a un altre domini o port s’atura. Comprova l’adreça final amb el proveïdor abans d’autoritzar-la. L’app no accepta certificats que el client no pugui validar.

Pots utilitzar **només les subscripcions** sense donar accés al calendari del mòbil. Si ja n’havies triat i després has revocat el permís, desmarca els calendaris locals a Pocket o prem **Deixa d’utilitzar els calendaris locals**. Revisa l’enviament automàtic després del canvi.

## Amb el navegador

![Calendari al simulador i al panell de Mica Web](previews/calendar-browser.png)

- **Prova sense connexió**. Obre [la demostració](https://borborborja.github.io/micaOS/Prova-micaOS.html#calendari). Hi ha cites fictícies que pots posar en pausa o treure. Prem **Obre un .ics** per veure un fitxer teu. Només s’utilitza durant aquella sessió i es llegeix al navegador.
- **Gestor de l’instal·lador**. A [Gestiona la Mica](https://borborborja.github.io/micaOS/Mica-Web.html), obre un `.ics` i envia les cites de la sessió per Bluetooth. Les subscripcions que ja contingui un perfil importat es conserven quan n’exportes una còpia xifrada. Per consultar-les i actualitzar-les cal Pocket o Mica Web amb el servei local.
- **Mica Web amb el servei local**. Obre Mica Web al Mac o inicia el servei del paquet. El punt d’accés Wi-Fi temporal del rellotge serveix per a la configuració del dispositiu. Les subscripcions es gestionen a Mica Web o Pocket. Pots utilitzar subscripcions reals i la Mica virtual. Per recuperar les fonts després de tancar la pestanya, prem **Desa el perfil** i guarda bé la frase de pas. Una còpia completa xifrada inclou les adreces i les credencials de subscripció. La còpia de disseny no les inclou.
- **Rellotge físic**. Prem **Connecta → Bluetooth**, verifica la Mica i torna a **Calendari → Rellotge**. Revisa els llocs i els avisos abans de prémer **Envia a la Mica**. Confirma la substitució. Si vols buidar el calendari prem **Retira les cites**. El navegador requereix un enviament explícit cada vegada. Per mantenir l’agenda actualitzada mentre portes la Mica, utilitza Pocket.

**Obre un .ics** llegeix també les recurrències. **Cites puntuals** permet preparar fins a deu esborranys i descarregar-los d’un en un en format `.ics`. Una importació de fitxer no es converteix en una subscripció.

## Què es conserva i quan s’actualitza

- La Mica rep un màxim de **96 cites** en un període de **90 dies**. Inclou els 14 dies anteriors, avui i els 75 dies següents. Prioritza les cites en curs i les pròximes. Si hi ha espai, hi afegeix les passades més recents. Pocket pot mostrar fins a 512 cites locals a més de les subscripcions.
- **Avui** resumeix fins a deu cites de les pròximes 24 hores. Dona prioritat a les que tenen hora. El rellotge renova aquesta llista amb les dades rebudes. Els avisos visuals requereixen connexió i el rellotge desbloquejat. Respecten **No molestis**.
- El mòbil o l’ordinador consulta el servidor. La Mica rep l’inici, el final, el títol, un color, si dura tot el dia i, opcionalment, el lloc. Les credencials i les adreces es queden al client. El lloc pot quedar escurçat per la mida dels missatges Bluetooth. Les notes, els assistents, els adjunts i les alarmes del calendari extern queden fora de l’enviament.
- La còpia del rellotge és a la memòria volàtil. Esborra les cites quan el desconnectes i les amaga quan el bloqueges. Una transferència interrompuda descarta el lot incomplet. Amb una Mica anterior a la RC11, Pocket manté el resum curt d’**Avui**.
- La sincronització automàtica de Pocket comprova els canvis del calendari local, la reconnexió i el desbloqueig. Revisa les fonts aproximadament cada deu minuts mentre el sistema li permet executar-se. També pots prémer **Actualitza**. A Mica Web les subscripcions es revisen mentre la pestanya està activa i desbloquejada. Si falla la connexió, consulta l’hora de l’última lectura al costat de cada font.
- Les subscripcions són **de lectura**. Per afegir una reunió al servidor, edita-la al calendari habitual o confirma-hi un esborrany. Cada instal·lació de Pocket i cada perfil de Mica Web gestionen les seves fonts.

## Compatibilitat i límits

El lector interpreta [iCalendar](https://www.rfc-editor.org/rfc/rfc5545.html) amb [ICAL.js](credits.md). Admet `VEVENT`, hores UTC i locals, zones IANA i `VTIMEZONE`, dies sencers, actes de diversos dies, recurrències `RRULE`, dates addicionals `RDATE`, excepcions `EXDATE` i canvis de data o cancel·lacions amb `RECURRENCE-ID`. Mantén el mateix fus horari al rellotge i al client, especialment per als actes de tot el dia.

S’accepten fitxers i respostes de fins a 2 MiB en UTF-8. Cada lectura processa fins a 4.000 components i 2.000 ocurrències per font, amb un límit de passos i de temps per a sèries molt denses. S’ometen les freqüències de segons. Les tasques `VTODO` i les alarmes `VALARM` no es converteixen en cites.

Per descobrir col·leccions s’utilitza `PROPFIND` amb [current-user-principal](https://www.rfc-editor.org/rfc/rfc5397.html), `calendar-home-set` i, si cal, [`/.well-known/caldav`](https://www.rfc-editor.org/rfc/rfc6764.html). La lectura es fa amb [CalDAV calendar-query](https://www.rfc-editor.org/rfc/rfc4791.html#section-7.8), acotada al període de consulta. Si la llista és buida, prova l’adreça completa de la col·lecció i comprova que hi hagi cites dintre del període.
