// Offline compatibility check using only M-Flasher's pure format and planning
// modules. Never opens a device or imports the USB/MIDI transport.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {readFileSync} from 'node:fs';
import {createHash} from 'node:crypto';
import {resolve,dirname} from 'node:path';
import {pathToFileURL} from 'node:url';

const [, , candidate, checkout] = process.argv;
if (!candidate || !checkout) throw Error('usage: node tests/mflasher.mjs <candidate.fwsc> <m-flasher checkout>');
const git = (...args) => execFileSync('git',['-C',checkout,...args],{encoding:'utf8'}).trim();
assert.equal(git('rev-parse','HEAD'),'018e3de02f7395f576a5b49f183102e045d09535');
assert.equal(git('status','--porcelain','--','web/lib'),'');
const mod = name => import(pathToFileURL(resolve(checkout,'web/lib',name+'.js')).href);
const {packageFlash,parsePackage,FLASH_SIZE,BOOT_AREA,appFilesStatus,AppStatus} = await mod('formats');
const {planFirmware,FM1,CHIP_KEY} = await mod('unit');
const raw = new Uint8Array(readFileSync(candidate));
const manifest = JSON.parse(readFileSync(resolve(dirname(candidate),'manifest.json'),'utf8'));
assert.equal(createHash('sha256').update(raw).digest('hex'),manifest.package_sha256);
const pkg=parsePackage(raw);
assert.equal(pkg.identity, 'FM-1_43000');
assert.equal(pkg.model,'FM-1');
assert.equal(pkg.resources.length,0);
const image=packageFlash(pkg);
assert.equal(image.length,0x93000);
assert.equal(BOOT_AREA,0x4000);
// A synthetic valid source layout with differing app bytes and nonblank
// protected areas. Never use a user's flash backup as a fixture.
const flash=new Uint8Array(FLASH_SIZE).fill(0xff);
flash.set(image);
flash.fill(0x5a,0,BOOT_AREA);
flash.fill(0xc3,image.length);
flash[0x4120]^=1;
flash[0x92fff]^=1;
const session={key:CHIP_KEY,flash,analysis:{board:FM1, firmwareModels:['FM-1']}};
const plan=planFirmware(session,raw);
assert.deepEqual(plan.sectors,[0x4000,0x92000]);
assert.deepEqual(plan.target.slice(0,BOOT_AREA),flash.slice(0,BOOT_AREA));
assert.deepEqual(plan.target.slice(image.length),flash.slice(image.length));
assert.deepEqual(plan.target.slice(BOOT_AREA,image.length),image.slice(BOOT_AREA));
assert.equal(appFilesStatus(plan.target,CHIP_KEY),AppStatus.OK);
assert.equal(planFirmware({...session,flash:plan.target},raw).sectors.length,0);
const bad=raw.slice(); bad[0x5000]^=1;
assert.throws(()=>planFirmware(session,bad),/CRC/);
console.log('M-Flasher offline planner:',plan.notes.join(' '),'Application CRC OK; protected bytes unchanged.');
