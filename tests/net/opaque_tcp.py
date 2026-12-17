"""Opaque UART1 relay for the disposable Xtensa test image."""
import asyncio


async def tunnel(reader, writer, port):
    """Frame a sequence of raw TCP connections. No HTTP, keys or TLS termination here."""
    async def length():
        return int.from_bytes(await reader.readexactly(2), "little")

    async def downstream(remote):
        try:
            while data := await remote.read(1024):
                writer.write(len(data).to_bytes(2, "little") + data)
                await writer.drain()
        except (ConnectionError, asyncio.IncompleteReadError):
            pass
        writer.write(b"\x00\x00")
        await writer.drain()

    try:
        while await length() == 65535:
            remote, sender = await asyncio.open_connection("127.0.0.1", port)
            transfer=asyncio.create_task(downstream(remote))
            try:
                while size := await length():
                    assert size<=1024
                    chunk=await reader.readexactly(size)
                    try:
                        sender.write(chunk)
                        await sender.drain()
                    except ConnectionError:
                        pass
            finally:
                sender.close()
                await transfer
    except (ConnectionError, asyncio.IncompleteReadError):
        pass
    finally:
        writer.close()
