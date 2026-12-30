"""Create a separate Arduino build tree without modifying the release sources."""
from pathlib import Path
import shutil

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "build/qemu/sim"
for name in ("HaloWatch", "libraries"):
    if (OUT / name).exists():
        shutil.rmtree(OUT / name)
    shutil.copytree(ROOT / name, OUT / name)
halo = OUT / "libraries/Halo/src"
for filename in ("audio", "power", "touch", "display"):
    (halo / f"halo_{filename}.cpp").unlink()
shutil.copyfile(HERE / "hardware.cpp", halo / "hardware.cpp")
shutil.copyfile(HERE / "lab_serial.h", halo / "lab_serial.h")
# Keep both GPIO readers on one pin state. With QEMU's unconnected
# input, a permanent low level would trigger a phantom long press at boot.
for source, read in [(halo / "halo_frame.cpp", "gpio_get_level(GPIO_NUM_0)"),
                     (OUT / "HaloWatch/power.h", "digitalRead(0)"),
                     (OUT / "HaloWatch/openclaw.h", "digitalRead(0)")]:
    body = source.read_text()
    assert body.count(read) == 1
    source.write_text("extern int simulatedBootLevel;\n" + body.replace(read,"simulatedBootLevel"))
core = halo / "halo_core.cpp"
body = core.read_text()
assert body.count("while (Serial.available())")==1
body = body.replace("while (Serial.available())", "while (LabSerial::active?LabSerial::available():Serial.available())")
body = body.replace("const char ch = Serial.read();", "const char ch = LabSerial::active?LabSerial::read():Serial.read();")
core.write_text('#include "lab_serial.h"\n'+body)
device = OUT / "HaloWatch/src/device.cpp"
body = device.read_text()
shutil.copyfile(HERE / "wifi_station.h", device.with_name("wifi_station.h"))
assert body.count("const auto mobile=Phone::mobile();")==1
body = body.replace("const auto mobile=Phone::mobile();", "const auto mobile=RouteLab::selected?RouteLab::mobile:Phone::mobile();")
body = body.replace("bool ensureClock(unsigned timeoutMs) {", "bool ensureClock(unsigned timeoutMs) { if(RouteLab::selected)return true;")
i, j = body.index("static void usbStudio("),body.index("// Hash exactly")
device.write_text('#include <lab_serial.h>\n'+body[:i]+body[i:j].replace("Serial.","LabSerial::")+body[j:])
portable = OUT / "HaloWatch/src/portable.cpp"
portable.write_text('#include <lab_serial.h>\n' + portable.read_text().replace("Serial.", "LabSerial::"))
# The isolated opt-in beta guest emulates the preceding Pocket serial, so it
# can receive the actual current candidate. No production trust anchor changes.
ota = OUT / "HaloWatch/src/pocket_update.h"
ota.write_text(ota.read_text().replace("PocketBeta::version", "(PocketBeta::version-1)"))
phone = OUT / "HaloWatch/src/phone.cpp"
body = phone.read_text()
flat = "ble_hs_mbuf_to_flat(ctx->om,buf,sizeof(buf)-1,&n)"
assert body.count(flat)==1 and body.count("auto handle=conn.load();")==1
body = body.replace(flat, "(LabSerial::gatt?LabSerial::packet(buf,&n):"+flat+")")
assert body.count("ble_att_mtu(handle)") == 1
body = body.replace("ble_att_mtu(handle)", "(LabSerial::gatt?185:ble_att_mtu(handle))")
body = body.replace("auto handle=conn.load();", "auto handle=conn.load(); if(LabSerial::gatt)return LabSerial::notify(p,n);")
shutil.copyfile(HERE / "lab_gatt.h",phone.with_name("lab_gatt.h"))
phone.write_text('#include <lab_serial.h>\n'+body+'\n#include "lab_gatt.h"\n')
# The instrumented image uses the same UART1 relay for DAV as for Casa.
# Only substitute radio association. Keep the ESP-IDF TLS + HTTP client,
# streamed recorder, policy, approvals, NVS and LittleFS untouched.
platform = OUT / "HaloWatch/src/backup_platform.h"
body = platform.read_text()
assert body.count("Mica::Wireless::join(stop,16500)") == body.count("Mica::Wireless::leave()") == 1
body = body.replace("Mica::Wireless::join(stop,16500)", "Casa::Radio::joinDav(stop)")
body = body.replace("Mica::Wireless::leave()", "Casa::Radio::leave()")
platform.write_text('#include "casa_radio.h"\nnamespace Casa::Radio {bool joinDav(bool (*)());}\n' + body)
archive = platform.with_name("backup.cpp")
body = archive.read_text()
assert body.count("  finished=true;") == 1
diagnostic = r'''  esp_rom_printf("MICA DAV worker issue=%u stack=%u internal=%u low=%u\n",unsigned(q->result),
    unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
    unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)));
  finished=true;'''
