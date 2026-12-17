#!/usr/bin/env python3
"""A pretend Canvas for the automatic tests. The Bearer token picks the answer:
submitted, unsubmitted, graded, late, pending_review, excused, missing, bad (401),
gone (404), html (sends you to a login page), boom (500), slow (25 s), acentos.
Usage: python3 tests/fake_canvas.py [port]"""
import http.server, os, sys, time

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures")
SUBS = {"submitted": "sub_submitted.json", "unsubmitted": "sub_unsubmitted.json", "graded": "sub_graded_no_file.json",
        "late": "sub_late.json", "pending_review": "sub_pending_review.json", "excused": "sub_excused.json",
        "missing": "sub_missing.json"}
ACENTOS = ('while(1);{"id":13,"submitted_at":null,"workflow_state":"unsubmitted","excused":false,'
           '"body":"Ensayo de Historia de M\u00e9xico \u2014 revisi\u00f3n, a\u00f1o \u00fanico","attempt":null}')


def fixture(name):
    with open(os.path.join(HERE, name), "rb") as f:
        return f.read()


class Canvas(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def send(self, code, body, kind="application/json; charset=utf-8", extra=None):
        if isinstance(body, str):
            body = body.encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        for k, v in (extra or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path = self.path.split("?")[0]
        auth = self.headers.get("Authorization", "")
        token = auth[7:] if auth.startswith("Bearer ") else ""
        if path == "/calendar.ics":
            return self.send(200, fixture("calendar.ics"), "text/calendar; charset=utf-8")
        if path == "/login/canvas":
            return self.send(200, fixture("login_page.html"), "text/html; charset=utf-8")
        if not path.startswith("/api/v1/"):
            return self.send(404, "not here", "text/plain")
        if token == "bad" or not token:
            return self.send(401, fixture("err_401.json"))
        if token == "gone":
            return self.send(404, fixture("err_404.json"))
        if token == "html":
            return self.send(302, "", "text/html", {"Location": "/login/canvas"})
        if token == "boom":
            return self.send(500, "<h1>Internal Server Error</h1>", "text/html")
        if token == "slow":
            time.sleep(25)
        if path == "/api/v1/users/self":
            return self.send(200, fixture("self.json"))
        if path == "/api/v1/planner/items":
            return self.send(200, fixture("planner.json"))
        if path.startswith("/api/v1/courses/") and "/quizzes/" in path:
            return self.send(200, fixture("quiz.json"))
        if path.endswith("/submissions/self"):
            if token == "acentos":
                return self.send(200, ACENTOS)
            if token in SUBS:
                return self.send(200, fixture(SUBS[token]))
        return self.send(404, fixture("err_404.json"))

    def log_message(self, fmt, *args):
        sys.stderr.write("fake canvas: " + fmt % args + "\n")


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    http.server.ThreadingHTTPServer(("127.0.0.1", port), Canvas).serve_forever()
