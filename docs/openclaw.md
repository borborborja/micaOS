# HaloWatch and OpenClaw Realtime Talk

**Gallery → OpenClaw** opens a voice call directly from the watch. The display shows the Wi-Fi and call status, a level animation driven by the microphone or speaker, the elapsed time and the latest transcript excerpt. Pick English, Spanish or Catalan under **Settings → Language** to set the watch interface and requested voice-session language.

The watch sends 24 kHz mono audio mixed from both microphones. It pauses its microphone stream while playing a reply and briefly afterward so that the speaker does not feed its own voice back. To end the call, tap the bottom button or leave the screen. The watch enables Wi-Fi when you start a call and turns it off at the end.

## Set up the bridge

The bridge runs beside the OpenClaw Gateway or on a machine that can reach it. It pairs as a device with the `operator.talk` scope and keeps the Gateway credential on the bridge host. Connect the watch to a 2.4 GHz Wi-Fi network that can reach the bridge's address and port. Use a reserved IPv4 address or a DNS name available to the watch.

1. Install Python 3.9 or later and run these commands from the HaloWatch repository. Replace `192.168.1.50` with the bridge address.

   ```sh
   python3 -m venv .venv
   .venv/bin/python -m pip install -r tools/openclaw/requirements.txt
   .venv/bin/python tools/openclaw/bridge.py init --host 192.168.1.50
   ```

2. In your OpenClaw Gateway, configure a realtime voice provider for **Talk** and choose `gateway-relay` as its transport. Check the [Talk setup](https://docs.openclaw.ai/nodes/talk) for provider credentials, models and the agent consult options.
3. Run the bridge check with the Gateway token in the environment. The first check may prompt you to pair the bridge. On the Gateway host, run `openclaw devices list`, verify the HaloWatch bridge device, and run `openclaw devices approve <request-id>`. Repeat the check. If the Gateway issues a device token, the bridge saves it for later starts. A Gateway that accepts the local bridge using the shared token can omit the device token. In that case keep `OPENCLAW_GATEWAY_TOKEN` available when running `check` or `serve`. [OpenClaw device pairing](https://docs.openclaw.ai/cli/devices)

   ```sh
   .venv/bin/python tools/openclaw/bridge.py check
   ```

   The default URL is `ws://127.0.0.1:18789`. For a remote Gateway, pass `--gateway-url wss://your-gateway.example` to both `check` and `serve`. A remote Gateway needs a trusted TLS certificate.

4. Connect the watch by USB and unlock it. Close any other program using the serial port, and replace the example serial device with your watch's port. The tool asks for the Wi-Fi password without echoing it to the terminal.

   ```sh
   .venv/bin/python tools/openclaw/bridge.py provision --serial /dev/cu.usbmodem101
   ```

5. Launch the bridge and start a call on the watch. It normally uses the dedicated `agent:main:halowatch` OpenClaw session key. Use `--session` if your Gateway has a different agent ID or you want the call to use a specific conversation. An alternative TCP port must match in `provision` and `serve`.

   ```sh
   .venv/bin/python tools/openclaw/bridge.py serve
   ```

`check` verifies pairing and Gateway method availability. A first call verifies the configured provider and audio path. If the watch displays a pairing or Talk error, check the bridge terminal and the Gateway's Talk configuration.

The bridge accepts one call at a time. The watch authenticates the bridge's TLS certificate against a bridge-specific CA installed over USB. Keep `~/.halowatch-openclaw` private, including the bridge key and device token. The watch stores its Wi-Fi and bridge credentials in ESP32 NVS. A new hostname or bridge identity requires provisioning the watch again.
