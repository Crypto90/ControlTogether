#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""A stand-in router for opening the ports while sharing (gui/src/coplayupnp.cpp).

It answers the UPnP search (SSDP) on the loopback interface only and the router's
WANIPConnection calls (SOAP over HTTP on 127.0.0.1), keeps its own list of
forwardings and writes down every call. Each scenario starts it the way it needs,
runs build/gui/coplayupnp-test --router against it and checks what the router was
asked and what the test program says.

    python3 test/upnp/fake_igd.py build/gui/coplayupnp-test [scenario ...]

Nothing here reaches a real router: the search goes out on 127.0.0.1 only, the
program is told to use no router outside http://127.0.0.1:, and this router only
answers searches that come from 127.0.0.1.
"""

import http.server
import re
import socket
import struct
import subprocess
import sys
import threading
import time

SSDP_GROUP = '239.255.255.250'
SSDP_PORT = 1900
SERVICE = 'urn:schemas-upnp-org:service:WANIPConnection:1'

ERRORS = {
    401: 'Invalid Action',
    402: 'Invalid Args',
    606: 'Action not authorized',
    714: 'NoSuchEntryInArray',
    718: 'ConflictInMappingEntry',
    725: 'OnlyPermanentLeasesSupported',
}

DESCRIPTION = """<?xml version="1.0"?>
<root xmlns="urn:schemas-upnp-org:device-1-0">
<specVersion><major>1</major><minor>0</minor></specVersion>
<device>
<deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType>
<friendlyName>Stand-in router</friendlyName>
<manufacturer>PSRemotePlayTogether tests</manufacturer>
<modelName>fake_igd.py</modelName>
<UDN>uuid:00000000-0000-0000-0000-00000000f00d</UDN>
<deviceList>
<device>
<deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType>
<UDN>uuid:00000000-0000-0000-0000-00000000f00e</UDN>
<serviceList>
<service>
<serviceType>urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1</serviceType>
<serviceId>urn:upnp-org:serviceId:WANCommonIFC1</serviceId>
<controlURL>/ctl/CommonIfCfg</controlURL>
<eventSubURL>/evt/CommonIfCfg</eventSubURL>
<SCPDURL>/WANCfg.xml</SCPDURL>
</service>
</serviceList>
<deviceList>
<device>
<deviceType>urn:schemas-upnp-org:device:WANConnectionDevice:1</deviceType>
<UDN>uuid:00000000-0000-0000-0000-00000000f00f</UDN>
<serviceList>
<service>
<serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>
<serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId>
<controlURL>/ctl/IPConn</controlURL>
<eventSubURL>/evt/IPConn</eventSubURL>
<SCPDURL>/WANIPCn.xml</SCPDURL>
</service>
</serviceList>
</device>
</deviceList>
</device>
</deviceList>
</device>
</root>
"""


def envelope(body):
    return ('<?xml version="1.0"?>\r\n'
            '<s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/" '
            's:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/"><s:Body>'
            + body + '</s:Body></s:Envelope>\r\n')


def answer(action, values=None):
    inner = ''.join('<%s>%s</%s>' % (k, v, k) for k, v in (values or {}).items())
    return envelope('<u:%sResponse xmlns:u="%s">%s</u:%sResponse>' % (action, SERVICE, inner, action))


def fault(code):
    return envelope('<s:Fault><faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail>'
                    '<UPnPError xmlns="urn:schemas-upnp-org:control-1-0"><errorCode>%d</errorCode>'
                    '<errorDescription>%s</errorDescription></UPnPError></detail></s:Fault>'
                    % (code, ERRORS.get(code, 'Error')))


class Router:
    """One router: its forwardings, how it behaves, and the calls it got."""

    def __init__(self, external='1.2.3.4', permanent_only=False, mappings=None, answer_search=True,
                 list_entries=True, drop_second_add=None):
        self.external = external
        self.permanent_only = permanent_only
        self.answer_search = answer_search
        # A router that does not say what it forwards (GetSpecificPortMappingEntry always 714)
        self.list_entries = list_entries
        # This port's second AddPortMapping gets no answer at all, as from a router that restarts
        self.drop_second_add = drop_second_add
        self.lock = threading.Lock()
        self.mappings = dict(mappings or {})  # external port -> {client, port, desc, lease}
        self.calls = []                       # (action, {argument: value})
        self.searches = []                    # (address, ST)
        self.stopping = False

    def start(self):
        router = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'

            def log_message(self, *args):
                pass

            def send(self, code, text, content_type='text/xml; charset="utf-8"'):
                body = text.encode()
                self.send_response(code)
                self.send_header('Content-Type', content_type)
                self.send_header('Content-Length', str(len(body)))
                self.send_header('Connection', 'close')
                self.end_headers()
                self.wfile.write(body)
                self.close_connection = True

            def do_GET(self):
                if self.path == '/rootDesc.xml':
                    self.send(200, DESCRIPTION)
                else:
                    self.send(404, 'not here', 'text/plain')

            def do_POST(self):
                length = int(self.headers.get('Content-Length', '0'))
                body = self.rfile.read(length).decode(errors='replace')
                action = (self.headers.get('SOAPAction', '') or '').strip('"').split('#')[-1]
                args = dict(re.findall(r'<(New\w+)>([^<]*)</\1>', body))
                if self.path != '/ctl/IPConn':
                    self.send(500, fault(401))
                    return
                code, text = router.call(action, args)
                if code is None:
                    # No answer at all: the connection just ends
                    self.close_connection = True
                    return
                self.send(code, text)

        self.http = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
        self.port = self.http.server_address[1]
        self.url = 'http://127.0.0.1:%d/rootDesc.xml' % self.port
        threading.Thread(target=self.http.serve_forever, daemon=True).start()

        self.ssdp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
        self.ssdp.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        if hasattr(socket, 'SO_REUSEPORT'):
            self.ssdp.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
        self.ssdp.bind(('', SSDP_PORT))
        # Only on the loopback interface
        mreq = struct.pack('4s4s', socket.inet_aton(SSDP_GROUP), socket.inet_aton('127.0.0.1'))
        self.ssdp.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, mreq)
        self.ssdp.settimeout(0.2)
        self.ssdp_thread = threading.Thread(target=self.serve_ssdp, daemon=True)
        self.ssdp_thread.start()
        return self

    def stop(self):
        self.stopping = True
        self.ssdp_thread.join()
        self.ssdp.close()
        self.http.shutdown()
        self.http.server_close()

    def serve_ssdp(self):
        out = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        out.bind(('127.0.0.1', 0))
        while not self.stopping:
            try:
                data, address = self.ssdp.recvfrom(4096)
            except socket.timeout:
                continue
            except OSError:
                break
            if address[0] != '127.0.0.1':
                continue  # never anybody else's search
            text = data.decode(errors='replace')
            if not text.startswith('M-SEARCH'):
                continue
            st = ''
            for line in text.split('\r\n'):
                if line.lower().startswith('st:'):
                    st = line[3:].strip()
            with self.lock:
                self.searches.append((address, st))
            if not self.answer_search:
                continue
            if st not in ('ssdp:all', 'upnp:rootdevice') and 'InternetGatewayDevice' not in st and 'WANIPConnection' not in st:
                continue
            reply = ('HTTP/1.1 200 OK\r\n'
                     'CACHE-CONTROL: max-age=120\r\n'
                     'ST: %s\r\n'
                     'USN: uuid:00000000-0000-0000-0000-00000000f00d::%s\r\n'
                     'EXT:\r\n'
                     'SERVER: fake_igd.py UPnP/1.1\r\n'
                     'LOCATION: %s\r\n'
                     '\r\n' % (st, st, self.url))
            out.sendto(reply.encode(), address)
        out.close()

    def call(self, action, args):
        with self.lock:
            self.calls.append((action, args))
            if action == 'GetStatusInfo':
                return 200, answer(action, {'NewConnectionStatus': 'Connected',
                                            'NewLastConnectionError': 'ERROR_NONE', 'NewUptime': '1000'})
            if action == 'GetExternalIPAddress':
                return 200, answer(action, {'NewExternalIPAddress': self.external})
            if action == 'GetSpecificPortMappingEntry':
                m = self.mappings.get(int(args.get('NewExternalPort', '0')))
                if m is None or not self.list_entries or args.get('NewProtocol') != 'UDP':
                    return 500, fault(714)
                return 200, answer(action, {'NewInternalPort': m['port'], 'NewInternalClient': m['client'],
                                            'NewEnabled': '1', 'NewPortMappingDescription': m['desc'],
                                            'NewLeaseDuration': m['lease']})
            if action == 'AddPortMapping':
                port = int(args['NewExternalPort'])
                if self.drop_second_add == port:
                    adds = [a for n, a in self.calls if n == 'AddPortMapping' and int(a['NewExternalPort']) == port]
                    if len(adds) == 2:
                        self.mappings.pop(port, None)  # it forgot everything
                        return None, None
                lease = int(args.get('NewLeaseDuration', '0'))
                existing = self.mappings.get(port)
                if existing and existing['client'] != args['NewInternalClient']:
                    return 500, fault(718)
                if self.permanent_only and lease != 0:
                    return 500, fault(725)
                self.mappings[port] = {'client': args['NewInternalClient'], 'port': int(args['NewInternalPort']),
                                       'desc': args.get('NewPortMappingDescription', ''), 'lease': lease}
                return 200, answer(action)
            if action == 'DeletePortMapping':
                port = int(args['NewExternalPort'])
                if port not in self.mappings:
                    return 500, fault(714)
                del self.mappings[port]
                return 200, answer(action)
            return 500, fault(401)

    def count(self, action, port=None):
        with self.lock:
            return len([a for n, a in self.calls if n == action
                        and (port is None or int(a.get('NewExternalPort', '0')) == port)])

    def adds(self, port):
        with self.lock:
            return [a for n, a in self.calls if n == 'AddPortMapping' and int(a['NewExternalPort']) == port]


def run(binary, router, *extra):
    command = [binary, '--router', '127.0.0.1', 'http://127.0.0.1:%d/' % router.port] + list(extra)
    done = subprocess.run(command, capture_output=True, text=True, timeout=120)
    lines = done.stdout.strip().split('\n')
    status = {}
    ports = {}
    for line in lines:
        fields = dict(f.split('=', 1) for f in line.split(' ') if '=' in f)
        if 'state' in fields:
            status = fields
        elif 'port' in fields:
            ports[int(fields['port'])] = fields
    return done.returncode, lines, status, ports


class Scenario:
    def __init__(self, name):
        self.name = name
        self.problems = []

    def check(self, what, good):
        if not good:
            self.problems.append(what)


def opens_renews_and_takes_back(binary):
    s = Scenario('opens both ports, renews them, takes them back')
    r = Router().start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '4', '--renewals', '2')
        s.check('exit 0', code == 0)
        s.check('found the stand-in router', status.get('router') == r.url and status.get('problem') == 'none')
        s.check('this computer as seen by the router', status.get('lan') == '127.0.0.1')
        s.check('the external address', status.get('external') == '1.2.3.4')
        for port in (9410, 9411):
            s.check('%d opened with a lease of 4 s' % port, ports.get(port, {}).get('outcome') == 'opened'
                    and ports[port].get('lease') == '4')
            adds = r.adds(port)
            s.check('%d asked for and renewed at least twice (%d)' % (port, len(adds)), len(adds) >= 3)
            s.check('%d always UDP to 127.0.0.1, same port inside, 4 s' % port,
                    all(a['NewProtocol'] == 'UDP' and a['NewInternalClient'] == '127.0.0.1'
                        and a['NewInternalPort'] == str(port) and a['NewLeaseDuration'] == '4'
                        and a['NewPortMappingDescription'] == 'PSRemotePlayTogether' for a in adds))
            s.check('%d taken back' % port, r.count('DeletePortMapping', port) == 1)
        s.check('renewed twice (%s)' % status.get('renewals'), int(status.get('renewals', '0')) >= 2)
        s.check('nothing left on the router', not r.mappings)
        s.check('searched on the loopback only', all(a[0] == '127.0.0.1' for a, _ in r.searches) and r.searches)
        s.check('closed', 'closed' in lines)
    finally:
        r.stop()
    return s


def permanent_only(binary):
    s = Scenario('a router that only keeps forwardings without an end')
    r = Router(permanent_only=True).start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '4', '--hold', '5')
        s.check('exit 0', code == 0)
        for port in (9410, 9411):
            s.check('%d opened without a lease' % port, ports.get(port, {}).get('outcome') == 'opened'
                    and ports[port].get('lease') == '0')
            leases = [a['NewLeaseDuration'] for a in r.adds(port)]
            s.check('%d: 4 s first, then 0, and never renewed (%s)' % (port, leases), leases == ['4', '0'])
            s.check('%d taken back' % port, r.count('DeletePortMapping', port) == 1)
        s.check('no renewals', status.get('renewals') == '0')
        s.check('nothing left on the router', not r.mappings)
    finally:
        r.stop()
    return s


def another_computer(binary):
    s = Scenario("a port the router forwards to another computer is left alone")
    nas = {'client': '192.168.1.77', 'port': 9411, 'desc': 'NAS', 'lease': 0}
    r = Router(mappings={9411: dict(nas)}).start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '60')
        s.check('exit 0', code == 0)
        s.check('9410 opened', ports.get(9410, {}).get('outcome') == 'opened')
        s.check('9411 taken, by 192.168.1.77', ports.get(9411, {}).get('outcome') == 'taken'
                and ports[9411].get('other') == '192.168.1.77')
        s.check('9411 never asked for', not r.adds(9411))
        s.check('9411 never taken back', r.count('DeletePortMapping', 9411) == 0)
        s.check('9410 taken back', r.count('DeletePortMapping', 9410) == 1)
        s.check("the other computer's forwarding is as it was", r.mappings == {9411: nas})
    finally:
        r.stop()
    return s


def conflict_unlisted(binary):
    s = Scenario('a router that does not list its forwardings and says 718')
    r = Router(mappings={9411: {'client': '192.168.1.77', 'port': 9411, 'desc': 'NAS', 'lease': 0}},
               list_entries=False).start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '60')
        s.check('exit 0', code == 0)
        s.check('9410 opened', ports.get(9410, {}).get('outcome') == 'opened')
        s.check('9411 taken, by somebody unnamed', ports.get(9411, {}).get('outcome') == 'taken'
                and ports[9411].get('other') == '')
        s.check('9411 never taken back', r.count('DeletePortMapping', 9411) == 0)
        s.check('the other forwarding stays', r.mappings.get(9411, {}).get('client') == '192.168.1.77')
    finally:
        r.stop()
    return s


def forwarded_by_hand(binary):
    s = Scenario('a port forwarded by hand to this computer stays as it is')
    mine = {'client': '127.0.0.1', 'port': 9410, 'desc': 'my forward', 'lease': 0}
    r = Router(mappings={9410: dict(mine)}).start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '60')
        s.check('exit 0', code == 0)
        s.check('9410 forwarded already', ports.get(9410, {}).get('outcome') == 'forwarded')
        s.check('9411 opened', ports.get(9411, {}).get('outcome') == 'opened')
        s.check('9410 not asked for again', not r.adds(9410))
        s.check('9410 not taken back', r.count('DeletePortMapping', 9410) == 0)
        s.check('9411 taken back', r.count('DeletePortMapping', 9411) == 1)
        s.check("the user's forwarding is exactly as it was", r.mappings == {9410: mine})
    finally:
        r.stop()
    return s


def left_behind(binary):
    s = Scenario("the app's own forwarding from before is taken over")
    r = Router(mappings={9410: {'client': '127.0.0.1', 'port': 9410, 'desc': 'PSRemotePlayTogether', 'lease': 3600}}).start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '60')
        s.check('exit 0', code == 0)
        s.check('9410 opened', ports.get(9410, {}).get('outcome') == 'opened')
        s.check('9410 asked for with the new lease', [a['NewLeaseDuration'] for a in r.adds(9410)] == ['60'])
        s.check('both taken back', r.count('DeletePortMapping', 9410) == 1 and r.count('DeletePortMapping', 9411) == 1)
        s.check('nothing left on the router', not r.mappings)
    finally:
        r.stop()
    return s


def carrier_nat(binary):
    s = Scenario('a router behind carrier-grade NAT is not asked to forward')
    r = Router(external='100.64.12.34').start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '60')
        s.check('exit 0', code == 0)
        s.check('no public address of its own', status.get('problem') == 'no-public-address'
                and status.get('external') == '100.64.12.34')
        s.check('nothing asked for', r.count('AddPortMapping') == 0 and r.count('DeletePortMapping') == 0)
        s.check('ports still waiting', all(p.get('outcome') == 'waiting' for p in ports.values()))
    finally:
        r.stop()
    return s


def quits_without_closing(binary):
    s = Scenario('the app ends in the middle of a session: the ports are taken back')
    r = Router().start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '60', '--leave')
        s.check('exit 0', code == 0)
        s.check('it left', 'leaving' in lines and 'closed' not in lines)
        s.check('both had been opened', all(ports.get(p, {}).get('outcome') == 'opened' for p in (9410, 9411)))
        s.check('both taken back at the end', r.count('DeletePortMapping', 9410) == 1 and r.count('DeletePortMapping', 9411) == 1)
        s.check('nothing left on the router', not r.mappings)
    finally:
        r.stop()
    return s


def router_restarts(binary):
    s = Scenario('a router that forgets everything while sharing gets asked anew')
    r = Router(drop_second_add=9410).start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '4', '--renewals', '3')
        s.check('exit 0', code == 0)
        s.check('searched again after the router went silent (%d searches)' % len(r.searches), len(r.searches) >= 2)
        s.check('both open again', all(ports.get(p, {}).get('outcome') == 'opened' for p in (9410, 9411)))
        s.check('9410 asked for again after it was lost', len(r.adds(9410)) >= 3)
        s.check('both taken back', r.count('DeletePortMapping', 9410) == 1 and r.count('DeletePortMapping', 9411) == 1)
        s.check('nothing left on the router', not r.mappings)
    finally:
        r.stop()
    return s


def no_router(binary):
    s = Scenario('no router answers the search')
    r = Router(answer_search=False).start()
    try:
        code, lines, status, ports = run(binary, r, '--lease', '60')
        s.check('exit 0', code == 0)
        s.check('no router', status.get('problem') == 'no-router')
        s.check('the search went out', len(r.searches) >= 1)
        s.check('nothing asked for', not r.calls)
    finally:
        r.stop()
    return s


SCENARIOS = [opens_renews_and_takes_back, permanent_only, another_computer, conflict_unlisted, forwarded_by_hand,
             left_behind, carrier_nat, quits_without_closing, router_restarts, no_router]


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 2
    binary = sys.argv[1]
    wanted = sys.argv[2:]
    failed = 0
    for scenario in SCENARIOS:
        if wanted and scenario.__name__ not in wanted:
            continue
        started = time.monotonic()
        result = scenario(binary)
        took = time.monotonic() - started
        if result.problems:
            failed += 1
            print('FAILED  %s (%.1f s)' % (result.name, took))
            for p in result.problems:
                print('        - %s' % p)
        else:
            print('ok      %s (%.1f s)' % (result.name, took))
        sys.stdout.flush()
    print('%d failed' % failed if failed else 'all passed')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
