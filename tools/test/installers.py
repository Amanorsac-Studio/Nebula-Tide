"""Installs, updates and removes the finished installers in every order, and asks
the installed app which sounds it loaded. Run on a clean machine: it removes
Nebula Tide 1 and 2, their sounds and their settings.

  python installers.py <folder with the installers> <results.md>

The folder holds v1/ and v2/ (new), old1/ and old2/ (V1 1.2.2 and V2 2.1.0).
"""
import glob, hashlib, os, shutil, subprocess, sys, time
MAC = sys.platform == 'darwin'
SRC, OUT = map(os.path.abspath, sys.argv[1:3])
COUNT = {'v1': 85, 'v2': 105}
NAME = {'v1': 'Nebula Tide', 'v2': 'Nebula Tide V2'}
if MAC:
    DATA = '/Library/Application Support'
    PLUG = '/Library/Audio/Plug-Ins/VST3'
else:
    import winreg
    DATA = os.environ['ProgramData']
    PLUG = os.path.join(os.environ['CommonProgramFiles'], 'VST3')
    ID = {'v1': '{7E2B9C41-0A63-4E5B-9B1D-4A2C6F1E8B30}_is1', 'v2': '{C4F18A7D-52E9-4B36-8A11-9D73E0B4C215}_is1'}
SHARED = os.path.join(DATA, 'Nebula Tide')
OWN = {'v1': os.path.join(DATA, 'Nebula Tide V1'), 'v2': os.path.join(DATA, 'Nebula Tide V2')}
LIB = 'NebulaTide.ntlib'

def documents():
    if MAC: return os.path.expanduser('~/Documents')
    import ctypes
    b = ctypes.create_unicode_buffer(260); ctypes.windll.shell32.SHGetFolderPathW(None, 5, None, 0, b); return b.value
DOCS = os.path.join(documents(), 'Amanorsac Studio', 'Nebula Tide')
POINTER = os.path.join(DOCS, 'library-path.txt')

def sudo(*a): return subprocess.run(['sudo', *a], check=True)
def exe(v):
    n = NAME[v]
    return f'/Applications/{n}.app/Contents/MacOS/{n}' if MAC else os.path.join(os.environ['ProgramFiles'], n, n + '.exe')

def installer(folder):
    found = glob.glob(os.path.join(SRC, folder, '**', '*.pkg' if MAC else '*Setup.exe'), recursive=True)
    assert len(found) == 1, (folder, found)
    return found[0]

def install(folder):
    p = installer(folder)
    if MAC: sudo('installer', '-pkg', p, '-target', '/')
    else: subprocess.run([p, '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/TASKS=vst3'], check=True, timeout=600)

def registered(v):
    try: winreg.CloseKey(winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall' + '\\' + ID[v])); return True
    except OSError: return False

def remove(v):
    if MAC:   # what the README tells people to do
        n = NAME[v]
        sudo('rm', '-rf', f'/Applications/{n}.app', f'{PLUG}/{n}.vst3', f'/Library/Audio/Plug-Ins/Components/{n}.component')
        return
    folder = os.path.dirname(exe(v)); u = os.path.join(folder, 'unins000.exe')
    subprocess.run([u, '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'], check=True, timeout=300)
    for _ in range(120):
        if not os.path.exists(u) and not registered(v): break
        time.sleep(.5)
    time.sleep(3)
    assert not registered(v), v + ' is still registered'

def clean():
    for v in ('v1', 'v2'):
        if MAC: remove(v)
        elif registered(v): remove(v)
    for d in (SHARED, *OWN.values()):
        if MAC: sudo('rm', '-rf', d)
        else: shutil.rmtree(d, ignore_errors=True)
    shutil.rmtree(DOCS, ignore_errors=True)
    if MAC:
        for i in subprocess.run(['pkgutil', '--pkgs'], capture_output=True, text=True).stdout.split():
            if 'nebulatide' in i.lower(): sudo('pkgutil', '--forget', i)

def lines(cmd, wait, want):
    rep = os.path.join(os.path.dirname(OUT), 'report.txt')
    if os.path.exists(rep): os.remove(rep)
    p = subprocess.Popen(cmd, env={**os.environ, 'NEBULA_SOUND_REPORT': rep}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(wait):
            time.sleep(1)
            if os.path.exists(rep) and want in open(rep, encoding='utf-8').read(): time.sleep(2); break
            if p.poll() is not None: break
        alive = p.poll() is None
    finally:
        p.kill(); p.wait()
    return (open(rep, encoding='utf-8').read().splitlines() if os.path.exists(rep) else []), alive

results = []
def record(scenario, check, ok, detail=''):
    results.append((scenario, check, 'PASS' if ok else 'FAIL', detail)); print(*results[-1], sep=' | ', flush=True)
def guard(scenario, check, f):
    try: f()
    except Exception as e: record(scenario, check, False, repr(e)[:300])

def app_has_its_sounds(s, v, folder=None):
    got, alive = lines([exe(v)], 40, 'sounds=')
    want = os.path.join(folder or OWN[v], LIB)
    ok = alive and bool(got) and f'sounds={COUNT[v]} ' in got[0] and got[0].lower().endswith(want.lower())
    record(s, f'{NAME[v]} opens with all {COUNT[v]} sounds', ok, got[0] if got else 'no report')

def digest(p):
    if not os.path.exists(p): return None
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 22), b''): h.update(b)
    return h.hexdigest()

