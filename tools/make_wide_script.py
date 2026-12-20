"""Write tests/input/wide_e<E>.txt: the same route as make_coverage_script.py (FREE PLAY -> QUICK RACE, first car,
environment E steps right, layout T) with snaps at fixed times for same-spot comparisons between picture shapes
(run it with --aspect_ratio=16:9 / 21:9 / 32:9 / 16:10 and compare the snaps): pre-race shots, the start, the race in
the chase view every 2.5 s, then the hood and cockpit views, a look back, the rewind and the pause menu.
Usage: python tools/make_wide_script.py E [T]   (E: 0 Amalfi Coast, 11 New York Circuit, 21 Sunset Peninsula; NOTES
"Shader coverage" runs name the rest)"""
import sys
e = int(sys.argv[1])
tr = int(sys.argv[2]) if len(sys.argv) > 2 else 0
lines = ['# Wide pictures, same spots: FREE PLAY, QUICK RACE, environment +%d, layout +%d (tools/make_wide_script.py)' % (e, tr),
         '0 log boot']
t = 62000
def at(ms, cmd):
    lines.append('%d %s' % (ms, cmd))
at(t, 'press START 150'); t += 6000
at(t, 'press A 150'); t += 5000
at(t, 'press DOWN 150'); t += 1300
at(t, 'press A 150'); t += 5000          # FREE PLAY
# Run with -Save work\saves\after_intro1 (as the coverage runs): with an empty user-data folder the game first asks
# "Racing game experience" and every press lands one screen off (wd_e0 / wd_e3 / wd_e6 all raced the default track,
# "b_environment" was already the loading screen). The route and timing are make_coverage_script.py's.
at(t, 'press A 150'); t += 5000          # QUICK RACE -> manufacturer select
t += 1000; at(t, 'snap a_maker'); t += 500
at(t, 'press A 150'); t += 4500          # car select
at(t, 'snap a_car'); t += 500
at(t, 'press A 150'); t += 5000          # showroom
at(t, 'snap a_showroom'); t += 500
at(t, 'press A 150'); t += 4000          # assists popup
at(t, 'press A 150'); t += 4500          # environment select
for _ in range(e):
    at(t, 'press RIGHT 150'); t += 600
t += 1000; at(t, 'snap b_environment'); t += 500
at(t, 'press A 150'); t += 4000          # track select
for _ in range(tr):
    at(t, 'press RIGHT 150'); t += 600
at(t, 'snap b_track'); t += 500
at(t, 'press A 150'); t += 26000         # GO RACE, loading
for i in range(3):
    at(t, 'snap c_prerace%d' % i); t += 2000
at(t, 'press A 150'); t += 6000          # START RACE
at(t, 'press A 150'); t += 7000
at(t, 'snap d_grid'); t += 500
at(t, 'trigger R 0.6 34000')
for i in range(8):
    t += 2500; at(t, 'snap e_chase%d' % i)
t += 500; at(t, 'press RB 200')          # bumper
t += 2500; at(t, 'snap f_bumper')
t += 500; at(t, 'press RB 200')          # hood
t += 2500; at(t, 'snap g_hood')
t += 500; at(t, 'press RB 200')          # cockpit
for i in range(3):
    t += 2000; at(t, 'snap h_cockpit%d' % i)
t += 300; at(t, 'press Y 1500'); t += 800
at(t, 'snap i_back'); t += 1500
at(t, 'press RB 200'); t += 1500         # back to the chase view
at(t, 'press BACK 150'); t += 2500       # rewind
at(t, 'snap j_rewind'); t += 3000
at(t, 'snap j_rewind2'); t += 500
at(t, 'press START 150'); t += 2500
at(t, 'snap k_pause'); t += 1000
at(t, 'quit')
name = 'tests/input/wide_e%d%s.txt' % (e, '_t%d' % tr if tr else '')
open(name, 'w').write('\n'.join(lines) + '\n')
print(name, 'ends at', t / 1000, 's')
