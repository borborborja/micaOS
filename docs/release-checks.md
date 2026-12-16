# HaloWatch production checks

Run the [firmware workflow](https://github.com/borborborja/HaloWatch/actions/workflows/firmware.yml) and use the installer artifact from the exact commit being tested. The automated checks build for the 32 MB Waveshare ESP32-S3-Touch-AMOLED-1.75C with Arduino ESP32 3.3.11, validate translations and exercise the Chrome installer with a simulated serial device.

## First use and upgrade

1. On a stock 1.75C, use desktop Chrome and a USB data cable to install. Select the bundled music when testing a first installation. Watch the firmware verification finish, then confirm the watch boots on USB and on battery.
2. Walk through the gallery, watch face, demo weather, demo pages, music, display brightness and battery graph. Listen to the four music samples and check that brightness changes also survive a reboot. Test PWR lock and unlock, BOOT screen-off, Always On and touch or motion to wake.
3. Switch between Català, Castellano and English. Check accented letters, day and month, and the 24-hour and 12-hour formats. Confirm the selected language persists after disconnecting power and restarting.
4. Record a clip. Reinstall with Chrome with the music checkbox clear. Confirm the saved clip, language, brightness and existing music still work. If the device is unavailable on USB, test the [1.75C BOOT recovery procedure](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75C/FAQ).

## Recordings

1. Record ordinary speech and speak near each microphone in turn. Export the clip over USB, check each channel separately and listen for clipping, silence, channel duplication or breaks.
2. Check the local playback, clip selection, red recording indicator, deliberate deletion, and recording with the display off. Export a clip and verify the file with `ffprobe` or a WAV player. It should report PCM signed 16-bit little-endian, 24 kHz and two channels.
3. Make one continuous recording close to the available capacity and check that the final file plays and exports. Interrupt power during a separate recording and confirm the last completed audio is preserved after restarting. On an unavailable recordings partition, test the explicit two-tap initialization and verify the music library is still present.

## OpenClaw

1. Pair the bridge with a real Gateway configured for Realtime Talk and a live voice provider. Start a call from the watch and verify the connecting, listening, responding and speaking states, the waveform, the transcript and a spoken answer from the speaker. Test Catalan and Spanish with the interface set accordingly.
2. End calls with the screen button, by navigating away and with PWR or BOOT. Confirm the mic and Wi-Fi switch off. Interrupt the bridge and restart a call after the error. Try starting a call while the recorder is active and verify the recorder keeps its clip.

After the physical checks pass, the workflow can publish the `main` installer to a GitHub Pages site configured to deploy from GitHub Actions. Run the workflow manually and select its publish option.
