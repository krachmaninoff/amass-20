"""Convert the integration test's actual native framebuffer, no artwork overlays."""
from PIL import Image
from check import OUT

for name in ('patch','live','osc'):
    path=OUT/f'{name}.rgb565'
    if path.exists():
        image=Image.frombytes('RGB',(240,240),path.read_bytes(),'raw','BGR;16')
        image.save(OUT/f'{name}.png')
        image.resize((720,720),Image.Resampling.NEAREST).save(OUT/f'{name}-3x.png')
