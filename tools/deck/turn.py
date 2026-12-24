"""Forza 3's turn on the Steam Deck, one run after another, while _shared/locks/deck.lock is ours (its first line begins with "Forza 3").
    python tools/deck/turn.py list                the runs, what each decides, about how long
    python tools/deck/turn.py push NAME FOLDER    copy a package (dist/...) to the Deck as ~/forza3-NAME, beside the old one, and check the copy
    python tools/deck/turn.py run PART|RUN...     old, pairs, menu, mouse, saves, or single runs
Before each run: the lock is ours, nobody plays, battery 25 % or more, 30 s of rest. No vibration (run_native.sh), the Deck's own controller is left out, no setting is changed.
Stops when somebody starts a game from Steam. What it can't see: somebody who only looks through Steam's menus.
Exit: 0 = all ran and passed, 1 = one failed, 3 = stopped (lock, somebody plays, battery, no answer)."""
import os, re, subprocess, sys, time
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
              **{f'd{k}{i}': race(d, 'E1: frame rate, slowest 1 %, command thread, watts, processor clock') for i in (1, 2, 3) for k, d in (('large', LARGE), ('small', SMALL))}},
    'menu': {'dcost3': dict(dir=SMALL, script='pause_cost', flags=[f for f in H.PAUSE if 'log_level' not in f] + RACE, minutes=5, says='our pause menu with the standings against the game\'s: FPS and watts'),
             'dpten': judged('pten'), 'dptde': judged('ptde'), 'dpaud': judged('paud')},
    'mouse': {f'd{n}': judged(n) for n in ('mmsg', 'mflt', 'mprm', 'mdbl', 'mevt', 'mlde', 'mlru')},
    'saves': {'dphot': judged('phot'), 'dpcar': judged('pcar')},
}
ALL = {n: r for p in PARTS.values() for n, r in p.items()}


def ssh(cmd, **k):
    return subprocess.run(['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10', DECK, cmd], capture_output=True, text=True, **k)


def scp(*what):                                                             # paths from the project folder: scp takes "I:" for a host's name
    subprocess.run(['scp', '-q', '-o', 'BatchMode=yes', *what], cwd=ROOT, check=True)


def stop(why):
    print(f'{time.strftime("%H:%M:%S")} stopped: {why}', flush=True)
    sys.exit(3)


def ready():
    if not LOCK.is_file() or not LOCK.read_text(errors='replace').startswith('Forza 3'):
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
    src, dst = ROOT / folder, f'forza3-{name}'
    code = ['forza3', *sorted(f.name for f in src.glob('*.so'))]
    if ssh(f'[ -e {dst} ]').returncode == 0:
        stop(f'{dst} is on the Deck already')
    ssh(f'mkdir -p {dst}/snaps {dst}/runs {dst}/tests/input {dst}/tools/deck', check=True)
    scp(*[f'{folder}/{f}' for f in code + ['forza3.toml', 'portable.txt']], f'{DECK}:{dst}/')
    # The Disc 2 packs' place is only in the Deck's own settings file; the shader cache is the old package's, so that no run is a cold one.
    ssh(f"cd {dst} && chmod +x forza3 && sed -i 's/\\r$//' forza3.toml && {{ grep -q '^dlc_content_root' forza3.toml || {{ echo; grep '^dlc_content_root' ../{OLD}/forza3.toml; }} >> forza3.toml; }} && cp -r ../{OLD}/cache cache", check=True)
    want = subprocess.run(['sha256sum', *code], cwd=src, capture_output=True, text=True, check=True).stdout.replace('*', ' ').split()
    got = ssh(f"cd {dst} && sha256sum {' '.join(code)}; grep -c '^dlc_content_root' forza3.toml").stdout.replace('*', ' ').split()
    if got[:-1] != want or got[-1] != '1':
        stop(f'the copy differs: {got}')
    print(f'{folder} is on the Deck as {dst}')


def one(name, r):
    if (ROOT / 'work/runs' / f'{name}.log').exists():
        print(f'{name}: name already used, not run')
        return None
    state = ready()
    d = r['dir']
    if ssh(f'[ -x {d}/forza3 ] && mkdir -p {d}/tools/deck {d}/tests/input && rm -f {d}/forza3.user.toml').returncode:
        stop(f'{d} is not on the Deck')
    scp(*[f'tools/deck/{f.name}' for f in (ROOT / 'tools/deck').glob('*.sh')], f'{DECK}:{d}/tools/deck/')
    scp(f"tests/input/{r['script']}.txt", f'{DECK}:{d}/tests/input/')
    ssh(f"chmod +x {d}/tools/deck/*.sh; sed -i 's/\\r$//' {d}/tools/deck/*.sh {d}/tests/input/{r['script']}.txt; sleep 30", check=True)
    print(f'{time.strftime("%H:%M:%S")} {name} ({d}, {state}): {r["says"]}', flush=True)
    env = dict(os.environ, MSYS_NO_PATHCONV='1', DEST=d, RUN='run_native.sh', RUN_ENV=PAD_ONLY, MAX_SECONDS=str(60 * r['minutes'] + 120),
               SAVE=r.get('save', f'/home/deck/{OLD}/save_after_intro1'))
    p = subprocess.run([BASH, 'tools/deck/remote_run.sh', name, f"tests/input/{r['script']}.txt", *r['flags']], cwd=ROOT, env=env, capture_output=True, text=True, errors='replace')
    out = p.stdout + p.stderr
    (ROOT / f'work/{name}.out').write_text(out, encoding='utf-8')
    if 'IN USE' in out:
        stop(f'{name}: somebody uses the Deck')
    if p.returncode or re.search('OVERLAP|TIME LIMIT', out):
        print(f'{name}: NO RESULT (rc {p.returncode}): ' + ' | '.join(re.findall('.*(?:OVERLAP|TIME LIMIT|busy|asked).*', out)[:3]))
        return False
    H.sheet(ROOT / 'work/snaps' / name)
    code = re.search(r'^exit (\d+) at', out, re.M)
    code = int(code[1]) if code else 'none'
    if 'check' not in r:
        log = ROOT / 'work/runs' / f'{name}.log'
        ok = code == 0 and log.is_file() and 'phase: end' in H.text_of(log)
        print(f'{name}: ' + ('ran to its end' if ok else f'FAILED, exit {code}'))
        return ok
    if H.RUNS[r['check']].get('files'):
        scp('-r', f'{DECK}:{d}/userdata-{name}', f'work/userdata/{name}')
    bad = H.judge(r['check'], name, code, 0, deck=True)
    print(f'{name}: ' + ('PASSED' if not bad else 'FAILED\n  ' + '\n  '.join(bad)) + (' (expected)' if bad and r.get('expect_fail') else ''))
    print(f'  pictures: work/snaps/{name}/sheet.png')
    return not bad or bool(r.get('expect_fail'))


BASH = r'C:\Program Files\Git\bin\bash.exe'


def main():
    a = sys.argv[1:]
    if a == ['list']:
        for p, runs in PARTS.items():
            print(f"{p}: about {sum(r['minutes'] for r in runs.values())} minutes")
            for n, r in runs.items():
                print(f"  {n:8} {r['minutes']} min  {r['dir']:14} {r['script']:20} {r['says']}")
        return 0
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
        return 0 if all(v is not False for v in res.values()) else 1
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main())
