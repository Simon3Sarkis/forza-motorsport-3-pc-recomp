"""Forza 3's test runs on the PC that nobody sees (owner's rule, 2026-12-23): every one says what it decides and checks its own log.
    python tools/hidden_runs.py list                 the runs: what each decides, when it passes, how long it may take
    python tools/hidden_runs.py freeze               copy the finished build to work/bin_hidden, which the runs use (a build may go on beside them)
    python tools/hidden_runs.py run NAME...          one after another, each through the shared queue (Top Spin 3's work/pc.py: hidden desktop, gives way to the owner)
    python tools/hidden_runs.py lint                 look for mistakes in the scripts, without a run
    python tools/hidden_runs.py check NAME FOLDER    look again at a finished run (work/snaps/FOLDER, work/runs/FOLDER.log)
A run works on a copy of a test save in work/userdata/<folder>, never on a player's. Pictures: work/snaps/<folder>, all on sheet.png there; log: work/runs/<folder>.log.
Exit: 0 = passed, 1 = failed, else pc.py's code (= no result, see its head). Passed = the log says so; the pictures still have to be looked at where `look` says it.
Mouse and keys for our own pause menu: `snap do_<n>_<action>` in a script posts the action to the game's window (as tools/post_input.ps1 did, which finds visible windows only)."""
import ctypes as C, glob, os, re, shutil, subprocess, sys, threading, time
from ctypes import wintypes as W
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PORTS = Path('F:/Xbox 360 Recomps')
BUILD, BIN = ROOT / 'out/build/win-amd64-relwithdebinfo', ROOT / 'work/bin_hidden'
HIDDEN = '--test_run_hidden=true'
PAD = '--hid_virtual_pad=xbox360'
KEYS = ['--forza3_debug_log_keys=true', '--forza3_debug_log_scenes=true']
PAUSE = ['--forza3_pause_menu=true', '--present_capture_interval_ms=600000', '--log_level=debug', PAD]
WINDOW = ['--window_width=1600', '--window_height=900']

