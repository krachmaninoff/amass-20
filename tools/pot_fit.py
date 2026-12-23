"""Fit paired up/down MS-20 dial measurements; emit a reviewable C table."""
import argparse
import csv
import math
from pathlib import Path
import struct

MODELS = {'early': 'PANEL_LOADED', 'late': 'PANEL_BUFFERED'}
CUTOFF = {'HP_FREQ', 'LP_FREQ'}
RANGES = {k: (0, 1) for k in ('WIDTH MIX1 MIX2 PITCH_MG PITCH_EG HP_MG HP_EG LP_MG LP_EG '
                               'SUSTAIN SHAPE THRESHOLD HP_PEAK LP_PEAK').split()}
RANGES.update({k: (0, 10) for k in 'GLIDE DELAY ATTACK1 RELEASE1 ATTACK2 DECAY RELEASE2'.split()})
RANGES.update(INTERVAL=(-12,12), CENTS=(-100,100), EXTEND=(0,20), MG_HZ=(.1,20), ESP_GAIN=(0,32),
              LOW_CUT=(50,2500), HIGH_CUT=(100,5000), CV_ADJUST=(.5,2), HP_FREQ=(50,15000), LP_FREQ=(50,15000))


def f32(x):
    return struct.unpack('<f',struct.pack('<f',x))[0]


def fit(stream):
    reader=csv.reader(stream)
    if next(reader,None)!=['model','control','mark','up','down']:
        raise ValueError('expected model,control,mark,up,down')
    groups={}
    for model,key,where,up,down in reader:
        if model not in MODELS or key not in RANGES:
            raise ValueError(f'line {reader.line_num}: unknown revision or continuous control')
        pos=float(where)*2
        points=groups.setdefault((model,key),{})
        if not (0<=pos<=20 and pos.is_integer()) or pos in points:
            raise ValueError(f'line {reader.line_num}: invalid or duplicate half mark')
        pair=float(up),float(down)
        lo,hi=RANGES[key]
        if not all(lo<=x<=hi for x in pair):
            raise ValueError(f'line {reader.line_num}: outside the stored sound range')
        points[int(pos)]=pair
    if not groups:
        raise ValueError('empty profile')
    lines=[]
    report=[]
    for (model,key),points in sorted(groups.items()):
        lo,hi=RANGES[key]
        if len(points)!=21:
            raise ValueError(f'{model} {key}: supply all half marks 0..10')
        knots=[f32(sum(points[i])*.5) for i in range(0,21,2)]
        if knots[0]!=f32(lo) or knots[-1]!=f32(hi) or any(b<=a for a,b in zip(knots,knots[1:])):
            raise ValueError(f'{key}: expected strictly increasing knots with full endpoints')
        if key in CUTOFF and knots[5]!=500:
            raise ValueError(f'{key}: normalize the service midpoint to 500 Hz first')
        if key in ('CENTS','INTERVAL') and knots[5]!=0:
            raise ValueError(f'{key}: retain the unison centre')
        def distance(a,b):
            return abs(1200*math.log2(a/b)) if key in CUTOFF else 100*abs(a-b)/(hi-lo)
        errors=[]
        for i,(a,b) in enumerate(zip(knots,knots[1:])):
            predicted=math.sqrt(a*b) if key in CUTOFF else (a+b)/2
            errors.extend(distance(predicted,v) for v in points[2*i+1])
        hysteresis=max(distance(*pair) for pair in points.values())
        limit=15 if key in CUTOFF else 2
        if max(errors)>limit or hysteresis>limit:
            raise ValueError(f'{model} {key}: held-out error {max(errors):.4f}, hysteresis {hysteresis:.4f}, limit {limit}')
        unit='cents' if key in CUTOFF else '% span'
        report.append(f'{model} {key}: max held-out {max(errors):.4f}, hysteresis {hysteresis:.4f} {unit}')
        lines.append('{'+MODELS[model]+','+key+',{'+','.join(f'{v:.9e}f' for v in knots)+'}},')
    return '\n'.join(lines)+'\n',report


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    action=parser.add_mutually_exclusive_group(required=True)
    action.add_argument('csv',type=Path,nargs='?')
    action.add_argument('--template',action='store_true')
    args=parser.parse_args()
    if args.template:
        out=Path(__file__).resolve().parents[1]/'build/AMASS-20-pot-readings.csv'
        out.parent.mkdir(exist_ok=True)
        with out.open('x',encoding='ascii',newline='') as f:
            rows=csv.writer(f)
            rows.writerow(['model','control','mark','up','down'])
            for model in MODELS:
                for key in ('HP_FREQ','LP_FREQ','HP_PEAK','LP_PEAK','MIX1','MIX2','WIDTH','INTERVAL','CENTS'):
                    for mark in range(21): rows.writerow([model,key,mark/2,'',''])
        print(out)
        raise SystemExit(0)
    with args.csv.open(encoding='utf-8-sig',newline='') as stream:
        table,results=fit(stream)
    print(*results,sep='\n')
    out=Path(__file__).resolve().parents[1]/'build/pot_samples.h'
    out.parent.mkdir(exist_ok=True)
    with out.open('x',encoding='ascii',newline='\n') as f:
        f.write(table)
    print('Review before adopting in src/pot_samples.h:',out)
