"""Forza 3's turn on the Steam Deck, one run after another, while _shared/locks/deck.lock is ours (its first line begins with "Forza 3").
    python tools/deck/turn.py list                the runs, what each decides, about how long
    python tools/deck/turn.py push NAME FOLDER    copy a package (dist/...) to the Deck as ~/forza3-NAME, beside the old one, and check the copy
    python tools/deck/turn.py stops               first of all there: try the stops with a harmless program instead of the game (about 1 minute)
    python tools/deck/turn.py run PART|RUN...     old, pairs, menu, mouse, saves, or single runs
Before each run: the lock is ours, nobody plays, battery 25 % or more, 30 s of rest. No vibration (run_native.sh), the Deck's own controller is left out, no setting is changed.
Stops when somebody starts a game from Steam. What it can't see: somebody who only looks through Steam's menus.
Exit: 0 = all ran and passed, 1 = one failed or was not run, 3 = stopped (lock, somebody plays, battery, no answer). The log of a run without a result is put aside, so that it can be repeated."""
import hashlib, os, re, subprocess, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
import hidden_runs as H
LOCK = H.PORTS / '_shared/locks/deck.lock'
DECK = re.search(r'DECK=(\S+)', (ROOT / 'tools/deck/deck.local').read_text())[1]
OLD, LARGE, SMALL = 'forza3-native', 'forza3-large', 'forza3-small'         # 22 December; tonight's code with the old call model; the same code with E1
PAD_ONLY = 'SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x045e/0x028e'
RACE = ['--debug_log_frame_timing=100000']


def judged(name, folder=SMALL, note='', **more):                            # one of hidden_runs.py's runs, with its own checks
    r = H.RUNS[name]
    return dict(dir=folder, script=r['script'], flags=[f for f in r['flags'] if f not in H.WINDOW], check=name, minutes=3, says=note or r['decides'], **more)


def race(folder, says):
    return dict(dir=folder, script='deck_e21', flags=RACE, minutes=4, save='1', says=says)


PARTS = {
    'old': {'dname1': judged('dnam', OLD, 'the name dialog of a new design: does it show, and does a controller answer it'),
            'dcar1': judged('pcar', OLD), 'dpho1': judged('phot', OLD, 'a photo without our fix (the old side, expected to be wrong)', expect_fail=True),
            'dbase1': race(OLD, 'the old package still races as on 22 December (59.7 FPS, 10.3 to 11.1 W)')},
    'pairs': {'dw_l': race(LARGE, 'warm-up, not counted'), 'dw_s': race(SMALL, 'warm-up, not counted'),
              # L S S L S L L S: warmth or battery that drifts steadily hits both sides alike
              **{n: race(LARGE if 'large' in n else SMALL, 'E1: frame rate, slowest 1 %, command thread, watts, processor clock') for n in ('dlarge1', 'dsmall1', 'dsmall2', 'dlarge2', 'dsmall3', 'dlarge3', 'dlarge4', 'dsmall4')}},
    'menu': {'dcost3': dict(dir=SMALL, script='pause_cost', flags=[f for f in H.PAUSE if 'log_level' not in f] + RACE, minutes=5, says='our pause menu with the standings against the game\'s: FPS and watts'),
             'dpten': judged('pten'), 'dptde': judged('ptde'), 'dpaud': judged('paud')},
    'mouse': {f'd{n}': judged(n) for n in ('mmsg', 'mflt', 'mprm', 'mdbl', 'mevt', 'mlde', 'mlru')},
    'saves': {'dphot': judged('phot'), 'dname2': judged('dnam'), 'dpcar': judged('pcar')},
}
ALL = {n: r for p in PARTS.values() for n, r in p.items()}


SAFE = ['-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', '-o', 'ServerAliveInterval=5', '-o', 'ServerAliveCountMax=3']


def ssh(cmd, **k):
    return subprocess.run(['ssh', *SAFE, DECK, cmd], capture_output=True, text=True, **k)


def scp(*what):                                                             # paths from the project folder: scp takes "I:" for a host's name
    subprocess.run(['scp', '-q', *SAFE, *what], cwd=ROOT, check=True)