A, B, X, NONE = '1000', '2000', '4000', '0000'
FAULTS = ["a prompt can't be read", 'off the screen', 'over each other', 'not on one line', 'a button twice', 'over each other', 'a prompt is missing']
# clicks: the buttons that clicks on question boxes gave, in order, or (button, words the log gives as the reason). places: where the first box's
# prompts are drawn (left edges, 1280 x 720), which the places read from the game have to match. need / never: patterns in the log. ends: 'quit' = the script's last line was reached;
# 'self' = the game was closed by an answer before that. minutes: the most it may take (pc.py ends it then). look: what only the pictures can say.
RUNS = {
    'mflt': dict(script='mouse_prompt_faults', flags=KEYS + [PAD], minutes=4, clicks=[(NONE, f) for f in FAULTS] + [X],
                 decides='a question whose prompts lie wrong (7 ways): a click where YES is does nothing; with the right places NO works'),
    'mmsg': dict(script='mouse_msgbox', flags=KEYS + [PAD], minutes=4, clicks=[NONE, NONE, NONE, B, X, A], places=[266, 361, 482], ends='self',
                 decides='the QUIT question: clicks on its text, beside it and between prompts do nothing; CANCEL, NO and YES by click'),
    'mdbl': dict(script='mouse_double', flags=KEYS + [PAD], minutes=6, need=['none: just opened'], never=['message box, button 1000'],
                 decides="a double click on the race's QUIT, whose end lies under the question's YES, opens the question and doesn't answer it",
                 look='question: the QUIT question is up, and the pointer was on its YES'),
    'mprm': dict(script='prompts_race', flags=KEYS + [PAD], minutes=5, clicks=[NONE, NONE, f'(?!{A}|{NONE})....', A],
                 decides="the race's RESTART question by its prompts", look='"no" = the pause menu again, "yes" = the race from its start'),
    'mlde': dict(script='prompts_lang', flags=KEYS + [PAD, '--user_language=3'], minutes=4, clicks=[NONE, A], ends='self', need=[r'\(prompts \['],
                 decides='the places of the prompts in German; YES by click', look='box.png against the places in the log'),
    'mlru': dict(script='prompts_lang', flags=KEYS + [PAD, '--user_language=12'], minutes=4, clicks=[NONE, A], ends='self', need=[r'\(prompts \['],
                 decides='the same in Russian', look='box.png against the places in the log'),
    'kpnt': dict(script='keys_paint_save', flags=KEYS, minutes=5, need=['menu buttons 0010', '8201C414'], never=['Input: now xbox'],
                 decides='keyboard only: M = START opens SAVE when painting', look='painted.png: the SAVE prompt says M'),
    'mevt': dict(script='mouse_events', flags=KEYS + [PAD], minutes=6, clicks=[NONE, A],
                 decides='event list and full car list by mouse', look='the highlight is on the cell pointed at in every p_ picture; event_open and cl_row show that the clicks opened something'),
    'pten': dict(script='pause_lang', flags=PAUSE + WINDOW, minutes=5, ends='self', need=['pause menu: 8 in the standings', r'\| player', 'shot_de_quit_yes', 'PC SETTINGS: quitting'], never=['no text for item'],
                 decides='standings in our pause menu, English', look='the table against the race; compare with work/pause_report.png'),
    'ptde': dict(script='pause_lang', flags=PAUSE + WINDOW + ['--user_language=3'], minutes=5, ends='self', need=['2=NEU STARTEN', 'pause menu: 8 in the standings', 'shot_de_quit_yes', 'PC SETTINGS: quitting'], never=['no text for item'],
                 decides="rows and column titles in the game's German", look='nothing cut off'),
    'ptru': dict(script='pause_lang', flags=PAUSE + ['--window_width=2520', '--window_height=1080', '--aspect_ratio=21:9', '--user_language=12'], minutes=5, ends='self',
                 need=['2=RESTART', r'in the standings \(pl, driver', 'shot_de_quit_yes', 'PC SETTINGS: quitting'], never=['no text for item'],
                 decides='Russian falls back to English instead of empty boxes; the table at 21:9', look='nothing cut off, place 1st to 8th'),
    'pmou': dict(script='pause_mouse', flags=PAUSE + WINDOW + KEYS, minutes=5, ends='self', post=True, need=['posted: 18 actions'],
                 decides='our pause menu with mouse and keyboard, as window messages', look='each shot against its line in the script'),
    'paud': dict(script='pause_audio', flags=PAUSE + WINDOW + KEYS, minutes=5, need=['pause menu: item 4'], never=['no text for item'],
                 decides='the AUDIO row again, now with the standings'),
    'pcar': dict(script='paint_test_drive', flags=['--forza3_debug_log_scenes=true', PAD, '--vulkan_debug_log_resolve_decisions_remaining=200000'], minutes=7,
                 decides='a car painted in the port, driven: right, or noise (its paint is read back by the CPU, 1024 wide, by reading)',
                 look='race1, race2: the colour of painted.png; the log: "dest=1024x" lines say copy-guest-memory or disabled-after-resolve'),
    'phot': dict(script='photo_save', flags=['--forza3_debug_log_scenes=true', '--present_capture_interval_ms=600000', '--log_level=debug', PAD, '--vulkan_debug_log_resolve_decisions_remaining=200000'],
                 minutes=6, need=['XamShowKeyboardUI: returned "Forza"', 'photo: saved from the copied picture', r'readback-window: resolve dest=0x\w+ len=0x(398000|280000|118000) ', r'copy-guest-memory.*dest=416x234'], files='jpg', never=['photo: .*(FAILED|not copied|no save)'],
                 decides='a photo is saved right, and its first thumbnail', look='every step; the JPG in work/userdata/<run>'),
    'dnam': dict(script='designs_name', flags=KEYS + WINDOW + [PAD, '--present_capture_interval_ms=600000', '--log_level=debug'], minutes=6, need=['XamShowKeyboardUI', 'XamShowKeyboardUI: cancelled', 'XamShowKeyboardUI: returned "Forza1"'],
                 decides='a new design gets a name with a controller alone, and the game gets none of the presses meanwhile', look='all shots'),
}


