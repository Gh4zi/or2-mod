#!/usr/bin/env python3
"""Extract the free Visual C++ Toolkit 2003 (cl 13.10.3052) without installing it.

The Microsoft Visual C++ Toolkit 2003 installer is an InstallShield 9 wrapper
whose .NET Framework 1.1 prerequisite check fails on a modern machine without
elevation. Its payload (the real MSI plus the .NET redistributables) is a
self-extracting archive: the wrapper unpacks files to %TEMP%\\_isXXXX and runs
msiexec. This script:

  1. makes a scratch copy of VCToolkitSetup.exe with an asInvoker manifest and
     the .NET prerequisite check skipped (call at file offset 0x838a -> xor
     eax,eax; add esp,0xc), and disables the signature directory;
  2. runs it silently while watching %TEMP% for the extracted
     "Microsoft Visual C++ Toolkit 2003.msi" and captures the complete file
     before the wrapper deletes it (the process is stopped afterwards, so
     nothing is installed);
  3. extracts the embedded CAB from the MSI with tar/expand and maps the
     hashed cabinet names back to real paths through the MSI File/Directory
     tables (msi.dll, no installation).

The toolkit binaries are Microsoft redistributables: keep them out of the
repository. The script writes only to --out and a temporary directory.

Requirements: Windows, Python 3 with olefile (pip install olefile), tar.exe
(bundled with Windows 10 1803+) or expand.exe. The installer is the publicly
available VCToolkitSetup.exe (32,952,488 bytes, SHA-256 03aad135c22e953e0928b1
18705338afdbd08abf8e4039038ef77945504e65fa).
"""
import argparse
import ctypes
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from ctypes import wintypes

SETUP_SHA256 = '03aad135c22e953e0928b118705338afdbd08abf8e4039038ef77945504e65fa'
PATCH_OFFSET = 0x838a
PATCH_FROM = bytes.fromhex('e820310000')      # call 0x40b4af (.NET prerequisite check)
PATCH_TO = bytes.fromhex('31c083c40c')        # xor eax,eax; add esp,0xc
MANIFEST_ASINVOKER = (
    b'<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">'
    b'<assemblyIdentity version="1.0.0.0" processorArchitecture="X86" '
    b'name="InstallShield.Setup" type="win32"/>'
    b'<trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security>'
    b'<requestedPrivileges><requestedExecutionLevel level="asInvoker" '
    b'uiAccess="false"/></requestedPrivileges></security></trustInfo></assembly>')
MSI_NAME = 'Microsoft Visual C++ Toolkit 2003.msi'


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def patch_setup(data):
    b = bytearray(data)
    start = b.find(b'<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">')
    if start < 0:
        raise SystemExit('manifest not found in setup executable')
    end = b.find(b'</assembly>', start)
    if end < 0:
        raise SystemExit('manifest end not found')
    end += len(b'</assembly>')
    span = end - start
    if len(MANIFEST_ASINVOKER) > span:
        raise SystemExit('asInvoker manifest does not fit')
    b[start:end] = MANIFEST_ASINVOKER + b' ' * (span - len(MANIFEST_ASINVOKER))
    if bytes(b[PATCH_OFFSET:PATCH_OFFSET + 5]) != PATCH_FROM:
        raise SystemExit('unexpected bytes at .NET check call site')
    b[PATCH_OFFSET:PATCH_OFFSET + 5] = PATCH_TO
    b[0x198:0x19e] = b'\0' * 6  # certificate table directory entry
    return bytes(b)


def read_shared(path):
    """Read a file another process is still writing (FILE_SHARE_READ|WRITE|DELETE)."""
    k32 = ctypes.windll.kernel32
    k32.CreateFileW.restype = wintypes.HANDLE
    k32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                wintypes.LPVOID, wintypes.DWORD, wintypes.DWORD,
                                wintypes.HANDLE]
    k32.ReadFile.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD,
                             ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
    k32.CloseHandle.argtypes = [wintypes.HANDLE]
    h = k32.CreateFileW(path, 0x80000000, 7, None, 3, 0, None)
    if not h or h == ctypes.c_void_p(-1).value:
        return None
    chunks = []
    buf = ctypes.create_string_buffer(1 << 20)
    n = wintypes.DWORD()
    try:
        while True:
            ok = k32.ReadFile(h, buf, len(buf), ctypes.byref(n), None)
            if not ok or n.value == 0:
                break
            chunks.append(buf.raw[:n.value])
    finally:
        k32.CloseHandle(h)
    return b''.join(chunks)


def msi_is_complete(path):
    try:
        import olefile
        f = olefile.OleFileIO(path)
        try:
            big = max(f.listdir(), key=lambda e: f.get_size('/'.join(e)))
            data = f.openstream(big).read()
            return len(data) == f.get_size('/'.join(big)) and data[:4] == b'MSCF'
        finally:
            f.close()
    except Exception:
        return False


def capture_msi(patched_setup, temp_dir, timeout=120.0):
    import olefile  # noqa: F401  (checked early for a clear error)
    setup = os.path.join(temp_dir, 'setup_patched.exe')
    with open(setup, 'wb') as f:
        f.write(patched_setup)
    tmp = os.environ.get('TEMP') or tempfile.gettempdir()
    before = set(os.listdir(tmp))
    proc = subprocess.Popen([setup, '/s'], cwd=temp_dir)
    msi_path = os.path.join(temp_dir, MSI_NAME)
    t0 = time.time()
    last_size = -1
    while time.time() - t0 < timeout:
        found = None
        for name in os.listdir(tmp):
            if name in before or not name.startswith('_is'):
                continue
            d = os.path.join(tmp, name)
            cand = os.path.join(d, MSI_NAME)
            if os.path.exists(cand):
                found = cand
                break
        if found:
            size = os.path.getsize(found)
            if size == last_size and size > 1 << 20:
                data = read_shared(found)
                if data and len(data) == size:
                    with open(msi_path, 'wb') as f:
                        f.write(data)
                    if msi_is_complete(msi_path):
                        proc.terminate()
                        try:
                            proc.wait(timeout=10)
                        except Exception:
                            proc.kill()
                        return msi_path
            last_size = size
        if proc.poll() is not None:
            break
        time.sleep(0.02)
    try:
        proc.kill()
    except Exception:
        pass
    raise SystemExit('failed to capture the toolkit MSI from the installer')


