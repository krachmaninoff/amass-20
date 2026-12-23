"""Compare freestanding C primitives with host reference values (Windows)."""
import ctypes as ct
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / 'tools'))
sys.dont_write_bytecode = True
import baseline


def bits(x):
    return struct.unpack('<I', struct.pack('<f', x))[0]


def check(lib):
    for fn, lo, hi, ref, tolerance in [
            ('sinf', -math.pi, math.pi, math.sin, 3), ('cosf', -math.pi, math.pi, math.cos, 3),
            ('tanf', 0, math.pi*.4, math.tan, 4), ('logf', 1, 300, math.log, 3),
            ('sqrtf', 0, 100000, math.sqrt, 1), ('exp2f', -149, 127, math.exp2, 2),
            ('floorf', -20000, 20000, math.floor, 0),
            ('roundf', -500, 500, lambda x: math.copysign(math.floor(abs(x)+.5), x), 0)]:
        op = getattr(lib, 'test_' + fn)
        op.restype, op.argtypes = ct.c_float, [ct.c_float]
        worst = 0
        for i in range(65537):
            x = ct.c_float(lo+(hi-lo)*i/65536).value
            y, expected = op(x), ref(x)
            error = abs(bits(y)-bits(expected)) if y != expected else 0
            if error > tolerance:
                raise ValueError((fn, x, y, expected, error))
            worst = max(worst, error)
        print(fn, 'max ULP', worst)
    fmt = lib.test_format
    fmt.argtypes = [ct.c_char_p, ct.c_size_t, ct.c_int, ct.c_float]
    for i in range(-12800, 12801):
        x = ct.c_float(i/128).value
        for k, expected in enumerate([f'{x:.2f} ST', f'{x:.0f} HZ', f'{x:.1f}%', f'{x:.0f} MS', 'NOISE']):
            cap = i % 13
            buf = ct.create_string_buffer(b'!'*14)
            n = fmt(buf, cap, k, x)
            if n != len(expected) or (cap and buf.value != expected[:cap-1].encode()) or buf[cap]!=b'!':
                raise ValueError((x, expected, buf.raw, n, cap))
    print('readouts: 128005 cases passed')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='firmware-test-', dir=baseline.BUILD) as tmp:
        work = Path(tmp)
        env = baseline.windows_env(work, False)
        dll = work / 'runtime.dll'
        source = work / 'test.c'
        source.write_text(r'''
#include "numeric.c"
#include "readout.c"
#define TEST(f) __declspec(dllexport) float test_##f(float x){return f(x);}
TEST(sinf) TEST(cosf) TEST(tanf) TEST(logf) TEST(sqrtf) TEST(exp2f) TEST(floorf) TEST(roundf)
__declspec(dllexport) int test_format(char *d,size_t n,int k,float x) {
    switch(k) {
    case 0: return snprintf(d,n,"%.2f %s",x,"ST");
    case 1: return snprintf(d,n,"%.0f %s",x,"HZ");
    case 2: return snprintf(d,n,"%.1f%%",x);
    case 3: return snprintf(d,n,"%.0f MS",x);
    default: return snprintf(d,n,"%s","NOISE");
    }
}
''')
        subprocess.run([work/'ziglang/zig.exe', 'cc', '-shared', '-std=c11', '-O2', '-fno-builtin',
                        '-ffp-contract=off', '-fno-fast-math', '-I', HERE, source, '-o', dll],
                       env=env, cwd=work, check=True)
        # A separate process releases the loaded DLL before temporary cleanup.
        subprocess.run([sys.executable, '-B', '-c', 'from check import *; check(ct.CDLL(sys.argv[1]))', dll],
                       cwd=HERE, check=True)
