"""Prepare the R1 network portion of a private QNX IFS. No device access."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import zlib

HERE = Path(__file__).resolve().parent
RADIO = HERE.parent / 'src/devices/qnx/radio'
BINS = ('io-sock', 'dhcpcd', 'ifconfig', 'devb-ram', 'mount', 'mkqnx6fs',
        'libcam.so.2', 'cam-disk.so', 'io-blk.so', 'fs-qnx6.so',
        'wpa_supplicant-2.11', 'libwpactrl-2.11.so.1')


def generate(sdk, firmware, dest, prefix):
    if not re.fullmatch(r'/[A-Za-z0-9_./-]+', prefix) or '..' in prefix.split('/'):
        raise ValueError('Expected an absolute mkifs host path')
    hashes = {}
    for line in (RADIO / 'stock.sha256').read_text().splitlines():
        digest, name = line.split()
        name = Path(name).name
        if name.startswith(('WMT_SOC.', 'WIFI_RAM_CODE_', 'soc1_')):
            hashes[name] = digest
    if len(hashes) != 6:
        raise ValueError('Expected the six pinned R1 radio files')
    dest.mkdir(mode=0o700)
    table = []
    lines = ['expand-net=' + prefix + '/expand-net']
    for name in sorted((*BINS, *hashes)):
        is_fw = name in hashes
        source = (firmware if is_fw else sdk) / name
        data = source.read_bytes()
        if is_fw:
            if hashlib.sha256(data).hexdigest() != hashes[name]:
                raise ValueError(f'Wrong firmware: {name}')
        elif data[:6] != b'\x7fELF\x02\x01' or data[18:20] != b'\xb7\x00':
            raise ValueError(f'Expected an AArch64 QNX ELF: {name}')
        if not 0 < len(data) <= 8 * 1024 * 1024:
            raise ValueError(f'Unexpected size: {name}')
        packed = subprocess.check_output(['zstd', '-19', '-q', '-T1', '-c', str(source)])
        if subprocess.check_output(['zstd', '-q', '-d', '-c'], input=packed) != data:
            raise ValueError(f'Compression verification failed: {name}')
        (dest / (name + '.zst')).write_bytes(packed)
        table.append(f' {{"/proc/boot/{name}.zst","/{name}",{len(packed)},{len(data)},'
                     f'{zlib.crc32(packed)}UL,{zlib.crc32(data)}UL}},')
        parent = '/firmware' if is_fw else '/proc/boot'
        lines.extend([f'{name}.zst={prefix}/{name}.zst',
                      f'[type=link] {parent}/{name}=/dev/shmem/{name}'])
    (dest / 'net.h').write_text('\n'.join(table) + '\n')
    (dest / 'network.build').write_text('\n'.join(lines) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stripped_qnx_binaries', type=Path)
    parser.add_argument('private_firmware', type=Path)
    parser.add_argument('new_directory', type=Path)
    parser.add_argument('mkifs_directory', help='same directory as seen by mkifs')
    args = parser.parse_args()
    generate(args.stripped_qnx_binaries, args.private_firmware, args.new_directory,
             args.mkifs_directory.rstrip('/'))