def query_msi(db, sql):
    msi = ctypes.WinDLL('msi')
    msi.MsiDatabaseOpenViewW.argtypes = [wintypes.HANDLE, wintypes.LPCWSTR, ctypes.POINTER(wintypes.HANDLE)]
    msi.MsiViewExecute.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    msi.MsiViewFetch.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.HANDLE)]
    msi.MsiRecordGetStringW.argtypes = [wintypes.HANDLE, wintypes.UINT, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
    msi.MsiRecordGetFieldCount.argtypes = [wintypes.HANDLE]
    msi.MsiCloseHandle.argtypes = [wintypes.HANDLE]
    view = wintypes.HANDLE()
    if msi.MsiDatabaseOpenViewW(db, sql, ctypes.byref(view)) != 0:
        return []
    msi.MsiViewExecute(view, None)
    rows = []
    while True:
        rec = wintypes.HANDLE()
        if msi.MsiViewFetch(view, ctypes.byref(rec)) != 0:
            break
        n = msi.MsiRecordGetFieldCount(rec)
        vals = []
        for i in range(1, n + 1):
            buf = ctypes.create_unicode_buffer(2048)
            ln = wintypes.DWORD(2048)
            msi.MsiRecordGetStringW(rec, i, buf, ctypes.byref(ln))
            vals.append(buf.value)
        rows.append(vals)
        msi.MsiCloseHandle(rec)
    msi.MsiCloseHandle(view)
    return rows


def extract_msi(msi_path, work, out_dir):
    import olefile
    msi = ctypes.WinDLL('msi')
    msi.MsiOpenDatabaseW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.POINTER(wintypes.HANDLE)]
    msi.MsiCloseHandle.argtypes = [wintypes.HANDLE]
    db = wintypes.HANDLE()
    if msi.MsiOpenDatabaseW(msi_path, None, ctypes.byref(db)) != 0:
        raise SystemExit('MsiOpenDatabase failed')
    dirs = {r[0]: r for r in query_msi(db, 'SELECT * FROM `Directory`')}
    comps = {r[0]: r for r in query_msi(db, 'SELECT * FROM `Component`')}
    files = query_msi(db, 'SELECT * FROM `File`')

    f = olefile.OleFileIO(msi_path)
    big = max(f.listdir(), key=lambda e: f.get_size('/'.join(e)))
    cab = os.path.join(work, 'payload.cab')
    with open(cab, 'wb') as fh:
        fh.write(f.openstream(big).read())
    f.close()
    cabdir = os.path.join(work, 'cab')
    os.makedirs(cabdir, exist_ok=True)
    r = subprocess.run(['tar', '-xf', cab, '-C', cabdir], capture_output=True)
    if r.returncode != 0:
        subprocess.run(['expand', '-F:*', cab, cabdir], capture_output=True, check=True)

    def dname(dd):
        if ':' in dd:
            dd = dd.split(':', 1)[1]
        if '|' in dd:
            dd = dd.split('|', 1)[1]
        return dd

    def dpath(k):
        parts = []
        seen = set()
        while k and k in dirs and k not in seen:
            seen.add(k)
            if k == 'TARGETDIR':
                break
            row = dirs[k]
            if len(row) > 2 and row[2] and row[2] != '.':
                parts.append(dname(row[2]))
            k = row[1]
        return '\\'.join(reversed(parts))

    copied = 0
    for row in files:
        key, comp, name, size = row[0], row[1], row[2], int(row[3])
        src = os.path.join(cabdir, key)
        if not os.path.exists(src):
            raise SystemExit('cabinet entry missing: ' + key)
        rel = dpath(comps[comp][2] if comp in comps else 'INSTALLDIR')
        rel = rel.replace('/', '\\')
        prefix = 'program files\\Microsoft Visual C++ Toolkit 2003'
        low = rel.lower()
        if low == prefix.lower():
            rel = ''
        elif low.startswith(prefix.lower() + '\\'):
            rel = rel[len(prefix) + 1:]
        dst = os.path.join(out_dir, rel.replace('\\', os.sep), dname(name))
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(src, dst)
        copied += 1
    return copied


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--setup', required=True, help='VCToolkitSetup.exe')
    ap.add_argument('--out', required=True, help='directory for the toolkit tree (bin/include/lib)')
    ap.add_argument('--keep-msi', help='also keep the extracted MSI at this path')
    ap.add_argument('--force', action='store_true', help='accept a setup file with another hash')
    a = ap.parse_args()
    digest = sha256_file(a.setup)
    if digest != SETUP_SHA256 and not a.force:
        raise SystemExit('unexpected VCToolkitSetup.exe sha256 %s (use --force to override)' % digest)
    with open(a.setup, 'rb') as f:
        patched = patch_setup(f.read())
    work = tempfile.mkdtemp(prefix='vc71_extract_')
    try:
        msi_path = capture_msi(patched, work)
        print('captured', MSI_NAME, os.path.getsize(msi_path), 'bytes')
        if a.keep_msi:
            shutil.copy2(msi_path, a.keep_msi)
        n = extract_msi(msi_path, work, a.out)
        print('extracted %d files -> %s' % (n, a.out))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
