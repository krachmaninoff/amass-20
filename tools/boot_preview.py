"""Render the real boot raster as a native contact sheet and an animated GIF."""
import ctypes as ct
from PIL import Image
from check import CORE, OUT, build
from screens import expand


def main():
    lib=ct.CDLL(str(build('boot-preview',[*CORE,'host/instrument.c'],shared=True)))
    lib.intro.restype=None
    duration=lib.intro_duration()
    step=lib.intro_interval()
    pixels=(ct.c_uint16*(240*240))()
    colors={}
    frames=[]
    sheet=Image.new('RGB',(3*240,2*240))
    for ms in range(0,duration,step):
        lib.intro(pixels,ms)
        for word in set(pixels):
            if word not in colors: colors[word]=len(colors)
        frame=Image.frombytes('P',(240,240),bytes(map(colors.__getitem__,pixels)))
        frame.putpalette([v for word in colors for v in expand(word)])
        frames.append(frame)
    for i,ms in enumerate((0,160,320,480,576,832)):
        sheet.paste(frames[ms//step].convert('RGB'),(240*(i%3),240*(i//3)))
    sheet.save(OUT/'boot-frames.png')
    # GIF uses hundredths of a second; round absolute deadlines, not intervals.
    ends=[0]+[round(min(duration,(i+1)*step)/10)*10 for i in range(len(frames))]
    for f in frames: f.putpalette(frames[-1].getpalette())
    frames[0].save(OUT/'AMASS-20-boot.gif',save_all=True,append_images=frames[1:],
                   duration=[b-a for a,b in zip(ends,ends[1:])],loop=0,optimize=False)
    print(f'{len(frames)} native frames, {len(colors)} colors, {duration} ms: build/AMASS-20-boot.gif')


if __name__=='__main__': main()
