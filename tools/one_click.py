"""Build a personal SD folder in an isolated Docker volume."""
import argparse
from datetime import datetime
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import uuid

ROOT = Path(__file__).resolve().parents[1]
IMAGE = 'thug-3ds-builder:local'
CACHE = 'thug-3ds-compiler-cache-v1'
KIT_FILES = ('CMakeLists.txt', 'build.py', 'make_sd.py')
KIT_DIRS = ('engine', 'tools')


def command(args, **kwargs):
    print('\n>', ' '.join(shlex.quote(str(arg)) for arg in args), flush=True)
    subprocess.run([str(arg) for arg in args], check=True, **kwargs)


def choose_folder(label):
    """Use a native folder dialog where available, with a terminal fallback."""
    try:
        if sys.platform == 'darwin':
            script = 'POSIX path of (choose folder with prompt "' + label + '")'
            result = subprocess.run(['osascript', '-e', script], text=True, capture_output=True)
            if result.returncode:
                raise RuntimeError('Folder selection cancelled.')
            return Path(result.stdout.strip())
        if sys.platform == 'win32':
            script = ("Add-Type -AssemblyName System.Windows.Forms; "
                      "$d=New-Object System.Windows.Forms.FolderBrowserDialog; "
                      "$d.Description='" + label + "'; "
                      "if ($d.ShowDialog() -eq 'OK') { Write-Output $d.SelectedPath } else { exit 2 }")
            result = subprocess.run(['powershell.exe', '-NoLogo', '-NoProfile', '-STA',
                                     '-Command', script], text=True, capture_output=True)
            if result.returncode:
                raise RuntimeError('Folder selection cancelled or unavailable.')
            return Path(result.stdout.strip())
    except FileNotFoundError:
        pass
    raw = input(label + '\nPaste the folder path and press Return: ').strip()
    if not raw:
        raise RuntimeError('Folder selection cancelled.')
    if sys.platform != 'win32':
        parts = shlex.split(raw)
        if len(parts) == 1:
            raw = parts[0]
    return Path(raw.strip('"'))


def engine_path(path):
    path = path.expanduser().resolve(strict=True)
    if not (path / 'Code').is_dir() or not (path / 'cmake_files.cmake').is_file() or not (path / '.git').exists():
        raise ValueError('Select the authorized engine Git checkout containing Code and cmake_files.cmake.')
    return path


def data_path(path):
    path = path.expanduser().resolve(strict=True)
    for candidate in (path, path / 'Data', path / 'Game' / 'Data'):
        if candidate.is_dir() and any((candidate / n).is_dir() for n in ('pre', 'PRE', 'Pre')):
            return candidate
    raise ValueError('Select the original installed PC game folder or its Game/Data folder.')


def mount(source, target, readonly=False):
    source = str(source)
    if ',' in source:
        raise ValueError('Docker folder paths cannot contain commas; move the input or project folder.')
    return f'type=bind,source={source},target={target}' + (',readonly' if readonly else '')


def stage_kit(destination):
    for name in KIT_FILES:
        shutil.copy2(ROOT / name, destination / name)
    for name in KIT_DIRS:
        shutil.copytree(ROOT / name, destination / name,
                        ignore=shutil.ignore_patterns('__pycache__', '*.pyc', '.DS_Store'))