archive.write_text('#include <esp_rom_sys.h>\n' + body.replace("  finished=true;", diagnostic))
# Feed the real HTTPS download worker over the same opaque relay. These
# substitutions exist only in the temporary QEMU build, never in the release.
online = platform.with_name("online_update.cpp")
body = online.read_text()
for before, after in (
    ("Wireless::join(stopped,16500)", "Casa::Radio::joinDav(stopped)"),
    ("Wireless::leave()", "Casa::Radio::leave()"),
    ("options.url=Trust::updateUrl;", 'options.url="https://127.0.0.1:8123/latest.mica";'),
    ("namespace Mica::Online {", "namespace Mica::Online {\nuint32_t testInstalled=Trust::minimum,testStack,testLow;"),
    ("newer(result.revision,Trust::minimum)", "newer(result.revision,testInstalled)"),
    ("const auto code=Update::stage", "unsigned received=0;\n    const auto code=Update::stage"),
    ("return read(p,n);", "if(!read(p,n))return false;received+=n;return true;"),
    ("if(code==Update::Result::Storage)", 'esp_rom_printf("MICA OTA NET received=%u stage=%d complete=%d\\n",received,int(code),int(esp_http_client_is_complete_data_received(client)));\n    if(code==Update::Result::Storage)'),
    # Publish with the result, under the same state guard. Only the test
    # client prints the measurement, so the two cores can't mix UART lines.
    ("    info=result;", '    testStack=uxTaskGetStackHighWaterMark(nullptr);\n    testLow=heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);\n    info=result;')):
    assert body.count(before)==1, before
    body = body.replace(before,after)
online.write_text('#include "casa_radio.h"\n#include <esp_rom_sys.h>\nnamespace Casa::Radio {bool joinDav(bool (*)());}\n'+body)
# The catalogue uses the same opaque relay, including the production
# ESP-IDF client, trust verification, bounded HTTP reader and package checks.
catalogue = platform.with_name("catalogue.cpp")
body = catalogue.read_text()
for before, after in (
    ("Wireless::join(stopped,16500)", "Casa::Radio::joinDav(stopped)"),
    ("Wireless::leave()", "Casa::Radio::leave()"),
    # Emit the sample before handing control back to the UI. Otherwise the
    # diagnostic can interleave with the next step on the other guest CPU.
    ("  release();\n}", '  esp_rom_printf("MICA REPO stack=%u low=%u\\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)));\n  release();\n}')):
    assert body.count(before)==1, before
    body = body.replace(before,after)
catalogue.write_text('#include "casa_radio.h"\n#include <esp_rom_sys.h>\nnamespace Casa::Radio {bool joinDav(bool (*)());}\n'+body)
# Observe the budget passed through the SDK link. A core upgrade that
# renames the helper or bypasses our wrapper must fail the panel test.
cleanup = platform.with_name("cleanup.cpp")
body = cleanup.read_text()
call = "  return __real_xTaskCreatePinnedToCore("
assert body.count(call)==1
cleanup.write_text('#include <atomic>\nstd::atomic<unsigned> labCleanupBytes;\n' +
    body.replace(call,'  if(name && !strcmp(name,"prvTaskDeleteWithCapsTask")) labCleanupBytes=bytes;\n'+call))
sketch = OUT / "HaloWatch/HaloWatch.ino"
for test in ("scenario.h", "portal_client.h", "home_client.h", "usb_client.h", "dav_client.h", "online_client.h", "catalogue_client.h", "node_client.h"):
    shutil.copyfile(HERE / test, sketch.with_name(test))
shutil.copyfile(HERE / "routes.h", sketch.with_name("routes.h"))
shutil.copyfile(HERE / "screen_lab.h", sketch.with_name("screen_lab.h"))
shutil.copyfile(HERE / "panel_radio.cpp", sketch.parent / "src/panel_radio.cpp")
shutil.copyfile(HERE / "casa_radio.cpp", sketch.parent / "src/casa_radio.cpp")
shutil.copyfile(HERE / "node_radio.cpp", sketch.parent / "src/node_radio.cpp")
text = sketch.read_text()
assert text.count("void setup() {") == text.count("  Mica::poll();") == 1
text = text.replace("void setup() {", '#include "scenario.h"\nvoid setup() {')
text = text.replace("  Phone::poll();", "  if(!RouteLab::selected && !LabSerial::idlePhone)Phone::poll();")
text = text.replace("  Mica::poll();", "  if(NodeLab::selected())Mica::needsSync=false;\n  Mica::poll();")
text = text.replace("  Mica::poll();", "  if(LabSerial::selected() || DavClient::selected() || OnlineClient::selected() || CatalogueClient::selected())Mica::needsSync=false;\n  Mica::poll();\n  scenario();")
text = text.replace("static void update(float dt) {", "namespace NodeLab {void finger();bool visible(bool);}\nstatic void reminderCheck();\nstatic void update(float dt) {")
assert text.count("NodeScreen::review()") == text.count("  halo_finger_update();") == 1
text = text.replace("NodeScreen::review()", "NodeLab::visible(NodeScreen::review())")
text = text.replace("  halo_finger_update();", "  halo_finger_update();\n  NodeLab::finger();")
text = text.replace("  clocks_tick();", "  clocks_tick();\n  reminderCheck();")
sketch.write_text(text)
