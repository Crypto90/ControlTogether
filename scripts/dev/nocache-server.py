#!/usr/bin/env python3
# A static server for trying the page while it changes: every answer says "no-store", so the
# browser never keeps an old module (python3 scripts/dev/nocache-server.py <port> <folder>).
import functools
import http.server
import sys


class NoCache(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()


port = int(sys.argv[1]) if len(sys.argv) > 1 else 8743
folder = sys.argv[2] if len(sys.argv) > 2 else 'web'
http.server.ThreadingHTTPServer(('127.0.0.1', port), functools.partial(NoCache, directory=folder)).serve_forever()
