import os
import pathlib
import subprocess
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
STAGE = ROOT / 'dist' / 'stage'
DIST = ROOT / 'dist'
RELEASE = ROOT / 'release'
ZLIB_DIR = ROOT / 'third_party' / 'zlib'
MINGW_BIN = os.environ.get('PHOTOLIB_MINGW_DIR', r'E:\Dev\Qt\Tools\mingw1310_64\bin')


def run(cmd, cwd=None):
    print('RUN:', ' '.join(str(x) for x in cmd))
    subprocess.run([str(x) for x in cmd], cwd=str(cwd) if cwd else None, check=True)


def main():
    os.makedirs(DIST, exist_ok=True)
    os.makedirs(RELEASE, exist_ok=True)
    env = os.environ.copy()
    env['PATH'] = MINGW_BIN + r';C:\Windows\System32'
    os.environ['PATH'] = env['PATH']

    zpath = DIST / 'payload.zip'
    with zipfile.ZipFile(zpath, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        files = []
        for root, dirs, fnames in os.walk(STAGE):
            dirs.sort()
            for fn in sorted(fnames):
                full = os.path.join(root, fn)
                rel = os.path.relpath(full, STAGE).replace(os.sep, '/')
                files.append((full, rel))
        files.sort(key=lambda x: x[1])
        for full, rel in files:
            z.write(full, rel)
    print('zip size MB:', round(os.path.getsize(zpath) / 1e6, 2))

    run([os.path.join(MINGW_BIN, 'objcopy.exe'), '-I', 'binary', '-O', 'pe-x86-64', '-B', 'i386:x86-64',
         'payload.zip', 'payload.o'], cwd=DIST)

    objs = []
    for c in ['adler32.c', 'crc32.c', 'inflate.c', 'inffast.c', 'inftrees.c', 'zutil.c']:
        o = DIST / ('z_' + c.replace('.c', '.o'))
        run([os.path.join(MINGW_BIN, 'gcc.exe'), '-O2', '-I' + str(ZLIB_DIR), '-c', str(ZLIB_DIR / c), '-o', str(o)])
        objs.append(o)

    run([os.path.join(MINGW_BIN, 'windres.exe'), '-I', str(ROOT / 'assets' / 'icons'), '-O', 'coff',
         str(ROOT / 'assets' / 'icons' / 'app_icon.rc'), str(DIST / 'icon.o')])

    out_exe = RELEASE / 'PhotoLib.exe'
    cmd = [os.path.join(MINGW_BIN, 'g++.exe'), '-O2', '-std=c++17', '-static', '-mwindows', '-municode',
           '-I', str(ZLIB_DIR), str(ROOT / 'src' / 'bootstrap' / 'Bootstrap.cpp'),
           str(DIST / 'payload.o'), str(DIST / 'icon.o')] + [str(o) for o in objs] + [
           '-o', str(out_exe), '-lcomctl32', '-lshell32', '-lole32']
    run(cmd)
    print('single-file exe MB:', round(os.path.getsize(out_exe) / 1e6, 2))


if __name__ == '__main__':
    sys.exit(main())
