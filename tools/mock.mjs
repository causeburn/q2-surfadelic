// Loads the browser mockup's own code outside a browser, so its art and physics can be reused here.
import fs from 'node:fs';
export const html=process.env.MOCKUP||new URL('mockup.html',import.meta.url).pathname;
export const load=()=>{
  const page=fs.readFileSync(html,'utf8');
  const code=page.split('<script>').pop().split('</script>')[0];
  const images={};for(const k of['wipeout','big','small'])images[k]=Buffer.from(code.match(new RegExp(k+":'data:image/png;base64,([^']+)'"))[1],'base64');
  const el=()=>new Proxy({style:{},value:'',checked:false,addEventListener(){},getContext:()=>new Proxy({createImageData:(w,h)=>({data:new Uint8ClampedArray(w*h*4)})},{get:(t,k)=>t[k]??(()=>{}),set:()=>true})},{get:(t,k)=>t[k]??''});
  const els={},$=i=>els[i]??=el();
  $('spin').value='2.2';$('carve').value='1';$('snd').value='off';$('mus').value='100';$('sea').value='60';
  // same random numbers as the C game's test build
  let seed=1;const rand=()=>(seed=(seed*16807)%2147483647)/2147483647;
  const M=Object.create(Math,Object.getOwnPropertyDescriptors(Math));M.random=rand;
  const names='buf,W,H,STREAK,LUMP,FALL,GLASS,LEVEL,SKY,DUSK,SEA,SEAD,FACES,FALLS,PSY,FOAM,F,SKIES,HZ,SH,TS,newRun,step,bot,paint,drawScene,tick,key,turn,firstGoal,surfer,bigSplash';
  const run=new Function('document','matchMedia','localStorage','Image','requestAnimationFrame','addEventListener','setInterval','window','performance','Math',
    code.replace(/window\.surf=\{.*\n/,`window.surf={${names},get R(){return R},set R(v){R=v},get scr(){return scr},set scr(v){scr=v},get clock(){return clock},set clock(v){clock=v},set spot(v){spot=v},set gullT(v){gullT=v},get look(){return look},LOGOS,set sel(v){sel=v}};\n`));
  const window={};
  run({getElementById:$,createElement:el,addEventListener(){},hidden:false},()=>({matches:false}),{getItem:()=>null,setItem(){}},class{},()=>{},()=>{},()=>{},window,{now:()=>0},M);
  return{...Object.getOwnPropertyDescriptors(window.surf)&&{s:window.surf},images,reseed:n=>seed=n};
};