def text_of(log):
    return Path(log).read_text(encoding='utf-8', errors='replace')


def judge(name, folder, code, posted, deck=False):
    """-> list of faults; empty = passed. deck: a run on the Steam Deck (tools/deck/turn.py), on its screen and without window messages."""
    r = RUNS[name]
    log = ROOT / 'work/runs' / (folder + '.log')
    if not log.is_file():
        return ['there is no log']
    s = text_of(log)
    bad = []
    if not deck and 'test_run_hidden: the window stays hidden' not in s:
        bad.append('the build has no hidden switch, or it was off')
    gpu = re.search(r"Vulkan device '([^']+)'", s)
    if not gpu or ('VANGOGH' if deck else '4090') not in gpu[1]:
        bad.append(f"not on the {'Steam Deck' if deck else 'RTX 4090'}: {gpu[1] if gpu else 'no device in the log'}")
    bad += [f'timed out: {m}' for m in re.findall(r'input_script: .*TIMED OUT.*', s)]
    bad += [f'not in the race: {m}' for m in re.findall(r'input_script: .*REQUIRED.*', s)]
    bad += [f'script fault: {m}' for m in re.findall(r'input_script: .*(?:FAILED|unknown command|skipped:).*', s)]
    bad += [f'fatal: {m[:200]}' for m in re.findall(r'\[critical\].*', s)]
    reached = re.search(r'input_script: t=\d+ ms \(line \d+\): quit', s)
    if r.get('ends') == 'self':
        if reached or 'still_running' in s and re.search(r'snap still_running ->', s):
            bad.append('the game was still running after YES')
    elif not reached:
        bad.append("the script's last line was not reached")
    if code != 0:
        bad.append(f'the game ended with exit code {code}')
    if 'clicks' in r:
        got = re.findall(r'click on a message box, button ([0-9A-F]{4}) \(prompts(.*)\)', s)
        want = [w if isinstance(w, tuple) else (w, '') for w in r['clicks']]
        if len(got) != len(want) or not all(re.fullmatch(w, g) and why in said for (w, why), (g, said) in zip(want, got)):
            bad.append(f"clicks gave {got}, expected {r['clicks']}")
        if 'places' in r:
            left = [int(x) + 8 for x in re.findall(r'\[[0-9A-F]{4} (-?\d+)\.\.', got[0][1])] if got else []
            if len(left) != len(r['places']) or any(abs(a - b) > 12 for a, b in zip(left, r['places'])):
                bad.append(f"the prompts were read at {left}, but are drawn at {r['places']}: no click on them can be trusted")
    if 'files' in r and not [f for f in (ROOT / 'work/userdata' / folder).rglob('*') if f.is_file() and f.read_bytes()[:3] == b'\xff\xd8\xff']:
        bad.append('no JPG in the save folder')
    whole = s + f'\nposted: {posted} actions\n'
    bad += [f'missing: {p}' for p in r.get('need', []) if not (deck and p.startswith('posted')) and not re.search(p, whole)]
    bad += [f'should not be there: {p}' for p in r.get('never', []) if re.search(p, whole)]
    return bad


BUTTONS = {'A', 'B', 'X', 'Y', 'START', 'BACK', 'LB', 'RB', 'LS', 'RS', 'UP', 'DOWN', 'LEFT', 'RIGHT'}
N, D = r'\d+', r'-?\d*\.?\d+'
COMMANDS = dict(log=r'\S.*', snap=r'\w+', press=rf'[A-Z+]+ {N}', key=rf'\w+ {N}', pointer=rf'{D} {D}', stick=rf'[LR] {D} {D} {N}', trigger=rf'[LR] {D} {N}', set=r'\w+ \S+', quit='',
                waitset=rf'\w+ \S+ {N}', pressuntilset=rf'[A-Z+]+ {N} \w+ \S+ {N}', require=rf'\w+( {D})?')