shared = os.path.join(SHARED, LIB)

def v1_then_v2():
    s = 'V1, then V2'; install('v1'); install('v2')
    app_has_its_sounds(s, 'v1'); app_has_its_sounds(s, 'v2')
    if not MAC: plugin(s, 'v1'); plugin(s, 'v2')
    remove('v2'); record(s + ', uninstall V2', 'V2 app is gone', not os.path.exists(exe('v2'))); app_has_its_sounds(s + ', uninstall V2', 'v1')
def v2_then_v1():
    s = 'V2, then V1'; install('v2'); install('v1')
    app_has_its_sounds(s, 'v1'); app_has_its_sounds(s, 'v2')
    remove('v1'); record(s + ', uninstall V1', 'V1 app is gone', not os.path.exists(exe('v1'))); app_has_its_sounds(s + ', uninstall V1', 'v2')
def update():
    s = 'V2 2.1.0, updated'; install('old2')
    record(s, '2.1.0 starts from the shared folder', os.path.exists(shared) and not os.path.exists(OWN['v2']))
    if not MAC: record(s, '2.1.0 wrote library-path.txt to the shared folder', os.path.exists(POINTER) and open(POINTER).read().strip().lower() == SHARED.lower())
    install('v2'); app_has_its_sounds(s, 'v2')
def update_beside_old_v1():
    s = 'V1 1.2.2 and V2 2.1.0, V2 updated'; install('old1'); install('old2'); before = digest(shared); install('v2')
    record(s, 'shared sounds untouched by the update', before is not None and digest(shared) == before); app_has_its_sounds(s, 'v2')
    remove('v2'); record(s + ', uninstall V2', 'shared sounds still there for V1', digest(shared) == before)
    install('v1'); app_has_its_sounds(s + ', then V1 updated', 'v1')
def new_v1_beside_old_v2():
    s = 'V2 2.1.0, then new V1'; install('old2'); before = digest(shared); install('v1')
    record(s, "V2's shared sounds not overwritten", before is not None and digest(shared) == before); app_has_its_sounds(s, 'v1')
    remove('v1'); record(s + ', uninstall V1', "V2's shared sounds still there", digest(shared) == before)
def chosen_folder():
    s = 'V2 with a chosen folder'; d = os.path.join(os.path.dirname(OUT), 'My Sounds'); os.makedirs(d, exist_ok=True); os.makedirs(DOCS)
    install('old2'); shutil.copyfile(shared, os.path.join(d, LIB)); open(POINTER, 'w', encoding='utf-8').write(d)
    install('v2'); app_has_its_sounds(s, 'v2', d); shutil.rmtree(d, ignore_errors=True)

def plugin(s, v):
    pv = os.environ.get('PLUGINVAL')
    if not pv: return
    got, _ = lines([pv, '--strictness-level', '1', '--skip-gui-tests', '--validate-in-process', '--validate', os.path.join(PLUG, NAME[v] + '.vst3')], 60, 'sounds=')
    record(s, f'{NAME[v]} VST3 loads in the pluginval host with all {COUNT[v]} sounds', bool(got) and f'sounds={COUNT[v]} ' in got[0], got[0] if got else 'no report')

def original_report():
    """What the customer did: old V1, then old V2. Recorded, not judged."""
    install('old1'); a = os.path.exists(exe('v1')); before = digest(shared); install('old2')
    print('REPLAY after V2 2.1.0: V1 app was there:', a, '| still there:', os.path.exists(exe('v1')), '| V1 library replaced:', digest(shared) != before, flush=True)
    results.append(('Replay: V1 1.2.2, then V2 2.1.0', 'V1 app still installed: %s; V1 sounds replaced by V2: %s' % (os.path.exists(exe('v1')), digest(shared) != before), 'INFO', ''))

os.makedirs(os.path.dirname(OUT), exist_ok=True)
for f in (v1_then_v2, v2_then_v1, update, update_beside_old_v1, new_v1_beside_old_v2, chosen_folder, original_report):
    guard(f.__name__, 'clean start', clean); guard(f.__name__, 'ran to the end', f)
guard('end', 'clean', clean)
with open(OUT, 'w', encoding='utf-8') as o:
    o.write('| Test | Check | Result | What the app reported |\n|---|---|---|---|\n')
    for r in results: o.write('| ' + ' | '.join(x.replace('|', '/') for x in r) + ' |\n')
bad = sum(r[2] == 'FAIL' for r in results); print(f'{len(results)} checks, {bad} failed'); sys.exit(bool(bad))
