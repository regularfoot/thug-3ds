"""Build the SD-backed HOME Menu package locally with pinned Linux tools."""
import argparse
import hashlib
import io
from pathlib import Path
import struct
import subprocess
import tempfile
import urllib.request
import wave
import zipfile

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / 'tools' / 'cia'
TOOLS = ROOT / 'private' / 'cia-tools'
TITLE = 0x000400000F3E4600
ARCHIVES = [
    ('https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.18.3/'
     'makerom-v0.18.3-ubuntu_x86_64.zip', 'makerom',
     '6f36f77946742d2b8286a92d887e845e06d430998ed4a9c4856d8ea2d4eebd6f'),
    ('https://github.com/diasurgical/bannertool/releases/download/1.2.0/bannertool.zip',
     'linux-x86_64/bannertool',
     '69768596f836acb3e3aeaa66e47c6ba560dde813c6dfcd33c8afc25fe29b7524'),
]


def extract_tool(blob, member, digest, dest):
    if hashlib.sha256(blob).hexdigest() != digest:
        raise ValueError(f'Archive checksum mismatch for {member}')
    with zipfile.ZipFile(io.BytesIO(blob)) as archive:
        exe = dest / Path(member).name
        exe.write_bytes(archive.read(member))
        exe.chmod(0o755)


def fetch():
    TOOLS.mkdir(parents=True, exist_ok=True)
    for url, member, digest in ARCHIVES:
        local = ROOT / 'private' / url.split('/')[-1]
        if local.is_file():
            blob = local.read_bytes()
        else:
            with urllib.request.urlopen(url, timeout=120) as response:
                blob = response.read(32 * 1024 * 1024)
        extract_tool(blob, member, digest, TOOLS)
        print('Verified', member)


def verify(blob, icon, banner):
    def val(fmt, pos):
        return struct.unpack_from(fmt, blob, pos)[0]

    def aligned(pos):
        return (val('<I', pos) + 63) & ~63

    ticket = aligned(0) + aligned(8)
    tmd = ticket + aligned(12)
    start = tmd + aligned(16)
    if blob[start+256:start+260] != b'NCCH' or not (
            val('>Q', ticket+0x1dc) == val('>Q', tmd+0x18c) == val('<Q', start+0x118) == TITLE):
        raise ValueError('Invalid THUG application or title ID')
    if val('<I', start+0x1b4):
        raise ValueError('Unexpected RomFS in SD-backed CIA')
    for off in (start+0x400, start+0x800):
        if blob[off+14] >> 4 != 3 or blob[off+13] & 15 != 2:
            raise ValueError('Expected Old 80 / New 178 MiB memory modes')
        # Both access-control blocks need writable VRAM for lower-screen controls.
        caps = struct.unpack_from('<28I', blob, off+0x170)
        if (0xff81f000, 0xff91f600) not in zip(caps, caps[1:]):
            raise ValueError('Missing writable VRAM mapping')
    exefs = start + 512 * val('<I', start+0x1a0)
    files = {}
    for i in range(10):
        name, offset, size = struct.unpack_from('<8sII', blob, exefs+16*i)
        if not size:
            continue
        pos = exefs + 512 + offset
        data = blob[pos:pos+size]
        end = exefs + 512 - 32*i
        if len(data) != size or hashlib.sha256(data).digest() != blob[end-32:end]:
            raise ValueError('ExeFS checksum mismatch')
        files[name.rstrip(b'\0')] = data
    if not files.get(b'.code') or files.get(b'icon') != icon or files.get(b'banner') != banner:
        raise ValueError('Missing executable or incorrect HOME Menu assets')


def pack():
    output = ROOT / 'out' / 'cias' / 'THUG.cia'
    output.parent.mkdir(exist_ok=True, parents=True)
    if output.exists():
        raise FileExistsError(output)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        folder = Path(tmp)
        wav, bnr, icn, cia = (folder / name for name in
                              ('silent.wav', 'thug.bnr', 'thug.icn', 'THUG.cia'))
        with wave.open(str(wav), 'wb') as audio:
            audio.setparams((1, 2, 22050, 0, 'NONE', 'NONE'))
            audio.writeframes(bytes(4410))
        subprocess.run([TOOLS / 'bannertool', 'makebanner', '-i', ART / 'banner.png',
                        '-a', wav, '-o', bnr], check=True)
        subprocess.run(['smdhtool', '--create', 'THUG', "Tony Hawk's Underground",
                        '3DS port', ART / 'thug-48.png', icn, ART / 'thug-24.png'], check=True)
        icon = bytearray(icn.read_bytes())
        icon[0x2028] |= 0x21
        struct.pack_into('<I', icon, 0x2018, 0x7fffffff)
        icn.write_bytes(icon)
        subprocess.run([TOOLS / 'makerom', '-f', 'cia', '-o', cia, '-rsf', ART / 'THUG.rsf',
                        '-elf', ROOT / 'build/arm/thug1_full_engine.elf', '-icon', icn,
                        '-banner', bnr, '-DREMASTER=1053', '-major', '1', '-minor', '1',
                        '-micro', '13'], check=True)
        verify(cia.read_bytes(), icon, bnr.read_bytes())
        cia.rename(output)
    print(f'Verified {output} ({output.stat().st_size} bytes, SD data required)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['fetch', 'pack'])
    if parser.parse_args().action == 'fetch':
        fetch()
    else:
        pack()
