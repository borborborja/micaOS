# Configura el botó BOOT

Pots fer que dos clics obrin l’app que fas servir cada dia, tres clics canviïn d’esfera i una pulsació llarga et permeti parlar amb OpenClaw. Cada gest té el seu selector. Qualsevol dels tres admet qualsevol destinació de la taula.

![Ajustos del rellotge i les tres dreceres amb la pulsació llarga assignada a Ordre de veu](previews/dreceres.png)

## On es canvia

- **Al rellotge**, obre el [panell de dreceres](gestos.md), entra a **Ajustos** i llisca fins a **Botó BOOT**. També hi arribes a **Ajustos → Personalitza → Botó BOOT**. Toca la meitat esquerra o dreta de cada fila per recórrer les opcions. Després de **Cap acció** hi ha la **Llanterna** i les apps instal·lades. Des d’**Assistent**, un sol toc a «−» arriba a l’última app instal·lada. Es desa automàticament.
- **A Mica Web**, per a la Mica virtual, obre **Ajustos → Botó BOOT · dreceres**, tria els tres valors i prem **Aplica al rellotge virtual**. Prova’ls al botó BOOT que hi ha al costat de l’esfera. [Desa el perfil](mica-web.md) si vols recuperar la configuració després de tancar. En transferir-la al rellotge per USB o Bluetooth, selecciona els ajustos i les apps de destinació que faltin.
- **Per canviar només el botó del rellotge físic des de [Mica Web](connexions.md)**, connecta’l a **Connecta → Bluetooth → Botó BOOT**. A **Menú** del Taller físic, comprova els tres valors llegits del dispositiu, prem **Desa les dreceres** i confirma la petició a la pantalla de la Mica. Es tornen a llegir els valors per comprovar el canvi.
- **Amb el punt d’accés de la Mica**, obre **Panell web** al rellotge, segueix els dos QR i entra amb el PIN. Ves a **Ajustos → Botó BOOT · dreceres** i prem **Desa els ajustos**. Acaba la sessió per desconnectar el punt d’accés i provar els gestos. Aquesta via funciona sense Web Bluetooth.
- **Amb Mica Pocket**, connecta el dispositiu i obre **Taller → Menú → Botó BOOT**. Desa i confirma al rellotge.
- **A l’instal·lador USB**, obre el formulari de personalització i el desplegable **Gestos de l’esfera i botó BOOT**. El valor **Conserva la drecera** manté el gest anterior. Si tries una app escriu-ne l’identificador, com `pot` o `ritme`. Per triar-la pel nom, utilitza el Taller físic o el panell.
- **Sense placa**, a la [demo sense connexió](https://borborborja.github.io/micaOS/Prova-micaOS.html#boto), obre **Ajustos → Botó BOOT**. Els tres selectors canvien el rellotge virtual al moment. Si canvies una drecera a la pantalla circular, el selector també canvia. Per provar els gestos, torna a l’esfera i prem el botó BOOT del costat dret. La veu és simulada. També pots obrir la [demo del panell](https://borborborja.github.io/micaOS/Prova-micaOS.html#panell). Amb **Desa el perfil** pots portar les dreceres al Mac.

## Gestos i valors inicials

| Gest | Valor de fàbrica | Quan s’executa |
|---|---|---|
| Dos clics | Assistent | Quan han passat més de 360 ms des del segon alliberament sense un tercer clic |
| Tres clics | Menú d’apps | En deixar anar el tercer clic |
| Pulsació llarga | No molestis | Un cop, quan s’arriba als 950 ms amb el botó premut |

Si actualitzes des de la RC7, es conserven les tres dreceres. Des de la RC6 es conserva la drecera de doble clic i les altres dues prenen els valors de fàbrica. Per desactivar un gest, selecciona **Cap acció**.

Entre deixar anar i tornar a prémer disposes de 360 ms. Si mantens premut el segon o el tercer clic fins al llindar, guanya la pulsació llarga. Un clic curt sol apaga la pantalla quan s’acaba l’espera. En repòs, prem **BOOT** una sola vegada per entrar o veure el PIN o el patró. **PWR** conserva el control del bloqueig, l’encesa i la gravadora. La combinació per entrar al carregador d’arrencada amb el cable USB continua igual.

## Menú d’apagada

Amb el rellotge engegat i USB beta 4, mantén premuts **BOOT i PWR** alhora fins que aparegui el menú, aproximadament un segon i mig. Deixa anar els dos botons de seguida. Llisca el control vermell cap a la dreta per apagar. També pots tocar **Cancel·la**. Evita mantenir premut PWR quan ja ha sortit el menú, perquè el controlador d’alimentació té una funció d’apagada forçada independent.

Pots obrir el mateix menú amb el botó vermell del panell de dreceres. Amb la Mica desbloquejada també hi trobaràs **Bloqueja** i **Bluetooth**. Si estàs gravant, transferint dades o instal·lant una actualització, acaba l’operació abans d’apagar.

## Què pot fer cada gest

| Codi | Opció | Resultat |
|---|---|---|
| 0 | Assistent | Obre l’assistent. Per parlar, utilitza el control de veu de la sessió. |
| 1 | Gravadora | Obre la pantalla de notes d’àudio. |
| 2 | Avui | Mostra el resum del dia. |
| 3 | Rellotges | Accés a l’alarma, el temporitzador i el cronòmetre. |
| 4 | Ordre de veu | Inicia un torn de veu si hi ha connexió i permís. |
| 5 | Temps | Obre la previsió. |
| 6 | Música | Obre el reproductor. |
| 7 | Òrbita | Obre el joc. |
| 8 | Bluetooth | Obre la gestió de la connexió. |
| 9 | Panell web | Obre la configuració del punt d’accés. |
| 10 | Ajustos | Obre la llista de configuració. |
| 11 | Menú d’apps | Mostra la llista d’aplicacions. |
| 12 | Esfera següent | Avança per les integrades i les instal·lades, saltant els espais lliures. |
| 13 | No molestis | Activa o desactiva el silenci de les notificacions. |
| 14 | Estalvi de bateria | Alterna el mode d’estalvi. |
| 15 | Cap acció | Consumeix el gest sense executar una ordre. |
| 16 | App | Obre una miniapp, Casa, una app [MICA2](mica2.md) o una app integrada pel seu identificador. Hi ha la llanterna (`llanterna`) i, des de la RC11, el [Calendari](calendari.md) (`calendari`). |

El [panell de dreceres](https://borborborja.github.io/micaOS/Prova-micaOS.html#dreceres) també permet executar les tres accions amb un toc. Prem **Dreceres** o llisca cap a l’esquerra i toca la fila que vulguis. Si toques **Ordre de veu**, torna a prémer BOOT un cop per enviar.

Si retires una còpia pròpia de la llanterna, l’accés torna a obrir la llanterna integrada. [Funcionament i personalització](gestos.md).

Si retires qualsevol altra app, la drecera conserva l’identificador i indica que falta l’app. Si instal·les una altra app al mateix espai, el gest continua reservat a l’original. Pots substituir la drecera o reinstal·lar l’app amb el mateix identificador. Revisa sempre l’autor i el fitxer que instal·les.

## Com enviar una ordre de veu

1. Configura [OpenClaw](openclaw.md) i comprova que funciona des de l’assistent. Al navegador, dona permís al micròfon quan se’t demani. Tria resposta escrita o parlada a l’assistent.
2. Assigna **Ordre de veu** al gest que prefereixis. Si vols obrir la pantalla i triar tu quan parlar, selecciona **Assistent**.
3. Amb **pulsació llarga**, mantén BOOT premut fins que aparegui l’indicador d’escolta, parla i deixa’l anar per enviar. Si el deixes anar abans que comenci l’escolta, es cancel·la l’inici automàtic.
4. Amb **doble o triple clic**, espera l’indicador, parla i torna a prémer BOOT una vegada per enviar. El límit del torn és de 15 segons amb el telèfon o el Mac i de 22 segons en el mode de mantenir premut per Wi-Fi.

Quan falta el telèfon i hi ha un pont Wi-Fi configurat, la Mica mostra l’avís de consum i demana confirmació. Inicia el torn quan la connexió estigui a punt. Si falta la connexió, el permís o la configuració, la petició inicial caduca i el micròfon queda sense armar. En una conversa oberta, BOOT és el control de veu de la conversa.

## Prioritats i comprovació

El bloqueig, despertar la pantalla, aturar una alarma, les confirmacions, les transferències, el panell i els controls d’una sessió d’àudio tenen prioritat. Les dreceres funcionen amb la Mica activa i desbloquejada. Una app de tercers no pot reassignar el botó ni invocar el micròfon.

Per comprovar una configuració, instal·la **El pot** al [Taller](https://borborborja.github.io/micaOS/Prova-micaOS.html#crea), assigna-li dos clics i tria **Esfera següent** per a tres clics. Des de l’esfera, fes tres clics ràpids. Canvia l’esfera una vegada i El pot queda tancat. Ara fes dos clics i espera una mica més d’un terç de segon. S’ha d’obrir El pot. Fes la prova de veu només quan vulguis parlar amb l’assistent.

Si desenvolupes un client, consulta el [protocol de les dreceres](mic2.md).
