// The ESP32-S3 flasher stub sends a 4 KiB SLIP frame for each read, followed
// by a 16-byte digest at the end of each block. esptool-js 0.7.1 expands its
// receive array one byte at a time. Decode directly into one bounded packet
// during backups only. The original Transport still owns the serial reader.
export async function flashFrame(transport, timeout) {
  const end = performance.now() + timeout;
  const output = new Uint8Array(4096);
  let length = 0, started = false, escaped = false;
  while (performance.now() < end) {
    const bytes = transport.buffer;
    if (!bytes.length) {
      await new Promise(resolve => setTimeout(resolve, 1));
      continue;
    }
    // Consume this batch synchronously. An escape can span two Web Serial
    // chunks, and a digest can arrive in the same chunk as the last frame.
    for (let i = 0; i < bytes.length; i++) {
      let byte = bytes[i];
      if (!started) {
        if (byte !== 0xc0) throw Error("Invalid SLIP header");
        started = true;
        continue;
      }
      if (escaped) {
        if (byte === 0xdc) byte = 0xc0;
        else if (byte === 0xdd) byte = 0xdb;
        else throw Error("Invalid SLIP escape");
        escaped = false;
      } else if (byte === 0xdb) {
        escaped = true;
        continue;
      } else if (byte === 0xc0) {
        if (!length) throw Error("Empty flash packet");
        transport.buffer = bytes.subarray(i+1);
        return output.subarray(0,length);
      }
      if (length === output.length) throw Error("Oversized flash packet");
      output[length++] = byte;
    }
    transport.flushInput();
  }
  throw Error("Incomplete USB flash frame");
}
