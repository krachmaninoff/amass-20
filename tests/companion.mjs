import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {Script} from 'node:vm';

const html=readFileSync(new URL('../build/AMASS-20.html',import.meta.url),'utf8');
const code=Buffer.from(html.match(/application\/octet-stream">([^<]+)/)[1],'base64');
assert.deepEqual(code,readFileSync(new URL('../build/amass20.wasm',import.meta.url)));
const mod=await WebAssembly.compile(code);
console.log('WASM imports',WebAssembly.Module.imports(mod));
const w=new WebAssembly.Instance(mod,{}).exports;
w._initialize?.();
w.web_init(44100);
const bytes=(addr,n)=>new Uint8Array(w.memory.buffer,addr,n);
assert.equal(w.desk_bytes(),2956);
assert.equal(w.web_audio(2049),0);
const user=w.web_factories();assert.equal(user,63);
for(let i=0;i<user;i++) {
    assert(w.web_load(i));assert.equal(w.current_rack(),i<48?0:i-47);
}
assert(!w.web_load(user));
assert(w.web_load(7));
assert.equal(w.web_from(6),25);
w.note(0,60);
let energy=0;
for(let i=0;i<20;i++) for(const s of new Int16Array(w.memory.buffer,w.web_audio(512),512)) energy+=s*s;
assert(energy>1e8);
w.note(0,-1);
assert.equal(w.web_pair(24,6),2);
assert.equal(w.web_from(6),25);
w.action(0);
assert.equal(w.web_from(6),24);
for(let i=0;i<10;i++) {
    w.web_page(i);
    assert(new Set(bytes(w.web_view(),115200)).size>8);
    for(let k=0;k<4;k++) assert(w.web_knob(k,0) && w.web_knob(k,1));
}
bytes(w.web_title(),5).set(Buffer.from('Glass'));
assert(!w.web_save(16,5));
assert(!w.web_save(0,16));
assert(w.web_save(0,5));
assert(w.web_backup());
const bank=bytes(w.web_bytes(),2956).slice();
bytes(w.web_bytes(),2956)[81]^=1;
assert(!w.web_restore(2956));
assert(w.web_load(user));
w.web_init(48000);
assert(!w.web_load(user));
bytes(w.web_bytes(),2956).set(bank);
assert(!w.web_restore(2955) && !w.web_restore(2957));
assert(w.web_restore(2956));
assert(w.web_load(user) && w.web_from(6)===24);
assert(w.web_backup());
assert.deepEqual(bytes(w.web_bytes(),2956),bank);
assert.equal(w.web_patch(0),168);
const single=bytes(w.web_bytes(),168).slice();
w.web_pull(6);assert.equal(w.web_from(6),24);assert.equal(w.web_confirm(),-2);
w.action(2);assert.equal(w.web_from(6),24);
w.web_pull(6);w.action(0);
assert.equal(w.web_from(6),0);
bytes(w.web_bytes(),168)[12]^=1;
assert(!w.web_patch(168) && !w.web_from(6));
bytes(w.web_bytes(),168).set(single);
assert(w.web_patch(168) && w.web_from(6)===24);
assert.equal(w.web_midi(0x90,60,55,-1),1);
assert.equal(w.web_midi(0xb0,16,90,2),3);
assert.equal(w.web_midi(0xb0,16,127,-1),4);
assert.equal(w.web_midi(0x90,60,0,-1),2);
assert.equal(w.web_midi(0xb0,16,128,-1),0);
assert.equal(w.web_patch(0),168);
assert.equal(new DataView(w.memory.buffer,w.web_bytes()+5+34*4,4).getFloat32(0,true),15000);
function renderColor(enabled){
    w.web_init(48000);
    assert(w.web_load(4));
    assert(!w.analog_settings(-1,20,20,0));
    if(enabled) assert(w.analog_settings(65,40,55,1));
    assert.equal(w.analog_status(),enabled?3:0);
    assert(!w.desk_dirty());
    w.note(0,57);
    const audio=new Int16Array(w.memory.buffer,w.web_audio(2048),2048).slice();
    const model=w.web_model();w.action(7);assert.equal(w.web_model(),1-model);
    return audio;
}
assert.notDeepEqual(renderColor(true),renderColor(false));
w.web_init(44100);
w.desk_open(0);
w.desk_browse(7);
assert.equal(w.web_accept(),1);
assert.equal(w.web_index(),7);
assert.equal(w.web_focus(),3);
const snapshot=()=>bytes(w.web_view(),240*240*2).slice();
const grid=snapshot();
assert.equal(w.web_mode(1),1);
const probe=snapshot();
assert.notDeepEqual(grid,probe);
assert.equal(w.web_mode(1),2);
assert.notDeepEqual(probe,snapshot());
w.web_pull(3);w.action(0);w.web_pull(6);w.action(0);
w.action(3);w.action(3);
assert.equal(w.web_from(3),25);assert.equal(w.web_from(6),25);
w.action(12);assert.equal(w.web_from(3),0);
w.desk_open(0);w.desk_filter(1);w.desk_browse(29);
assert.equal(w.web_accept(),0);
assert.equal(w.web_accept(),1);
assert.equal(w.web_index(),36);
w.web_init(44100);
assert.equal(w.current_rack(),0);
assert(w.web_load(7));
w.desk_open(0);w.desk_filter(2);assert.equal(w.web_index(),7);
w.desk_browse(41);assert.equal(w.web_index(),48);
w.desk_tab();assert(w.desk_synths());w.desk_browse(1);
assert.equal(w.web_accept(),3);assert.equal(w.current_rack(),2);
assert.equal(w.web_index(),7);assert.equal(w.web_from(3),25);
assert(w.web_load(7));
w.web_pull(3);w.action(0);
const exportBytes=()=>bytes(w.web_bytes(),w.web_patch(0)).slice();
const program=exportBytes(),afterPull=snapshot();
// The patch file has no undo history. Compare screens with equivalent history.
assert(w.web_patch(168));assert.equal(w.point(178,36),3);
const classic=snapshot();
assert.notDeepEqual(classic,afterPull);
const labels=new Set(), graphics=new Set();
for(let id=0;id<16;id++){
    assert(w.choose_rack(id));
    assert.equal(w.current_rack(),id);
    assert.equal(w.web_index(),7);
    assert(w.desk_dirty());
    const saved=exportBytes();
    assert.deepEqual(saved.slice(5,164),program.slice(5,164));
    assert(w.choose_rack(0));bytes(w.web_bytes(),168).set(saved);
    assert(w.web_patch(168));assert.equal(w.current_rack(),id);
    // Locate FREQ by wire ID in the current drawing, not the MS-20 coordinate.
    let found=false;
    for(let y=21;y<204&&!found;y+=12)for(let x=10;x<240;x+=16){
        if(w.point(x,y)===3){found=true;break}
    }
    assert(found && w.web_focus()===3);
    const start=w.web_tag(26), title=bytes(start,8);
    labels.add(new TextDecoder().decode(title.subarray(0,title.indexOf(0))));
    graphics.add(Buffer.from(snapshot()).toString('base64'));
}
assert.equal(graphics.size,16);
assert.equal(labels.size,16);
assert(!w.choose_rack(16));
assert(w.choose_rack(0));assert.deepEqual(snapshot(),classic);
assert(w.web_load(7));w.web_pull(3);w.action(0);assert(w.choose_rack(1));
w.action(3);assert.equal(w.web_from(3),25);
bytes(w.web_title(),5).set(Buffer.from('Glass'));assert(w.web_save(0,5));
assert(w.web_load(7));assert.equal(w.current_rack(),0);
assert(w.web_load(user));assert.equal(w.current_rack(),1);
assert(w.choose_rack(2));assert(w.web_save(0,5));assert(w.web_backup());
const alternateBank=bytes(w.web_bytes(),2956).slice();w.web_init(44100);
bytes(w.web_bytes(),2956).set(alternateBank);assert(w.web_restore(2956));
assert(w.web_load(user));assert.equal(w.current_rack(),2);
assert(w.web_load(4));assert.equal(w.current_rack(),0);
w.desk_open(0);assert(!w.choose_rack(3));w.desk_cancel();
w.action(0);assert(!w.choose_rack(3));w.action(2);
for (const [,script] of html.matchAll(/<script>([\s\S]*?)<\/script>/g)) new Script(script);
if (process.argv.includes('--calibration')) {
    w.web_init(48000); // Match the rate used by the zero-crossing measurement below.
    const probes=readFileSync(new URL('../build/AMASS-20-calibration.am20bank',import.meta.url));
    assert.equal(probes.length,w.desk_bytes());
    bytes(w.web_bytes(),probes.length).set(probes);
    assert(w.web_restore(probes.length));
    for(let i=0;i<16;++i){
        assert(w.web_load(user+i));
        w.note(0,60);
        const samples=[];
        for(let j=0;j<96;++j){
            const a=new Int16Array(w.memory.buffer,w.web_audio(1024),1024);
            if(j>=48)samples.push(...a);
        }
        assert(samples.some(x=>Math.abs(x)>100));
        if(i%8>=6 || i%8<2){
            const edges=[];
            for(let j=1;j<samples.length;j++) if(samples[j-1]<0&&samples[j]>=0) edges.push(j);
            const hz=(edges.length-1)*48000/(edges.at(-1)-edges[0]);
            const target=i%8>=6?500:261.625565;
            assert(Math.abs(1200*Math.log2(hz/target))<.1);
        }
        w.note(0,-1);
    }
    console.log('Calibration bank: all 16 slots audible, both 8-foot C4s and both 500 Hz filters within 0.1 cent in WASM');
}
console.log('Shared WASM synth, ten views, 63 programs, rack recall, guarded rewiring and bank recovery passed');
