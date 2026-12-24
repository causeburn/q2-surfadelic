// Bakes the mockup's textures, skies, colours, font and lettering into assets/art.bin and src/art.h.
// Run after changing art in the mockup: node tools/bake.mjs   (needs ffmpeg for the PNGs)
import fs from 'node:fs';import {execFileSync} from 'node:child_process';
import {load} from './mock.mjs';
const root=new URL('..',import.meta.url).pathname,{s,images}=load();
const swap=c=>((c&0xff00ff00)|((c&255)<<16)|((c>>>16)&255))>>>0;// browser ABGR to the panel's ARGB
const blobs=[];let off=0,h='/* Made by tools/bake.mjs. Do not edit. */\n#ifndef ART_H\n#define ART_H\n#include <stdint.h>\nextern const uint8_t art_bin[];\n';
const add=(name,b)=>{h+=`#define ${name}_AT ${off}\n`;blobs.push(b);off+=b.length;const p=-off&3;if(p){blobs.push(Buffer.alloc(p));off+=p}};
// textures are stored column first, since the game draws the wave a column at a time
const tex=(name,f,rows)=>{const o=Buffer.alloc(65536);for(let y=0;y<256;y++)for(let x=0;x<256;x++)o[rows?y<<8|x:x<<8|y]=f(s[name.split('_')[0]][y<<8|x])&255;add(name,o)};
const u8=v=>Math.round(v*255),i8=v=>v===2?127:v===-2?-127:Math.round(v*64);
tex('STREAK',u8);tex('LUMP',u8);tex('FALL',u8);tex('GLASS',i8);tex('STREAK_ROWS',u8,1);tex('LEVEL_ROWS',i8,1);
const pal=new Map([[0,0]]);
s.SKIES.forEach((k,n)=>{const o=Buffer.alloc(s.W*s.SH);for(let y=0;y<s.SH;y++)for(let x=0;x<s.W;x++){const c=k[y*s.W+x];if(!pal.has(c))pal.set(c,pal.size);o[x*s.SH+y]=pal.get(c)}add('SKY'+n,o)});
if(pal.size>256)throw Error('too many sky colours');
const arr=(n,a)=>{h+=`static const uint32_t ${n}[${a.length}] = {${a.map(c=>'0x'+swap(c).toString(16)).join(',')}};\n`};
const arr2=(n,a)=>{h+=`static const uint32_t ${n}[${a.length}][${a[0].length}] = {${a.map(r=>'{'+r.map(c=>'0x'+swap(c).toString(16)).join(',')+'}').join(',\n')}};\n`};
for(const[name,k,w,q]of[['LOGO_BIG','big',316,99],['LOGO_SMALL','small',184,58],['WIPEOUT','wipeout',318,102]]){
  const b=execFileSync('ffmpeg',['-v','error','-i','-','-f','rawvideo','-pix_fmt','bgra','-'],{input:images[k],maxBuffer:1e8});
  if(b.length!==w*q*4)throw Error(name+' size '+b.length);
  for(let i=0;i<b.length;i+=4)b.writeUInt32LE(b[i+3]>127?(b.readUInt32LE(i)|0xff000000)>>>0:0,i);
  add(name,b);h+=`#define ${name}_W ${w}\n#define ${name}_H ${q}\n`}
h+='#ifdef ART_TABLES\n';
arr('SKYPAL',[...pal.keys()]);for(const n of['SKY','DUSK','SEA','SEAD','FOAM'])arr(n,s[n]);for(const n of['FACES','FALLS','PSY'])arr2(n,s[n]);
const f=Array.from({length:128},(_,i)=>s.F[String.fromCharCode(i)]||[0,0,0,0,0,0,0]);
h+=`static const uint8_t FONT[128][7] = {${f.map(g=>'{'+g.join(',')+'}').join(',')}};\n#endif\n#endif\n`;
fs.writeFileSync(root+'assets/art.bin',Buffer.concat(blobs));fs.writeFileSync(root+'src/art.h',h);console.log('art.bin',off,'bytes,',pal.size,'sky colours');
