"""The offline test only constructs requests. No credentials leave the process."""
import unittest

from web_calendar import prepare


class TaskTransport(unittest.TestCase):
    def setUp(self):
        self.body = "\r\n".join([
            "BEGIN:VCALENDAR", "VERSION:2.0", "BEGIN:VTODO",
            "UID:mica-0011223344556677@micaos", "DTSTAMP:20261217T090000Z",
            "SUMMARY:Comprar cafè", "END:VTODO", "END:VCALENDAR", ""
        ])
        self.payload = dict(op="putTodo", url="https://tasks.example.test:8443/caldav/feina/",
                            login="lab", password="fixture", member="mica-0011223344556677.ics",
                            etag="*", confirm=True, body=self.body)

    def rejected(self, **overrides):
        with self.assertRaises(ValueError):
            prepare({**self.payload, **overrides}, tasks=True)

    def test_isolated_transport(self):
        # Agenda remains read-only. The task path only permits its four operations.
        for op in ("putTodo", "todos", "delete"):
            with self.assertRaises(ValueError):
                prepare(dict(self.payload, op=op))
        for op in ("report", "ics", "delete", "POST", "MOVE", None):
            self.rejected(op=op)
        _, method, path, body, headers = prepare(dict(self.payload, op="todos"), tasks=True)
        self.assertEqual(method, "REPORT")
        self.assertEqual(path, "/caldav/feina/")
        self.assertEqual(headers["Depth"], "1")
        self.assertIn('name="VTODO"', body)
        self.assertNotIn("VEVENT", body)
        _, method, _, body, _ = prepare(dict(self.payload, op="list"), tasks=True)
        self.assertEqual(method, "PROPFIND")
        self.assertIn("supported-calendar-component-set", body)

    def test_conditional_create_and_update(self):
        target, method, path, body, headers = prepare(self.payload, tasks=True)
        self.assertEqual((target.hostname, target.port), ("tasks.example.test", 8443))
        self.assertEqual((method, path), ("PUT", "/caldav/feina/mica-0011223344556677.ics"))
        self.assertEqual(self.body.encode(), body)
        self.assertEqual(headers["If-None-Match"], "*")
        self.assertNotIn("If-Match", headers)
        self.assertNotIn("Depth", headers)
        _, _, path, _, headers = prepare(dict(self.payload, etag='"v1"', member="one.ics"), tasks=True)
        self.assertEqual(path, "/caldav/feina/one.ics")
        self.assertEqual(headers["If-Match"], '"v1"')
        self.assertNotIn("If-None-Match", headers)
        for tag in ('W/"v1"', '"v1"\r\nHeader: x', '"v1","v2"', "", None, 1):
            self.rejected(etag=tag)
        self.rejected(member="one.ics")
        for value in (False, None, "true", 1):
            self.rejected(confirm=value)

    def test_scope_and_body(self):
        for url in ("http://example.test/a/", "https://example.test/a", "https://example.test/a/?x=y",
                    "https://example.test/a/#b", "https://user@example.test/a/", "https://example.test/a/\r\n/"):
            self.rejected(url=url)
        for member in ("../a.ics", "https://other.invalid/b.ics", "%2Ff.ics", "a/b.ics", "note", "f.ics?extra"):
            self.rejected(member=member, etag='"v1"')
        for prop in ("ATTENDEE:mailto:example@example.test", "ORGANIZER:test", "METHOD:REQUEST", "RRULE:FREQ=DAILY",
                     "RDATE:20261218", "EXDATE:20261218", "DURATION:PT1H", "RECUR\r\n RENCE-ID:20261217",
                     "BEGIN:VALARM\r\nEND:VALARM", "END:VTODO\r\nBEGIN:VTODO", "\0", "X-LONG:"+"x"*24576):
            self.rejected(body=self.body.replace("SUMMARY:", prop+"\r\nSUMMARY:"))
        self.rejected(body=self.body.replace("VTODO", "VEVENT"))


if __name__ == "__main__":
    unittest.main()
