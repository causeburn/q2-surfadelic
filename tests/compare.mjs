// Plays the same scripted run in the mockup and in the C game and compares every second of it, then the last picture.
import fs from 'node:fs';import {execFileSync} from 'node:child_process';
import {load} from '../tools/mock.mjs';
const host=process.argv[2],out=process.argv[3]||'/tmp',png=(f,b,s)=>execFileSync('ffmpeg',['-v','error','-y','-f','rawvideo','-pix_fmt',f,'-s','375x320','-i','-',s],{input:b});
let bad=0;
for(const[spot,mode,spins,n]of[[3,0,1,700],[0,1,1,1500],[1,0,2,300],[2,0,1,900],[3,0,1,1390],[3,1,1,1900]]){
  const{s,reseed}=load();reseed(1);const m=mode?'dist':'score',R=s.newRun(m,180,false);s.R=R;R.goal=s.firstGoal(m,180);R.pb=mode?300:1500;s.gullT=3;s.clock=0;s.spot=spot;
  const f=`${out}/c${spot}${mode}${n}`,lines=execFileSync(host,['run',spot,mode,spins,n,f+'.bin']).toString().trim().split('\n');let off='';
  for(let i=1;i<=n;i++){s.step(R,s.bot(R,1/60,spins),1/60,2.2,1);s.drawScene(R,1/60,{g:true,c:0xffb05fff,b:0});
    if(i%60===0&&!off){const c=lines[i/60-1].split(' '),w=[R.gap,R.y,R.th,R.s,R.score,R.dist,R.combo];if(w.some((v,k)=>Math.abs(v-c[k+1])>.02+Math.abs(v)*1e-4))off=`at ${i}: mockup ${w.map(v=>+v.toFixed(2))} game ${c.slice(1)}`}}
  const a=Buffer.from(s.buf.buffer),b=fs.readFileSync(f+'.bin');let d=0,big=0;
  for(let i=0;i<a.length;i+=4){const e=Math.abs(a[i]-b[i+2])+Math.abs(a[i+1]-b[i+1])+Math.abs(a[i+2]-b[i]);d+=e;if(e>90)big++}
  png('rgba',a,f+'-mock.png');png('bgra',b,f+'-game.png');
  const pct=big/1200;console.log(`spot ${spot} ${m} ${n} ticks: ${off||'same run'}, state ${R.state}, ${pct.toFixed(2)}% of pixels clearly differ, mean error ${(d/360000).toFixed(2)}`);if(off)bad++}
process.exit(bad?1:0);
