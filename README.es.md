<p align="center"><a href="README.md">English</a> &nbsp;·&nbsp; <strong>Español</strong> &nbsp;·&nbsp; <a href="README.ca.md">Català</a></p>

[![micaOS 1.0 · Un asistente de voz en tu muñeca](docs/showcase/mica-es.webp)](https://borborborja.github.io/micaOS/es.html)

<p align="center"><a href="https://borborborja.github.io/micaOS/Prova-micaOS.html?lang=es"><strong>Probar el reloj</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/micaOS/install.html?lang=es"><strong>Instalar por USB</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/micaOS/Mica-Web.html?lang=es"><strong>Mica Web</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/fdroid/#cat.micaos.android"><strong>Android · F-Droid</strong></a> &nbsp; · &nbsp; <a href="https://github.com/borborborja/micaOS/releases/tag/micaOS-v1.0.0"><strong>Descargar la 1.0.0</strong></a></p>

**micaOS es un sistema operativo de código abierto para el reloj [Waveshare ESP32-S3 Touch AMOLED 1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C).** Mantén pulsado el micrófono de la esfera, pregunta a qué hora sale el tren y después «¿Y el siguiente?». Verás toda la conversación en el reloj. Si sales sin el móvil, puedes grabar notas, consultar la agenda guardada y hablar con tu nodo de OpenClaw por Wi-Fi.

**¿Todavía no tienes la placa?** [Abre el simulador](https://borborborja.github.io/micaOS/Prova-micaOS.html?lang=es) y desliza el dedo por la esfera. Usa la interfaz del reloj con datos de ejemplo. Puedes probarla sin instalar nada.

## Habla desde la esfera

<p align="center">
  <a href="docs/showcase/agent-gala-es.png"><img src="docs/showcase/agent-gala-es.png" width="23%" alt="Gala en la esfera con un acceso al agente principal"></a>
  <a href="docs/showcase/agent-speaking-es.png"><img src="docs/showcase/agent-speaking-es.png" width="23%" alt="La Mica escucha una pregunta por Bluetooth"></a>
  <a href="docs/showcase/chat-thread-es.png"><img src="docs/showcase/chat-thread-es.png" width="23%" alt="Una segunda pregunta sobre el próximo tren en el mismo chat"></a>
  <a href="docs/showcase/recording-es.png"><img src="docs/showcase/recording-es.png" width="23%" alt="Grabación de una nota de voz con dos marcas"></a>
</p>

- **Reconoce a cada asistente por su mascota.** Configura hasta tres perfiles. Cambia de agente tocando una mascota lateral o el nombre que aparece encima del chat. Cada agente de OpenClaw conserva su propia conversación.
- **Habla o escribe.** Lee el hilo, consulta las tareas que comunica el agente y elige cuánto tiempo se guarda el historial en el reloj. Para las notas de voz, elige entre [Whisper en Android y la transcripción en tu servidor OpenClaw](docs/openclaw-node.md#idiomes-i-transcripció). Puedes seleccionar uno o dos idiomas independientemente del idioma de la pantalla.
- **Usa el mismo nodo con o sin móvil.** Da prioridad al Bluetooth de Pocket y deja que la Mica use una red Wi-Fi conocida de 2,4 GHz cuando te alejes. También puedes configurar otro proveedor o un servidor propio en Pocket. Esos perfiles necesitan el móvil.

## Un reloj a tu medida

<p align="center">
  <a href="docs/previews/pocket-home-v1.png"><img src="docs/previews/pocket-home-v1.png" width="29%" alt="Pantalla de inicio de Pocket con Bluetooth, Wi-Fi y notificaciones"></a>
  <a href="docs/previews/pocket-cataleg.png"><img src="docs/previews/pocket-cataleg.png" width="29%" alt="Catálogo de esferas para instalar en el reloj"></a>
  <a href="docs/previews/pocket-pets.png"><img src="docs/previews/pocket-pets.png" width="29%" alt="Taller para asignar una mascota a cada asistente"></a>
</p>

**[Mica Pocket](https://borborborja.github.io/fdroid/#cat.micaos.android)** reúne la configuración, el catálogo y el taller en una sola aplicación para Android 13 o posterior. La app está en catalán. En el reloj puedes elegir castellano, catalán, inglés o italiano.

| Función | Qué puedes hacer |
| --- | --- |
| [Esferas, mascotas y apps](docs/cataleg.md) | Explora el catálogo por Wi-Fi, añade un repositorio o instala un archivo desde Pocket. En el [taller](docs/taller.md) puedes diseñar una esfera e importar una mascota con acabado suave o pixelado. |
| [Notas de voz](docs/copies-audio.md) | Graba sin conexión, marca momentos importantes y vuelve a escucharlos. Guarda copias en Android o WebDAV. |
| [Agenda](docs/calendari.md) | Elige calendarios, programa alarmas, consulta el tiempo y añade [tareas o un temporizador Pomodoro](docs/pomodoro-tasques.md) a la pantalla de inicio. |
| [Notificaciones](docs/notificacions.md) | Decide qué aplicaciones de Android llegan al reloj. Lee, descarta o responde desde la muñeca cuando la aplicación lo permita. |
| [Botones y pantalla](docs/boto.md) | Asigna accesos directos, enciende la pantalla al levantar la muñeca y elige cuánto esperar antes de pedir el PIN o el patrón. |
| [Home Assistant](docs/casa.md) | Fija un control en la esfera, activa una escena o consulta una imagen de la cámara. |

<details>
<summary><strong>Ver más esferas del reloj</strong></summary>

<p align="center">
  <a href="docs/previews/charge-aire_litoral.png"><img src="docs/previews/charge-aire_litoral.png" width="23%" alt="Aire · Litoral con indicador de carga"></a>
  <a href="docs/showcase/analog-es.png"><img src="docs/showcase/analog-es.png" width="23%" alt="Esfera analógica"></a>
  <a href="docs/showcase/matrix-es.png"><img src="docs/showcase/matrix-es.png" width="23%" alt="Matriz de puntos"></a>
  <a href="docs/showcase/halo-es.png"><img src="docs/showcase/halo-es.png" width="23%" alt="Esfera digital con previsión del tiempo"></a>
</p>

</details>

## Instalación y actualización

**¿Ya tienes micaOS en el reloj?** Abre [Mica Web](https://borborborja.github.io/micaOS/Mica-Web.html?lang=es) y conecta la Mica por [USB](https://borborborja.github.io/micaOS/Mica-Web.html?lang=es#usb) o [Bluetooth](https://borborborja.github.io/micaOS/Mica-Web.html?lang=es#bluetooth). Puedes cambiar los ajustes, instalar esferas y hacer una copia del reloj sin el móvil. Para recibir notificaciones de Android necesitas Pocket.

1. **Comprueba el modelo.** Esta versión es para la **1.75C** con pantalla redonda de 466 × 466, 32 MiB de memoria flash y 8 MiB de PSRAM. Verifica la referencia en la placa o en la caja.
2. **Primera instalación.** Conecta un cable USB-C de datos y abre el [instalador](https://borborborja.github.io/micaOS/install.html?lang=es) en Chrome o Edge de escritorio. Pulsa **Hacer copia** y guarda la copia de 32 MiB en un lugar privado. Elige **Instalar por USB**, selecciona el mismo puerto y espera la verificación.
3. **Vincula el móvil o usa el navegador.** Instala Pocket desde [Borja · Apps en F-Droid](https://borborborja.github.io/fdroid/#cat.micaos.android) o descarga el [APK firmado](https://github.com/borborborja/micaOS/releases/download/micaOS-v1.0.0/Mica-Pocket-1.0.0.apk). Para configurar la Mica sin app, abre el panel web del reloj y sigue los dos códigos QR.

> **¿Vienes de la beta 20 de Pocket?** Actualiza la misma aplicación, desbloquea el reloj y pulsa **Rellotge → Comprova micaOS 1.0.0 · OTA**. Compara el código y confirma en la Mica. Esta vía funciona desde las betas 8 a 20 de Pocket. Con las anteriores, usa USB y selecciona **Actualitza i conserva les dades**. El formateo borra los datos.

El reloj también puede buscar [actualizaciones firmadas por Wi-Fi](docs/actualitzacions.md). Pocket permite [exportar los ajustes en JSON o incluir los archivos en un ZIP](docs/pocket-copies-ota.md), compartir la copia y elegir qué restaurar.

## Desarrollo y colaboración

Aquí encontrarás el [firmware](HaloWatch/), la [app de Android](companion/android/), los [proyectos de Apple](companion/apple/), el [gestor web](browser/), el [instalador](installer/) y el [simulador](simulator/). Para compilar, [prepara las herramientas](docs/desenvolupament.md) y ejecuta `tools/firmware.sh` para el reloj o `tools/android.sh` para Pocket.

[Guía de desarrollo](docs/desenvolupament.md) · [Formato de apps MICA2](docs/mica2.md) · [Privacidad](docs/privacitat.md) · [Resultados de las pruebas](docs/release-checks.md) · [Comunicar un problema](https://github.com/borborborja/micaOS/issues)

Las guías detalladas están en catalán. Si comunicas un problema, indica las versiones de la Mica y de Pocket y revisa el [diagnóstico](docs/diagnostic.md) antes de compartirlo. Mantén en privado las copias de seguridad y las claves de acceso.

Basado en [HaloWatch](https://github.com/PopaSpinka/HaloWatch). El código del proyecto se publica bajo [licencia MIT](LICENSE). Consulta los [créditos y las licencias de terceros](docs/credits.md).