def stop(why):
    print(f'{time.strftime("%H:%M:%S")} stopped: {why}', flush=True)
    sys.exit(3)


def ours():
    try:
        return LOCK.read_text(errors='replace').startswith('Forza 3')
    except OSError:
        return False


def ready():
    if not ours():
        stop("deck.lock isn't ours")
    p = ssh('cat /sys/class/power_supply/BAT1/capacity /sys/class/power_supply/BAT1/status; ps -eo comm= | grep -E "^(reaper|[Tt]wisted)" | sort -u')
    out = p.stdout.split()
    if len(out) < 2 or not out[0].isdigit():
        stop("the Deck doesn't answer")
    state = p.stdout.splitlines()
    if len(state) > 2:
        stop('somebody plays on the Deck: ' + ' '.join(state[2:]))
    if int(state[0]) < 25:
        stop(f'battery {state[0]} %')
    return f'battery {state[0]} % {state[1]}'


def push(name, folder):
    ready()
    src, final, dst = ROOT / folder, f'forza3-{name}', f'forza3-{name}.new'
    code = ['forza3', *sorted(f.name for f in src.glob('*.so'))]
    want = [hashlib.sha256((src / f).read_bytes()).hexdigest() for f in code]
    if ssh(f'[ -e {final} ]').returncode == 0:
        stop(f'{final} is on the Deck already')
    ssh(f'rm -rf {dst}; mkdir -p {dst}/snaps {dst}/runs {dst}/tests/input {dst}/tools/deck', check=True)
    scp(*[f'{folder}/{f}' for f in code + ['forza3.toml', 'portable.txt']], f'{DECK}:{dst}/')
    # The Disc 2 packs' place is only in the Deck's own settings file; the shader cache is the old package's, so that no run is a cold one.
    ssh(f"cd {dst} && chmod +x forza3 && sed -i 's/\\r$//' forza3.toml && {{ grep -q '^dlc_content_root' forza3.toml || {{ echo; grep '^dlc_content_root' ../{OLD}/forza3.toml; }} >> forza3.toml; }} && cp -r ../{OLD}/cache cache", check=True)
    got = ssh(f"cd {dst} && sha256sum {' '.join(code)}; grep -c '^dlc_content_root' forza3.toml").stdout.replace('*', ' ').split()
    if got[:-1:2] != want or got[-1] != '1':
        stop(f'the copy differs: {got}')
    ssh(f'mv {dst} {final}', check=True)                                      # only a checked copy gets the name that runs use
    print(f'{folder} is on the Deck as {final}')


def aside(name):
    log = ROOT / 'work/runs' / f'{name}.log'
    if log.exists():
        log.replace(log.with_name(f'{name}.failed-{time.strftime("%H%M%S")}.log'))


def remote(name, args, env):
    """remote_run.sh; ends the run on the Deck when deck.lock isn't ours any more. -> its exit code, its output"""
    file = ROOT / f'work/{name}.out'
    with open(file, 'w', encoding='utf-8') as f:
        p = subprocess.Popen([BASH, 'tools/deck/remote_run.sh', name, *args], cwd=ROOT, env=env, stdout=f, stderr=subprocess.STDOUT)
        while p.poll() is None:
            time.sleep(1)
            if not ours():
                ssh(f'systemctl --user stop fs3-{name}')
                p.wait(60)
                stop(f"{name}: deck.lock isn't ours any more, run ended")
    return p.returncode, file.read_text(encoding='utf-8', errors='replace')


