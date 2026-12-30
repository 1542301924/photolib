import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STAGE = ROOT / 'dist' / 'stage'
RELEASE = ROOT / 'release'
BUILD = ROOT / 'build'

QT_BIN = os.environ.get('PHOTOLIB_QT_DIR', r'E:\Dev\Qt\6.8.3\mingw_64')
MINGW_BIN = os.environ.get('PHOTOLIB_MINGW_DIR', r'E:\Dev\Qt\Tools\mingw1310_64\bin')
MAKENSIS = os.environ.get('PHOTOLIB_NSIS', r'E:\Dev\tools\nsis-portable\nsis-3.10\Bin\makensis.exe')
CMAKE_DIR = os.environ.get('PHOTOLIB_CMAKE_DIR', r'E:\Dev\Qt\Tools\CMake_64\bin')
NINJA_DIR = os.environ.get('PHOTOLIB_NINJA_DIR', r'E:\Dev\Qt\Tools\Ninja')


def main():
    os.environ['PATH'] = f'{QT_BIN}\\bin;{MINGW_BIN};{CMAKE_DIR};{NINJA_DIR};' + os.environ.get('PATH', '')

    subprocess.run(['cmake', '--build', str(BUILD), '--parallel', '8'], check=True)

    # Refresh staged exe and models (other Qt DLLs/plugins already deployed via windeployqt)
    shutil.copy2(BUILD / 'PhotoLib.exe', STAGE / 'PhotoLib.exe')
    os.makedirs(STAGE / 'models', exist_ok=True)
    for m in ['scrfd.onnx', 'arcface_mbf.onnx']:
        shutil.copy2(ROOT / 'assets' / 'models' / m, STAGE / 'models' / m)
    shutil.copy2(BUILD / 'onnxruntime.dll', STAGE / 'onnxruntime.dll')

    # Build single-file portable exe
    subprocess.run([sys.executable, str(ROOT / 'tools' / 'build_single_file.py')], check=True)

    # Build NSIS installer
    subprocess.run([MAKENSIS, '-INPUTCHARSET', 'UTF8', '-V2', f'/DPHOTOLIB_ROOT={ROOT}',
                    str(ROOT / 'installer' / 'photolib.nsi')], check=True)

    for p in [RELEASE / 'PhotoLib.exe', RELEASE / 'PhotoLib-Setup.exe']:
        print('DELIVERABLE:', p, f'{p.stat().st_size / 1024 / 1024:.2f} MB')


if __name__ == '__main__':
    main()
