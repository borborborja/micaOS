<p align="center"><strong>English</strong> &nbsp;·&nbsp; <a href="README.es.md">Español</a> &nbsp;·&nbsp; <a href="README.ca.md">Català</a></p>

[![micaOS 1.0 · A voice assistant on your wrist](docs/showcase/mica-en.webp)](https://borborborja.github.io/micaOS/en.html)

<p align="center"><a href="https://borborborja.github.io/micaOS/Prova-micaOS.html?lang=en"><strong>Try the watch</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/micaOS/install.html?lang=en"><strong>Install via USB</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/micaOS/Mica-Web.html?lang=en"><strong>Mica Web</strong></a> &nbsp; · &nbsp; <a href="https://borborborja.github.io/fdroid/#cat.micaos.android"><strong>Android · F-Droid</strong></a> &nbsp; · &nbsp; <a href="https://github.com/borborborja/micaOS/releases/tag/micaOS-v1.0.0"><strong>Get 1.0.0</strong></a></p>

**micaOS is an open-source smartwatch OS for the [Waveshare ESP32-S3 Touch AMOLED 1.75C](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C).** Hold the microphone on the watch face, ask when the train leaves, then ask “And the next one?” Both turns stay in the same conversation. Leave your phone at home and you can still record notes, check your saved calendar and use a configured OpenClaw node over Wi-Fi.

**No board yet?** [Open the simulator](https://borborborja.github.io/micaOS/Prova-micaOS.html?lang=en) and swipe across the display. It runs the watch interface in your browser with sample data. The installer and the simulator are separate.

## A conversation on your wrist

<p align="center">
  <a href="docs/showcase/agent-gala-en.png"><img src="docs/showcase/agent-gala-en.png" width="23%" alt="Gala selected on the watch face, with a shortcut to the main agent"></a>
  <a href="docs/showcase/agent-speaking-en.png"><img src="docs/showcase/agent-speaking-en.png" width="23%" alt="Listening to a question over Bluetooth"></a>
  <a href="docs/showcase/chat-thread-en.png"><img src="docs/showcase/chat-thread-en.png" width="23%" alt="Following up about the next train in the same chat"></a>
  <a href="docs/showcase/recording-en.png"><img src="docs/showcase/recording-en.png" width="23%" alt="Recording a voice note with two markers"></a>
</p>

- **Pick an assistant by its pet.** Set up to three profiles. Tap a side character to switch agents, or use the name at the top of the chat. Each OpenClaw agent keeps its own conversation.
- **Speak or type.** Read the thread, see activity reported by the agent and choose how much history stays on the watch. For voice notes, use [Whisper on Android or transcription on your OpenClaw server](docs/openclaw-node.md#idiomes-i-transcripció). Choose one or two languages, independently of the display language.
- **Keep the same node.** Prefer Bluetooth via Pocket and use a known 2.4 GHz Wi-Fi network when the phone is away. Pocket can also use another provider or a server you run. Those profiles need the phone.

## Make the watch yours

<p align="center">
  <a href="docs/previews/pocket-home-v1.png"><img src="docs/previews/pocket-home-v1.png" width="29%" alt="Mica Pocket on Android with Bluetooth, Wi-Fi and notification controls"></a>
  <a href="docs/previews/pocket-cataleg.png"><img src="docs/previews/pocket-cataleg.png" width="29%" alt="The catalogue of downloadable watch faces"></a>
  <a href="docs/previews/pocket-pets.png"><img src="docs/previews/pocket-pets.png" width="29%" alt="Assigning a custom pet to an assistant in the workshop"></a>
</p>

**[Mica Pocket](https://borborborja.github.io/fdroid/#cat.micaos.android)** for Android 13+ brings setup, the catalogue and the workshop together. The Android screens above are in Catalan. The watch interface is available in English, Spanish, Catalan and Italian.

| On the watch | What you can do |
| --- | --- |
| [Faces, pets and apps](docs/cataleg.md) | Browse the catalogue over Wi-Fi, add a repository or install a file from Pocket. Draw a face, import a pet sprite sheet and choose a smooth or pixelated look in the [workshop](docs/taller.md). |
| [Voice notes](docs/copies-audio.md) | Record offline, mark key moments and play them back. Copy audio to Android or WebDAV. |
| [Your day](docs/calendari.md) | Sync selected calendars, set alarms, check the weather and add [tasks or a Pomodoro timer](docs/pomodoro-tasques.md) to the home screen. |
| [Notifications](docs/notificacions.md) | Pick Android apps individually. Read, dismiss or reply from the wrist when the source app supports it. |
| [Controls](docs/boto.md) | Assign button shortcuts, wake the screen by lifting your wrist, and choose a PIN or pattern with a separate lock delay. |
| [Home Assistant](docs/casa.md) | Pin a control to the watch face, run a scene or check a camera snapshot. |

<details>
<summary><strong>Show more watch faces</strong></summary>

<p align="center">
  <a href="docs/previews/charge-aire_litoral.png"><img src="docs/previews/charge-aire_litoral.png" width="23%" alt="Aire · Litoral with the charging indicator"></a>
  <a href="docs/showcase/analog-en.png"><img src="docs/showcase/analog-en.png" width="23%" alt="Analogue watch face"></a>
  <a href="docs/showcase/matrix-en.png"><img src="docs/showcase/matrix-en.png" width="23%" alt="Dot matrix face"></a>
  <a href="docs/showcase/halo-en.png"><img src="docs/showcase/halo-en.png" width="23%" alt="Digital clock with weather forecast"></a>
</p>

</details>

## Install or update

**Already running micaOS?** Open [Mica Web](https://borborborja.github.io/micaOS/Mica-Web.html?lang=en) and connect your watch via [USB](https://borborborja.github.io/micaOS/Mica-Web.html?lang=en#usb) or [Bluetooth](https://borborborja.github.io/micaOS/Mica-Web.html?lang=en#bluetooth). You can change settings, install watch faces and back up your watch without a phone. To forward Android notifications, use Pocket.

1. **Check the hardware.** This build targets the **1.75C** only, with a 466 × 466 round display, 32 MiB flash and 8 MiB PSRAM. Check the exact model on the board or box.
2. **First installation.** Connect a USB-C data cable, open the [installer](https://borborborja.github.io/micaOS/install.html?lang=en) in desktop Chrome or Edge and choose **Back up**. Keep the 32 MiB backup private. Select **Install via USB**, choose the same port and wait for verification.
3. **Pair or go phone-free.** Install Pocket from [Borja · Apps on F-Droid](https://borborborja.github.io/fdroid/#cat.micaos.android) or the [signed APK](https://github.com/borborborja/micaOS/releases/download/micaOS-v1.0.0/Mica-Pocket-1.0.0.apk). To configure without an app, open the watch’s web panel and follow the two QR codes.

> **Upgrading from Pocket beta 20?** Update the existing Android app, unlock the watch and tap **Rellotge → Comprova micaOS 1.0.0 · OTA**. Check the code on the watch and confirm. Pocket betas 8–20 support this route. For earlier Pocket betas use USB and select **Actualitza i conserva les dades**. Formatting erases your data.

The watch can also check for [signed Wi-Fi updates](docs/actualitzacions.md). Pocket can [export settings as JSON or include files in a ZIP](docs/pocket-copies-ota.md), share the archive and restore selected items.

## Build and contribute

The [firmware](HaloWatch/), [Android app](companion/android/), [Apple projects](companion/apple/), [web manager](browser/), [installer](installer/) and [simulator](simulator/) live in this repository. For a local firmware build, follow the [toolchain setup](docs/desenvolupament.md) and run `tools/firmware.sh`. Use `tools/android.sh` for Pocket.

[Developer guide](docs/desenvolupament.md) · [MICA2 app format](docs/mica2.md) · [Privacy](docs/privacitat.md) · [Test results](docs/release-checks.md) · [Report an issue](https://github.com/borborborja/micaOS/issues)

The detailed guides are in Catalan. When reporting an issue, include the watch and Pocket versions and a reviewed [diagnostic report](docs/diagnostic.md). Keep your backups and access tokens private.

Built on [HaloWatch](https://github.com/PopaSpinka/HaloWatch). Project code is available under the [MIT license](LICENSE). See [credits and third-party licenses](docs/credits.md).
