# SPDX-License-Identifier: MIT
"""Sensors of the Surface Duo's sensor processor (Qualcomm SSC), over QRTR.

From SurfaceDuoLinux's sd1-ssc (MIT, copyright 2026 its author). libssc knows
five sensor types; this finds any by its data type, the hinge_angle among
them. It speaks the SSC QMI service (400) with the few protobuf fields it
needs encoded by hand, after Qualcomm's public sns_client, sns_suid and
sns_std .proto files.
"""
import select
import socket
import struct
import time

SSC_SERVICE = 400
QRTR_PORT_CTRL = 0xfffffffe
QRTR_TYPE_NEW_SERVER = 4
QRTR_TYPE_DEL_SERVER = 5
QRTR_TYPE_NEW_LOOKUP = 10
SNS_CLIENT_REQ = 0x20
SNS_CLIENT_REPORT_IND = 0x21
SNS_CLIENT_JUMBO_REPORT_IND = 0x22
SUID_LOOKUP = (0xabababababababab, 0xabababababababab)  # low, high
MSG_SUID_REQ = 512
MSG_SUID_EVENT = 768
MSG_ON_CHANGE_CONFIG = 514
MSG_SENSOR_EVENT = 1025
APSS = 1
DELIVERY_NO_WAKEUP = 1

# --- minimal protobuf -------------------------------------------------------

def varint(n):
    out = bytearray()
    while True:
        b = n & 0x7f
        n >>= 7
        if n:
            out.append(b | 0x80)
        else:
            out.append(b)
            return bytes(out)


def field(num, wire, value):
    key = varint(num << 3 | wire)
    if wire == 0:
        return key + varint(value)
    if wire == 1:
        return key + struct.pack('<Q', value)
    if wire == 5:
        return key + (struct.pack('<f', value) if isinstance(value, float) else struct.pack('<I', value))
    return key + varint(len(value)) + value  # wire 2


def parse(buf):
    """protobuf message -> {field: [values]} (varint/fixed as int, length-delimited as bytes)"""
    out, i = {}, 0
    while i < len(buf):
        key, i = read_varint(buf, i)
        num, wire = key >> 3, key & 7
        if wire == 0:
            v, i = read_varint(buf, i)
        elif wire == 1:
            v = struct.unpack_from('<Q', buf, i)[0]; i += 8
        elif wire == 5:
            v = buf[i:i + 4]; i += 4
        elif wire == 2:
            n, i = read_varint(buf, i)
            v = buf[i:i + n]; i += n
        else:
            raise ValueError('wire type %d' % wire)
        out.setdefault(num, []).append(v)
    return out


def read_varint(buf, i):
    n = shift = 0
    while True:
        b = buf[i]; i += 1
        n |= (b & 0x7f) << shift
        shift += 7
        if not b & 0x80:
            return n, i


def floats(v):
    """repeated float: packed bytes, or single fixed32 values"""
    out = []
    for x in v:
        out += list(struct.unpack('<%df' % (len(x) // 4), x))
    return out


def suid_msg(suid):
    return field(1, 1, suid[0]) + field(2, 1, suid[1])


def client_request(suid, msg_id, payload=b''):
    susp = field(1, 0, APSS) + field(2, 0, DELIVERY_NO_WAKEUP)
    req = field(2, 2, payload) if payload else b''
    return (field(1, 2, suid_msg(suid)) + field(2, 5, msg_id) +
            field(3, 2, susp) + field(4, 2, req))


# --- QMI over QRTR ----------------------------------------------------------

class Gone(Exception):
    """The sensor processor does not answer, or has stopped."""


class SSC:
    def __init__(self):
        self.sock = socket.socket(socket.AF_QIPCRTR, socket.SOCK_DGRAM)
        self.node = self.sock.getsockname()[0]
        self.txn = 1
        self.server = self.lookup()

    def lookup(self):
        pkt = struct.pack('<5I', QRTR_TYPE_NEW_LOOKUP, SSC_SERVICE, 0, 0, 0)
        self.sock.sendto(pkt, (self.node, QRTR_PORT_CTRL))
        end = time.monotonic() + 5
        while time.monotonic() < end:
            r, _, _ = select.select([self.sock], [], [], 1)
            if not r:
                continue
            data, _ = self.sock.recvfrom(65536)
            cmd, svc, inst, node, port = struct.unpack_from('<5I', data)
            if cmd == QRTR_TYPE_NEW_SERVER and svc == SSC_SERVICE:
                return node, port
        raise Gone('no sensor service')

    def send(self, request):
        tlv = struct.pack('<BHH', 1, len(request) + 2, len(request)) + request
        tlv += struct.pack('<BHB', 0x10, 1, 1)   # use jumbo reports
        hdr = struct.pack('<BHHH', 0, self.txn, SNS_CLIENT_REQ, len(tlv))
        self.txn += 1
        self.sock.sendto(hdr + tlv, self.server)

    def events(self, timeout):
        """yield (suid, msg_id, payload) from report indications"""
        end = None if timeout is None else time.monotonic() + timeout
        while end is None or time.monotonic() < end:
            r, _, _ = select.select([self.sock], [], [], 1)
            if not r:
                continue
            data, sender = self.sock.recvfrom(65536)
            if sender[1] == QRTR_PORT_CTRL:
                cmd, _, _, *server = struct.unpack_from('<5I', data)
                if cmd == QRTR_TYPE_DEL_SERVER and tuple(server) == self.server:
                    raise Gone('the sensor service has stopped')
                continue
            if len(data) < 7:
                continue
            kind, _, msg, _ = struct.unpack_from('<BHHH', data)
            if kind != 4 or msg not in (SNS_CLIENT_REPORT_IND, SNS_CLIENT_JUMBO_REPORT_IND):
                continue
            i = 7
            while i < len(data):
                t, n = struct.unpack_from('<BH', data, i)
                if t == 2:
                    blen = struct.unpack_from('<H', data, i + 3)[0]
                    ev = parse(data[i + 5:i + 5 + blen])
                    s = parse(ev[1][0])
                    suid = (s[1][0], s[2][0])
                    for e in ev.get(2, []):
                        e = parse(e)
                        yield suid, struct.unpack('<I', e[1][0])[0] if isinstance(e[1][0], bytes) else e[1][0], \
                            e.get(3, [b''])[0]
                i += 3 + n

    def find(self, data_type):
        self.send(client_request(SUID_LOOKUP, MSG_SUID_REQ,
                                 field(1, 2, data_type.encode()) + field(3, 0, 1)))
        for suid, msg, payload in self.events(5):
            if msg == MSG_SUID_EVENT and suid == SUID_LOOKUP:
                p = parse(payload)
                if p.get(1, [b''])[0].decode() != data_type:
                    continue
                found = [(parse(s)[1][0], parse(s)[2][0]) for s in p.get(2, [])]
                return found
        return []

    def on_change(self, data_type):
        """DATA_TYPE's samples, each a list of floats, as they change."""
        found = self.find(data_type)
        if not found:
            raise Gone('no %s sensor' % data_type)
        self.send(client_request(found[0], MSG_ON_CHANGE_CONFIG))
        for suid, msg, payload in self.events(None):
            if suid == found[0] and msg == MSG_SENSOR_EVENT:
                yield floats(parse(payload).get(1, []))
