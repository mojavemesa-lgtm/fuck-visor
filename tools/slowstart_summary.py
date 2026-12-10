#!/usr/bin/env python3
"""slowstart_summary.py [--all] LOG... -> one summary line for the slow-start log (format: tools/slowstart_guard.sh fmt()).
starts = lines from real start-ups (judge-only harness lines are counted apart). Test-injected slow verdicts (inj=1) are counted apart and
left out of the rate. rate = real slow detections / judged starts (judged = GOOD + SLOW + UNSURE)."""
import sys, re
# --temp [--bin DEG] [--field soc_t0_c]: also print slow rate per temperature bin (default field soc_t0_c, bins of 2 C). Lines without the field are skipped.
argv = sys.argv[1:]; opt = {'--bin': '2', '--field': 'soc_t0_c'}
for k in opt:
    if k in argv: i = argv.index(k); opt[k] = argv[i + 1]; del argv[i:i + 2]
showtemp = '--temp' in argv
args = [a for a in argv if a not in ('--all', '--temp')]; show = '--all' in argv
rows = []
for fn in args:
    for ln in open(fn, errors='replace'):
        if 'verdict=' not in ln: continue
        d = dict(kv.split('=', 1) for kv in ln.split() if '=' in kv); d['_raw'] = ln.strip(); rows.append(d)
real = [r for r in rows if 'judgeonly' not in r]; jo = [r for r in rows if 'judgeonly' in r]
def n(rs, **k): return sum(all(r.get(a) == b for a, b in k.items()) for r in rs)
def inj(r): return r.get('inj', '').startswith('1')
slow = [r for r in rows if r['verdict'] == 'SLOW' and not inj(r)]
injs = [r for r in rows if inj(r)]
judged = [r for r in rows if r['verdict'] in ('GOOD', 'SLOW', 'UNSURE') and not inj(r)]
redos = n(real, action='redo'); gave = n(real, action='GAVEUP')
rate = f"{100*len(slow)/len(judged):.0f}%" if judged else "n/a"
print(f"SLOWSTART SUMMARY: starts={len(real)} (+{len(jo)} judge-only) good={n(rows,verdict='GOOD')} slow_detections={len(slow)} redos={redos} give-ups={gave} "
      f"unsure={n(rows,verdict='UNSURE')} no-signal={n(rows,verdict='NOSIGNAL')} other={sum(r['verdict'] in ('NOFRAMES','NODATA','STARTFAIL') for r in rows)} "
      f"injected-test-slow={len(injs)} rate={rate} ({len(slow)}/{len(judged)} judged)")
for r in slow: print(f"  SLOW  {r.get('ts')} run={r.get('run')} att={r.get('attempt')} action={r.get('action')} lock%={r.get('lock')} locked/s={r.get('locked_s')} sig_db={r.get('sig_db')}")
# antenna sweep (guard v2.2): lines carry a0..a3 = lock% per antenna ANT0..ANT3 in a slow start, sig=, restore=, hold30_aN=
sw = [r for r in rows if 'a0' in r and r['verdict'] == 'SLOW']
if sw:
    def lk(r, i):
        try: return int(r.get(f'a{i}', '-').rstrip('%'))
        except ValueError: return -1
    clean = [r for r in sw if max(lk(r, i) for i in range(4)) >= 85]
    print(f"ANTSWEEP: slow starts swept={len(sw)} all-antennas-slow={len(sw)-len(clean)} one-or-more-clean={len(clean)} restore-failed={sum(r.get('restore')=='FAILED' for r in sw)}")
    for r in sw:
        print(f"  SWEEP {r.get('ts')} att={r.get('attempt')} ANT0={r.get('a0')} ANT1={r.get('a1')} ANT2={r.get('a2')} ANT3={r.get('a3')} sig={r.get('sig')} restore={r.get('restore')}"
              + ''.join(f" {k}={v}" for k, v in r.items() if k.startswith('hold30')))
for r in rows:
    if r.get('action') == 'GAVEUP': print(f"  GAVE UP {r['_raw']}")
if show:
    for r in rows:
        odd = r['verdict'] in ('UNSURE', 'NOFRAMES', 'NODATA', 'STARTFAIL') or (r['verdict'] == 'GOOD' and r.get('windows') != '1')
        if odd: print('  ODD  ', r['_raw'])

if showtemp:
    fld, bw = opt['--field'], float(opt['--bin']); bins = {}; notemp = 0
    for r in judged:
        try: t = float(r.get(fld, ''))
        except ValueError: notemp += 1; continue   # old line (no field) or unreadable ("-")
        b = bins.setdefault(int(t // bw), [0, 0]); b[0] += 1; b[1] += r['verdict'] == 'SLOW'
    print(f"SLOW RATE BY TEMPERATURE ({fld}, {bw:g} C bins; judged starts only, {notemp} judged lines without a temperature skipped)")
    if not bins: print("  no judged line carries a temperature yet")
    for k in sorted(bins):
        j, sl = bins[k]; print(f"  {k*bw:5.1f} to {(k+1)*bw:5.1f} C: judged={j:3d} slow={sl:3d} rate={100*sl/j:3.0f}%")