def lint(name):
    """The mistakes that would waste a run: unknown commands, wrong arguments, no quit, a scene that isn't one, a script that doesn't fit into its minutes."""
    r, bad, t, quits = RUNS[name], [], 0, False
    for i, line in enumerate((ROOT / 'tests/input' / (r['script'] + '.txt')).read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip() or line.startswith('#'):
            continue
        m = re.fullmatch(r'(\+?)(\d+) (\w+) ?(.*)', line.rstrip())
        if not m or m[3] not in COMMANDS or not re.fullmatch(COMMANDS[m[3]], m[4]):
            bad.append(f'line {i}: {line}')
            continue
        t = t + int(m[2]) if m[1] else int(m[2])
        quits = quits or m[3] == 'quit'
        if m[3] in ('press', 'pressuntilset') and not set(m[4].split()[0].split('+')) <= BUTTONS:
            bad.append(f'line {i}: no such button: {line}')
        if 'forza3_debug_scene' in m[4] and not re.search(r'forza3_debug_scene !?82[0-9A-F]{6} ', m[4]):
            bad.append(f'line {i}: no scene: {line}')
    if not quits:
        bad.append('no quit')
    if t / 1000 > 60 * r['minutes'] - 60:
        bad.append(f'{t / 1000:.0f} s of script and only {r["minutes"]} minutes')
    return bad


# ---- Window messages. The desktop is the run's own; nothing here can reach the owner's.
VK = dict(Return=0x0D, Space=0x20, Up=0x26, Down=0x28, Left=0x25, Right=0x27, Tab=0x09, Escape=0x1B, Backspace=0x08, Delete=0x2E, PageUp=0x21, PageDown=0x22)
EXTENDED = {'Up', 'Down', 'Left', 'Right', 'Delete', 'PageUp', 'PageDown'}


class Poster(threading.Thread):
    def __init__(self, pid, folder):
        super().__init__(daemon=True)
        self.pid, self.folder, self.done, self.stop, self.count = pid, folder, set(), False, 0
        u = self.u = C.WinDLL('user32', use_last_error=True)
        u.SetProcessDPIAware()
        self.each = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        u.EnumWindows.argtypes = (self.each, W.LPARAM)
        u.PostMessageW.argtypes = (W.HWND, W.UINT, W.WPARAM, W.LPARAM)
        u.PostMessageW.restype = W.BOOL
        u.GetClientRect.argtypes = (W.HWND, C.POINTER(W.RECT))
        u.GetWindowThreadProcessId.argtypes = (W.HWND, C.POINTER(W.DWORD))
        u.GetClassNameW.argtypes = (W.HWND, W.LPWSTR, C.c_int)

    def window(self):
        found = []

        def one(h, _):
            pid, name, r = W.DWORD(), C.create_unicode_buffer(64), W.RECT()
            self.u.GetWindowThreadProcessId(h, C.byref(pid))
            if pid.value == self.pid:
                self.u.GetClassNameW(h, name, 64)
                self.u.GetClientRect(h, C.byref(r))
                if 'SDL' in name.value.upper() and r.right * r.bottom > 100000:
                    found.append((r.right * r.bottom, h, r.right, r.bottom))
            return True
        self.u.EnumWindows(self.each(one), 0)
        return max(found)[1:] if found else None

    def post(self, h, *messages):
        ok = True
        for m, w, l in messages:
            ok = bool(self.u.PostMessageW(h, m, w, l)) and ok
        return ok

    def act(self, name):
        _, _, kind, *a = name.split('_')
        win = self.window()
        if not win:
            return 'no window'
        h, w, ht = win
        if kind == 'key':
            vk = VK.get(a[0]) or ord(a[0].upper())
            scan = self.u.MapVirtualKeyW(vk, 0) << 16 | (1 << 24 if a[0] in EXTENDED else 0) | 1
            ok = self.post(h, (0x100, vk, scan))
            time.sleep(0.09)
            ok = self.post(h, (0x101, vk, scan | 0xC0000000)) and ok
        else:
            at = int(ht * int(a[1]) / 1000) << 16 | int(w * int(a[0]) / 1000)
            # Windows answers the first move with "the mouse has left" (the real one isn't there), which moves SDL's pointer away. So the press and
            # the release go out together with a move of their own.
            ok = self.post(h, (0x200, 0, at))
            time.sleep(0.08)
            down, up, held = {'click': (0x201, 0x202, 1), 'rclick': (0x204, 0x205, 2)}.get(kind, (0, 0, 0))
            ok = self.post(h, *([(0x200, 0, at)] + ([(down, held, at), (up, 0, at)] if down else []))) and ok
        self.count += ok
        return 'posted' if ok else f'not posted ({C.get_last_error()})'

    def run(self):
        while not self.stop:
            time.sleep(0.015)
            for f in sorted(glob.glob(str(self.folder / 'do_*.bmp'))):
                n = Path(f).stem
                if n not in self.done:
                    self.done.add(n)
                    print(f'{time.strftime("%H:%M:%S")} {n}: {self.act(n)}', flush=True)


def inside(name):
    """On the hidden desktop, started by pc.py."""
    r = RUNS[name]
    folder = f'h_{name}_{time.strftime("%m%d_%H%M%S")}'
    data, snaps, runs = ROOT / 'work/userdata' / folder, ROOT / 'work/snaps' / folder, ROOT / 'work/runs'
    for d in (data, snaps, runs):
        d.mkdir(parents=True, exist_ok=True)
    save = ROOT / 'work/saves' / r.get('save', 'after_intro1')
    if not any(save.iterdir()):
        print(f'{save} is empty')
        return 1
    shutil.copytree(save, data, dirs_exist_ok=True)
    before = set(glob.glob(str(BIN / 'logs/*.log')))
    cmd = [str(BIN / 'forza3.exe'), f'--input_script={ROOT / "tests/input" / (r["script"] + ".txt")}', f'--user_data_root={data}', f'--cache_root={ROOT / "work/cache"}',
           f'--input_script_snap_dir={snaps}', f'--dlc_content_root={ROOT / "work/dlc"}', '--log_max_file_size_mb=1024', '--hid_rumble_enabled=false', HIDDEN] + r['flags']
    print(f'{folder}: {r["decides"]}', flush=True)
    p = subprocess.Popen(cmd, cwd=BIN)
    poster = Poster(p.pid, snaps) if r.get('post') else None
    if poster:
        poster.start()
    try:
        code = p.wait(60 * r['minutes'] - 25)                           # before pc.py's own limit, so that the log is still kept
    except subprocess.TimeoutExpired:
        p.kill()
        p.wait()
        code = 'too long'
    if poster:
        poster.stop = True
        poster.join(2)
    time.sleep(1)
    new = sorted(set(glob.glob(str(BIN / 'logs/*.log'))) - before, key=os.path.getmtime)
    if new:
        shutil.copy(new[-1], runs / (folder + '.log'))
    posted = poster.count if poster else 0
    sheet(snaps)
    bad = judge(name, folder, code, posted)
    print(f'{folder}: ' + ('PASSED' if not bad else 'FAILED\n  ' + '\n  '.join(bad)))
    if r.get('look'):
        print(f'  still to look at (work/snaps/{folder}/sheet.png): {r["look"]}')
    return 1 if bad else 0


def sheet(snaps):
    from PIL import Image, ImageDraw
    for f in glob.glob(str(snaps / '*.bmp')):
        Image.open(f).save(f[:-4] + '.png')
        os.remove(f)
    names = [f for f in sorted(glob.glob(str(snaps / '*.png')), key=os.path.getmtime) if Path(f).stem != 'sheet' and not Path(f).stem.startswith('do_')]
    if not names:
        return
    s = Image.new('RGB', (3 * 640, 376 * ((len(names) + 2) // 3)))
    for i, n in enumerate(names):
        m = Image.open(n).convert('RGB')
        m.thumbnail((640, 360))
        s.paste(m, (i % 3 * 640, i // 3 * 376 + 16))
        ImageDraw.Draw(s).text((i % 3 * 640 + 4, i // 3 * 376 + 2), Path(n).stem, fill=(255, 255, 0))
    s.save(snaps / 'sheet.png')


def freeze():
    BIN.mkdir(parents=True, exist_ok=True)
    for f in [BUILD / 'forza3.exe', *(ROOT / 'third_party/rexglue-sdk/out/win-amd64').glob('*.dll')]:
        shutil.copy2(f, BIN)
    shutil.copy(ROOT / 'config/forza3.runtime.toml', BIN / 'forza3.toml')
    for d in ('game', 'disc2'):
        if (ROOT / d).is_dir() and not (BIN / d).exists():
            subprocess.run(['cmd', '/c', 'mklink', '/J', str(BIN / d), str(ROOT / d)], check=True, stdout=subprocess.DEVNULL)
    if b'test_run_hidden' not in (BIN / 'rexruntimerd.dll').read_bytes() + (BIN / 'forza3.exe').read_bytes():
        print('this build has no hidden switch: no run can start')
        return 1
    print(f'{BIN}: ' + ', '.join(sorted(f.name for f in BIN.iterdir())))
    return 0


def run(names):
    if unknown := [n for n in names if n not in RUNS] or ([] if names else ['nothing named']):
        print('unknown:', *unknown)
        return 2
    if not (BIN / 'forza3.exe').is_file() or b'test_run_hidden' not in (BIN / 'rexruntimerd.dll').read_bytes() + (BIN / 'forza3.exe').read_bytes():
        print('work/bin_hidden holds no build with the hidden switch: freeze first')
        return 2
    if bad := {n: b for n in names if (b := lint(n))}:
        print('script faults, nothing started:', bad)
        return 2
    os.environ['PC_QUEUE'] = str(PORTS / '_shared/pc')
    results = {}
    for n in names:
        results[n] = subprocess.call([sys.executable, str(PORTS / 'Top Spin 3/work/pc.py'), 'run', '--label', f'forza3_{n}', '--minutes', str(RUNS[n]['minutes']), '--share', '--',
                                      sys.executable, str(Path(__file__).resolve()), '--inside', n, HIDDEN])
        if results[n] not in (0, 1):                                    # not a result: the queue, a window, the graphics card. Whoever started this has to look
            break
    print('---')
    for n in names:
        rc = results.get(n)
        print(f'{n}: ' + ('not started' if rc is None else {0: 'passed', 1: 'FAILED'}.get(rc, f'no result, pc.py {rc}')))
    return max((rc for rc in results.values()), default=2)


def main():
    a = sys.argv[1:]
    if a[:1] == ['--inside'] and a[2:] == [HIDDEN]:
        return inside(a[1])
    if a == ['list']:
        for n, r in RUNS.items():
            print(f"{n:5} {r['minutes']} min at most  {r['decides']}\n      passes: " + '; '.join(
                [{'self': 'the game closes by the answer'}.get(r.get('ends'), 'the script runs to its end')] + (['clicks give ' + ' '.join(w if isinstance(w, str) else w[0] for w in r['clicks'])] if 'clicks' in r else [])
                + [f'log has "{p}"' for p in r.get('need', [])] + [f'log lacks "{p}"' for p in r.get('never', [])]) + (f"\n      look: {r['look']}" if 'look' in r else ''))
        return 0
    if a == ['lint']:
        bad = {n: b for n in RUNS if (b := lint(n))}
        print('\n'.join(f'{n}: {b}' for n, b in bad.items()) or f'{len(RUNS)} scripts: nothing found')
        return 1 if bad else 0
    if a == ['freeze']:
        return freeze()
    if a[:1] == ['run']:
        return run(a[1:])
    if a[:1] == ['check'] and len(a) == 3:
        bad = judge(a[1], a[2], 0, 18)
        print('passed (exit code and window messages not looked at)' if not bad else '\n'.join(bad))
        return 1 if bad else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main())
