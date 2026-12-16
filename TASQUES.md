# micaOS · Tasques del 16 de desembre de 2026

Seguiment de la versió candidata per a la Waveshare ESP32-S3 Touch AMOLED 1.75C. Les proves de programari i les de placa física es registren per separat.

## 1. Alarmes compartides amb el telèfon

- [x] Crear i editar alarmes compartides entre Mica Pocket i el rellotge. Conservar les hores programades si cau la connexió.
- [x] Quan sonin, aturar o ajornar la mateixa alarma als dos costats, encara que una ordre arribi tard o es repeteixi.
- [x] Triar on sona, el so del rellotge i l'avís visual. Oferir vibració al mòbil quan sigui compatible. La [placa de sèrie](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75C/blob/main/hardware/schematic/ESP32-S3-Touch-AMOLED-1.75C-schematic.pdf) no documenta cap motor de vibració.
- [x] Explicar l'abast dels permisos per a les alarmes de les altres aplicacions.
- [ ] Verificar amb maquinari real el so, la suspensió, l'aturada bilateral i la reconnexió.

[Guia i límits de les alarmes](docs/pocket.md). Proves superades amb Android 14 emulat, una altra app d’alarma de prova, calendari en Swift i simulador web. Pendent validar en un iPhone i en un telèfon Android físic.

## 2. OpenClaw Realtime i connexió autònoma

- [x] Configurar el servei Realtime del mateix OpenClaw. Triar entre llegir la resposta i sentir la veu del servei.
- [x] Mostrar l'estat i la causa dels errors. Recuperar la connexió sense duplicar preguntes ni accions.
- [x] Permetre la connexió per Wi-Fi quan falti el mòbil. Avisar del consum i apagar la ràdio quan ja no calgui.
- [x] Verificar text, veu, interrupció i pèrdua d'enllaç en un Gateway de proves.
- [ ] Verificar a la placa els micròfons, l'altaveu, el canvi de ràdio i el consum.

[Configuració, permisos i modes de resposta](docs/openclaw.md#openclaw-realtime). Gateway OpenClaw real amb proveïdor de veu simulat. Verificats el client Apple a macOS i Android per Bluetooth emulat. Pendent validar l’àudio amb un proveïdor de producció.

## 3. Home Assistant sense telèfon

- [ ] Instal·lar i desinstal·lar l'app des del Taller. Configurar el servidor, les entitats i una credencial revocable.
- [ ] Connectar el rellotge directament a Home Assistant per Wi-Fi, consultar estats i controlar les entitats triades.
- [ ] Afegir i treure un giny que s'obre lliscant des de l'esfera.
- [ ] Verificar permisos, errors de xarxa, accions i eliminació de les dades amb un servidor aïllat.
- [ ] Verificar a la placa la navegació tàctil i la connexió a la xarxa domèstica.

Vegeu també les [proves de versió](docs/release-checks.md) i el [Taller de mascotes i miniapps](docs/taller.md).