def stops():
    """The stops, with tools/deck/idle.sh (sleeps) instead of the game and a script called reaper that plays Steam's starter."""
    ready()
    d, bad = OLD, []
    if ssh(f'[ -x {d}/forza3 ] && mkdir -p {d}/tools/deck {d}/runs {d}/snaps /tmp/f3stops').returncode:
        stop(f'{d} is not on the Deck')
    scp('tools/deck/idle.sh', f'{DECK}:{d}/tools/deck/')
    ssh(f"sed -i 's/\\r$//' {d}/tools/deck/idle.sh; chmod +x {d}/tools/deck/idle.sh; printf '#!/bin/bash\\nsleep 12\\n' > /tmp/f3stops/reaper; chmod +x /tmp/f3stops/reaper", check=True)
    env = dict(os.environ, MSYS_NO_PATHCONV='1', DEST=d, RUN='idle.sh', WAIT_TRIES='1')
    alive = lambda n: ssh(f'systemctl --user is-active -q fs3-{n}').returncode == 0

    def play():                                                             # a service of its own: a program left behind by ssh (setsid too) dies with the connection
        out = ssh('systemctl --user stop fs3-steam 2>/dev/null; systemd-run --user --quiet --collect --unit=fs3-steam /tmp/f3stops/reaper; sleep 0.5').stderr
        if ssh('ps -eo comm= | grep -qx reaper').returncode:
            stop('the stand-in for a game from Steam did not start, so nothing is tried: ' + out[-200:])

    def begin(n, seconds):
        f = open(ROOT / f'work/{n}.out', 'w')
        p = subprocess.Popen([BASH, 'tools/deck/remote_run.sh', n, 'none'], cwd=ROOT, env=dict(env, MAX_SECONDS=str(seconds)), stdout=f, stderr=subprocess.STDOUT)
        for _ in range(20):
            time.sleep(1)
            if alive(n):
                return p
        stop(f'{n}: the harmless program did not start')

    def told(p, n, word):
        try:
            p.wait(40)
        except subprocess.TimeoutExpired:
            bad.append(f'{n}: remote_run.sh still runs')
        return word in (ROOT / f'work/{n}.out').read_text(errors='replace')

    def check(what, ok):
        print(f'  {"works" if ok else "DOES NOT WORK"}: {what}', flush=True)
        if not ok:
            bad.append(what)

    p = begin('stop1', 120)
    play()
    time.sleep(5)
    check('a game started from Steam ends ours within 5 s', not alive('stop1'))
    check('and the output says so', told(p, 'stop1', 'IN USE'))
    play()
    p = subprocess.run([BASH, 'tools/deck/remote_run.sh', 'stop2', 'none'], cwd=ROOT, env=env, capture_output=True, text=True)
    check('while somebody plays nothing of ours starts', p.returncode == 75 and 'IN USE' in p.stdout and not alive('stop2'))
    time.sleep(13)
    p = begin('stop3', 8)
    time.sleep(12)
    check('the time limit ends a run', not alive('stop3') and told(p, 'stop3', 'TIME LIMIT'))
    p = begin('stop4', 120)
    subprocess.run(['taskkill', '/T', '/F', '/PID', str(p.pid)], capture_output=True)
    time.sleep(3)
    still = alive('stop4')
    play()
    time.sleep(6)
    check('it also works when the PC side is gone', still and not alive('stop4'))
    ssh('systemctl --user stop fs3-steam fs3-stop1 fs3-stop2 fs3-stop3 fs3-stop4; rm -rf /tmp/f3stops')
    return 1 if bad else 0


