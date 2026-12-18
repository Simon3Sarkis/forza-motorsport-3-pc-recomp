"""Write tests/input/cov_m<M>_e<E>.txt: title -> FREE PLAY -> QUICK RACE with the manufacturer M steps right
and the environment (track) E steps right, the first car and circuit; through the pre-race to a race of ~40 s
with camera changes (RB) and a look back (Y). For shader / pipeline coverage runs (snaps for checking).
Usage: python tools/make_coverage_script.py M E [T = track layout steps right]"""
import sys
m, e = int(sys.argv[1]), int(sys.argv[2])
tr = int(sys.argv[3]) if len(sys.argv) > 3 else 0
lines = ['# Coverage: FREE PLAY, QUICK RACE, manufacturer +%d, environment +%d, layout +%d (tools/make_coverage_script.py)' % (m, e, tr),
         '0 log boot']
t = 62000
def at(ms, cmd):
    lines.append('%d %s' % (ms, cmd))
at(t, 'press START 150'); t += 6000
at(t, 'press A 150'); t += 5000
at(t, 'press DOWN 150'); t += 1300
at(t, 'press A 150'); t += 5000          # FREE PLAY
at(t, 'press A 150'); t += 5000          # QUICK RACE -> manufacturer select
for _ in range(m):
    at(t, 'press RIGHT 150'); t += 500
t += 1000; at(t, 'snap a_maker'); t += 500
at(t, 'press A 150'); t += 4500          # car select
at(t, 'snap b_car'); t += 500
at(t, 'press A 150'); t += 5000          # showroom
at(t, 'snap c_showroom'); t += 500
at(t, 'press A 150'); t += 4000          # assists popup
at(t, 'press A 150'); t += 4500          # environment select
for _ in range(e):
    at(t, 'press RIGHT 150'); t += 600
t += 1000; at(t, 'snap d_environment'); t += 500
at(t, 'press A 150'); t += 4000          # track select
for _ in range(tr):
    at(t, 'press RIGHT 150'); t += 600
at(t, 'snap e_track'); t += 500
at(t, 'press A 150'); t += 30000         # GO RACE, loading
at(t, 'snap f_prerace'); t += 500
at(t, 'press A 150'); t += 6000          # START RACE
at(t, 'press A 150'); t += 8000
at(t, 'snap g_start'); t += 500
at(t, 'trigger R 0.5 40000'); t += 8000
at(t, 'snap h_race1'); t += 500
for i in range(4):
    at(t, 'press RB 200'); t += 5000
    at(t, 'snap i_cam%d' % i); t += 500
at(t, 'press Y 1500'); t += 800
at(t, 'snap j_back'); t += 2000
at(t, 'snap k_end'); t += 1000
at(t, 'quit')
name = 'tests/input/cov_m%d_e%d%s.txt' % (m, e, '_t%d' % tr if tr else '')
open(name, 'w').write('\n'.join(lines) + '\n')
print(name, 'ends at', t / 1000, 's')
