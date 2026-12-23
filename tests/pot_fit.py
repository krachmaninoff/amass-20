"""Exercise the complete CSV -> candidate header -> native control path."""
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import check
from pot_fit import fit


def sample():
    rows=['model,control,mark,up,down']
    for name in ('WIDTH','HP_FREQ'):
        for i in range(21):
            x=i/20
            v=x*x if name=='WIDTH' else 50*10**(2*x) if x<=.5 else 500*30**(2*x-1)
            rows.append(f'early,{name},{i/2},{v},{v}')
    return '\n'.join(rows)+'\n'


class Fit(unittest.TestCase):
    def test_invalid(self):
        s=sample()
        for rows in [s+s.splitlines()[1],s.replace('early','unknown'),s.replace('WIDTH','MODEL'),
                     s.replace('0.25,0.25','nan,0.25'),s.replace('0.25,0.25','0.1,0.1'),
                     s.replace('0.25,0.25','0.25,0.3'),s.replace('500.0,500.0','501,501'),
                     '\n'.join(s.splitlines()[:-1])]:
            with self.assertRaises(ValueError): fit(io.StringIO(rows))

    def test_compile(self):
        table,reports=fit(io.StringIO(sample()))
        self.assertEqual(len(reports),2)
        check.OUT.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=check.OUT) as tmp:
            (Path(tmp)/'pot_samples.h').write_text(table,encoding='ascii')
            # Use an isolated source export; no modification to the shipped table.
            source=(check.ROOT/'src/controls.c').read_text(encoding='utf8')
            test=Path(tmp)/'controls.c'
            test.write_text(source.replace('<pot_samples.h>','"pot_samples.h"'),encoding='utf8')
            binary=check.build('check_pots',['tests/pots.c',str(test),*[s for s in check.CORE if s!='src/controls.c']])
            subprocess.run([binary],check=True)


if __name__=='__main__': unittest.main()