def one(name, r):
    if (ROOT / 'work/runs' / f'{name}.log').exists():
        print(f'{name}: name already used, not run')
        return None
    state = ready()
    d = r['dir']
    if ssh(f'[ -x {d}/forza3 ] && mkdir -p {d}/tools/deck {d}/tests/input {d}/runs {d}/snaps').returncode:
        stop(f'{d} is not on the Deck')
    scp(*[f'tools/deck/{f.name}' for f in (ROOT / 'tools/deck').glob('*.sh')], f'{DECK}:{d}/tools/deck/')
    scp(f"tests/input/{r['script']}.txt", f'{DECK}:{d}/tests/input/')
    ssh(f"chmod +x {d}/tools/deck/*.sh; sed -i 's/\\r$//' {d}/tools/deck/*.sh {d}/tests/input/{r['script']}.txt; sleep 30", check=True)
    print(f'{time.strftime("%H:%M:%S")} {name} ({d}, {state}): {r["says"]}', flush=True)
    env = dict(os.environ, MSYS_NO_PATHCONV='1', DEST=d, RUN='run_native.sh', RUN_ENV=PAD_ONLY, WAIT_TRIES='1', MAX_SECONDS=str(60 * r['minutes'] + 120),
               SAVE=r.get('save', f'/home/deck/{OLD}/save_after_intro1'))
    code, out = remote(name, [f"tests/input/{r['script']}.txt", *r['flags'], '--log_max_file_size_mb=1024'], env)    # one log file, whatever it holds
    if code or 'IN USE' in out:
        aside(name)
    if 'IN USE' in out:
        stop(f'{name}: somebody uses the Deck')
    if code in (75, 255):
        stop(f'{name}: the Deck is busy or gone: ' + out.strip()[-300:])
    if code or re.search('OVERLAP|TIME LIMIT', out):
        aside(name)
        print(f'{name}: NO RESULT (rc {code}): ' + ' | '.join(re.findall('.*(?:OVERLAP|TIME LIMIT|busy|asked).*', out)[:3]))
        return False
    H.sheet(ROOT / 'work/snaps' / name)
    code = re.search(r'^exit (\d+) at', out, re.M)
    code = int(code[1]) if code else 'none'
    if 'check' not in r:
        log = ROOT / 'work/runs' / f'{name}.log'
        s = H.text_of(log) if log.is_file() else ''
        bad = ([f'exit {code}'] if code != 0 else []) + ([] if 'phase: end' in s else ['no "phase: end"']) + re.findall(r'input_script: .*(?:TIMED OUT|REQUIRED|FAILED|unknown command).*|\[critical\].*', s)
        print(f'{name}: ' + ('ran to its end, in the race' if not bad else 'FAILED: ' + '; '.join(bad[:4])))
        if bad:
            aside(name)
        return not bad
    if H.RUNS[r['check']].get('files'):
        try:
            scp('-r', f'{DECK}:{d}/userdata-{name}', f'work/userdata/{name}')
        except subprocess.CalledProcessError:
            print(f'{name}: its save folder could not be fetched')           # judge() says then that there is no photo
    bad = H.judge(r['check'], name, code, 0, deck=True)
    expected = bool(bad) and bool(r.get('expect_fail')) and all(b.startswith('missing: ') for b in bad)    # the old side: a photo is there, only our fix's lines are not
    print(f'{name}: ' + ('PASSED' if not bad else 'FAILED\n  ' + '\n  '.join(bad)) + (' (all as expected without the fix)' if expected else ''))
    print(f'  pictures: work/snaps/{name}/sheet.png')
    if bad and not expected:
        aside(name)
    return not bad or expected


BASH = r'C:\Program Files\Git\bin\bash.exe'


def main():
    a = sys.argv[1:]
    if a == ['list']:
        for p, runs in PARTS.items():
            print(f"{p}: about {sum(r['minutes'] for r in runs.values())} minutes")
            for n, r in runs.items():
                print(f"  {n:8} {r['minutes']} min  {r['dir']:14} {r['script']:20} {r['says']}")
        return 0
    if a == ['stops']:
        return stops()
    if a[:1] == ['push'] and len(a) == 3:
        return push(*a[1:])
    if a[:1] == ['run'] and a[1:] and all(n in PARTS or n in ALL for n in a[1:]):
        names = [m for n in a[1:] for m in (PARTS[n] if n in PARTS else [n])]
        res = {n: one(n, ALL[n]) for n in names}
        pairs = [n for n in names if 'frame_timing' in ' '.join(ALL[n]['flags']) and res[n]]
        if [n for n in pairs if ALL[n]['script'] == 'deck_e21']:
            subprocess.run([sys.executable, '-I', 'tools/deck/race_table.py', *[n for n in pairs if ALL[n]['script'] == 'deck_e21']], cwd=ROOT)
        if 'dcost3' in pairs:
            subprocess.run([sys.executable, '-I', 'tools/deck/phase_stats.py', 'dcost3'], cwd=ROOT)
        return 0 if all(res.values()) else 1
    print(__doc__)
    return 2


if __name__ == '__main__':
    try:
        sys.exit(main())
    except subprocess.CalledProcessError as e:                              # a copy or a command on the Deck failed
        stop(f'{" ".join(map(str, e.cmd))[:300]}: exit {e.returncode} {(e.stderr or "")[-200:]}')
