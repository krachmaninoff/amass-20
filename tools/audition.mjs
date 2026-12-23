/* Render held-note A/B comparisons through the actual offline C/WASM voice.
   Preserve relative level inside each clip; match RMS across each pair. */
import {readFileSync,writeFileSync} from 'node:fs';
import assert from 'node:assert/strict';

const root=new URL('../build/',import.meta.url);
const wasm=readFileSync(new URL('amass20.wasm',root));
const {instance}=await WebAssembly.instantiate(wasm,{});
const w=instance.exports;
w._initialize?.();
const rate=48000,block=480;
const examples=[
    ['Twin Tide / drift',2,5,0,0,100],
    ['Tin Orbit / ring width',4,4,100,0,0],
    ['Junction Box / early drive',27,3,0,80,0],
    ['Junction Box / late drive',27,3,0,80,0],
    ['Glass Dice / all controls',7,4,65,40,55],
];

function render(i,active){
    const [,id,seconds,shape,drive,drift]=examples[i];
    w.web_init(rate);
    assert(w.web_load(id));
    if((i===2||i===3)&&w.web_model()!==i-2) w.action(7);
    if(active) assert(w.analog_settings(shape,drive,drift,0));
    if(i===1) w.web_page(2);
    w.note(0,i===2||i===3?45:57);
    const samples=new Float64Array(seconds*rate);
    let power=0,peak=0;
    for(let n=0;n<samples.length;n+=block){
        if(i===1 && n%2400===0) w.turn(3,n<rate*2?1:-1,0);
        if(n===samples.length-rate/4) w.note(0,-1);
        const view=new Int16Array(w.memory.buffer,w.web_audio(block),block);
        for(let j=0;j<view.length;j++){
            const pos=n+j;
            const x=view[j]*Math.min(1,pos/480,(samples.length-pos-1)/480);
            samples[pos]=x;power+=x*x;peak=Math.max(peak,Math.abs(x));
        }
    }
    const rms=Math.sqrt(power/samples.length);
    assert(rms>1);
    return {samples,rms,peak};
}

const clips=[];
let elapsed=0;
for(const [i,[name,,duration]] of examples.entries()){
    const a=render(i,false),b=render(i,true);
    const level=Math.min(2600,24576*a.rms/a.peak,24576*b.rms/b.peak);
    console.log(`${elapsed.toFixed(1)} s ${name}: bypass then active, ${(20*Math.log10(level/32768)).toFixed(2)} dBFS RMS`);
    assert(a.samples.some((s,n)=>s!==b.samples[n]));
    for(const {samples,rms} of [a,b]){
        const chunk=Buffer.alloc(2*(samples.length+rate/2));
        samples.forEach((s,n)=>chunk.writeInt16LE(Math.round(s*level/rms),2*n));
        clips.push(chunk);elapsed+=duration+.5;
    }
}
const pcm=Buffer.concat(clips),header=Buffer.alloc(44);
header.write('RIFF');header.writeUInt32LE(pcm.length+36,4);header.write('WAVEfmt ',8);
header.writeUInt32LE(16,16);header.writeUInt16LE(1,20);header.writeUInt16LE(1,22);
header.writeUInt32LE(rate,24);header.writeUInt32LE(2*rate,28);header.writeUInt16LE(2,32);
header.writeUInt16LE(16,34);header.write('data',36);header.writeUInt32LE(pcm.length,40);
writeFileSync(new URL('AMASS-20-analog-AB.wav',root),Buffer.concat([header,pcm]),{flag:'wx'});
console.log(`build/AMASS-20-analog-AB.wav (${elapsed} seconds)`);