def build(engine, data, jobs=4, *, mini_cia=True):
    engine, data = engine_path(engine), data_path(data)
    if jobs < 1:
        raise ValueError('Jobs must be positive.')
    if not shutil.which('docker'):
        raise RuntimeError('Docker was not found. Install and start Docker Desktop first.')
    try:
        subprocess.run(['docker', 'info'], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except subprocess.CalledProcessError as error:
        raise RuntimeError('Docker is not running. Start Docker Desktop and try again.') from error

    # Each invocation uses a new output directory and disposable Linux volume.
    # Do not mount the user's checkout or retail files writable.
    output = ROOT / 'out' / ('build-' + datetime.now().strftime('%Y%m%d-%H%M%S') + '-' + uuid.uuid4().hex[:8])
    volume = 'thug-3ds-' + uuid.uuid4().hex
    for source in (engine, data, ROOT):
        mount(source, '/check')
    scratch = ROOT / '.installer'
    scratch.mkdir(parents=True, exist_ok=True)
    # Docker Desktop and Colima normally share the project folder, while the
    # system temporary directory may not be visible inside the Docker VM.
    with tempfile.TemporaryDirectory(prefix='kit-', dir=scratch) as temp:
        kit = Path(temp).resolve()
        mount(kit, '/kit')
        stage_kit(kit)
        print('\nBuilding the Docker toolchain (the first run can take a while).', flush=True)
        command(['docker', 'build', '--platform', 'linux/amd64', '-t', IMAGE, str(ROOT)])
        created = False
        try:
            command(['docker', 'volume', 'create', volume])
            created = True
            base = ['docker', 'run', '--rm', '--platform', 'linux/amd64',
                    '--mount', f'type=volume,source={volume},target=/work',
                    '--mount', f'type=volume,source={CACHE},target=/cache',
                    '-e', 'CCACHE_DIR=/cache', '-e', 'CCACHE_MAXSIZE=1G',
                    '-w', '/work']
            git_safe = ['-e', 'GIT_CONFIG_COUNT=1', '-e', 'GIT_CONFIG_KEY_0=safe.directory',
                        '-e', 'GIT_CONFIG_VALUE_0=/engine']
            print('\nPreparing the engine and downloading verified dependencies.', flush=True)
            command([*base, *git_safe, '--mount', mount(kit, '/kit', True),
                     '--mount', mount(engine, '/engine', True), IMAGE, 'sh', '-ec',
                     'cp -R /kit/. /work/ && python3 -u tools/prepare_engine.py /engine && '
                     'python3 -u tools/media_codec.py fetch' +
                     (' && python3 -u tools/mini_cia.py fetch' if mini_cia else '')])
            print('\nBuilding the game and preparing your PC assets. This can take a long time; '
                  'compiler checks may be quiet for several minutes.', flush=True)
            command([*base, '--network=none', '--mount', mount(data, '/retail', True),
                     IMAGE, 'sh', '-ec',
                     f'python3 -u build.py arm -j {jobs} && python3 -u build.py host -j {jobs} && ' +
                     ('python3 -u tools/mini_cia.py pack && ' if mini_cia else '') +
                     'python3 -u make_sd.py --data /retail'])
            output.mkdir(parents=True, exist_ok=False)
            command([*base, '--network=none', '--mount', mount(output, '/result'),
                     IMAGE, 'sh', '-ec', 'cp -R /work/out/. /result/'])
            print('\nBuild ready:', output / '3ds', flush=True)
            print('Copy the game folder inside 3ds to the /3ds folder on your SD card.', flush=True)
            print('If that folder already exists on the SD card, back it up before copying.', flush=True)
            if mini_cia:
                print('Optional HOME Menu installer:', output / 'cias' / 'THUG.cia', flush=True)
                print('Keep the game folder on the SD card even if you install the CIA.', flush=True)
            return output
        finally:
            if created:
                subprocess.run(['docker', 'volume', 'rm', volume], check=False)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine', type=Path, help='Authorized original-engine Git checkout')
    parser.add_argument('--data', type=Path, help='Original PC Game/Data or game installation folder')
    parser.add_argument('-j', '--jobs', type=int, default=4)
    parser.add_argument('--3dsx-only', action='store_false', dest='mini_cia',
                        help='Skip the optional CIA tools and HOME Menu package')
    args = parser.parse_args(argv)
    try:
        engine = args.engine or choose_folder('Select the authorized THUG engine source checkout')
        data = args.data or choose_folder('Select the installed THUG PC game or Game/Data folder')
        build(engine, data, args.jobs, mini_cia=args.mini_cia)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        print('\nBuild failed:', error, file=sys.stderr, flush=True)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
