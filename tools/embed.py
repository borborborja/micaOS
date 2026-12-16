"""Generate an embedded, compressed, network-independent settings page."""
from pathlib import Path
import gzip
from sign_ota import prepare
from atelier import portal
from package_installer import firmware_version

prepare(firmware_version())

root = Path(__file__).resolve().parents[1]
html = portal().encode("utf-8")
(root / "build/portal.html").write_bytes(html)
payload = gzip.compress(html, compresslevel=9, mtime=0)
output = root / "build/mica/include/mica_portal.h"
output.parent.mkdir(parents=True, exist_ok=True)
table = "static const unsigned char portal_html[] = {\n" + "\n".join(
    ",".join(str(byte) for byte in payload[i:i+32]) + "," for i in range(0, len(payload), 32)) + "\n};\n"
if not output.exists() or output.read_text() != table:
    output.write_text(table)
