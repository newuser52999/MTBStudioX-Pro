import {parseScene, renderer, classify} from './render.js';

const $=id=>document.getElementById(id);
const sizes=[[1920,1080],[2560,1440],[3840,2160],[7680,4320]];
const labels=['1080p','1440p','4K','8K'];
let cancel=false, url;
const cells=sizes.map(([w,h],i)=>{
  const row=document.createElement('div');
  row.className='row';
  const add=(tag,value)=>{
    const el=document.createElement(tag);
    el.textContent=value;
    row.appendChild(el);
    return el;
  };
  const label=add('strong',labels[i]);
  const dims=document.createElement('small');
  dims.textContent=w+' × '+h;
  label.appendChild(dims);
  const frames=add('span','—');
  const state=add('span','Waiting');
  $('rows').appendChild(row);
  return {frames,state};
});

function draw(report) {
  report.rows.forEach((r,i)=>{
    const {frames,state}=cells[i];
    frames.textContent=r.frames+' / '+r.target;
    state.textContent=r.state;
    state.className=r.state==='Rendered'?'pass':r.error?'fail':'';
    if(r.error||r.ms) {
      const note=document.createElement('small');
      note.textContent=r.error||(r.ms/1000).toFixed(2)+' s';
      state.appendChild(note);
    }
  });
}

async function send(report) {
  if ($('sharing').hidden || !$('share').checked) return;
  try {
    const res=await fetch('/api/browser',{method:'POST',redirect:'error',
      headers:{'Content-Type':'application/json','X-Cinema-Link':'1'},
      body:JSON.stringify(report),signal:AbortSignal.timeout(9000)});
    if(!res.ok || (await res.json()).received!==report.id) throw Error();
    $('receipt').textContent=report.phase==='running'?'Connected · progress shared':'Browser report received. Return to your chat for review.';
  } catch {
    $('receipt').textContent='Sharing unavailable. When the test finishes, save the browser report and attach it in your chat.';
  }
}

async function load(name) {
  const res=await fetch(name,{redirect:'error'});
  if(!res.ok) throw Error('Scene download failed');
  return res;
}
function describe(error) {
  console.error(error);
  // Keep server reports separate from browser errors containing paths or URLs.
  const msg=String(error.message);
  if(/^(WebGL 2 unavailable|Blank output|Repeated frame|Graphics context lost|Out of graphics memory|Resolution above device limit|Framebuffer unavailable|WebGL error \d+|GPU allocation failed|Scene download failed|(CAST|LAND|ACTOR) shader (link|compilation) failed)$/.test(msg))return msg;
  return 'Could not run scene';
}

$('stop').onclick=()=>{cancel=true;$('stop').disabled=true;};
$('run').onclick=async()=>{
  const quick=$('quick').checked;
  const report={
    id:Array.from(crypto.getRandomValues(new Uint8Array(16)),b=>b.toString(16).padStart(2,'0')).join(''),
    kind:'webgl2',phase:'running',renderer:'Unavailable',device:'Unconfirmed',quick,
    rows:sizes.map(([w,h],i)=>({w,h,target:quick?3:i===3?24:216,frames:0,state:'Waiting',error:'',ms:0}))
  };
  cancel=false;
  $('run').disabled=$('quick').disabled=$('share').disabled=true;
  $('stop').disabled=false;
  $('out').hidden=true;
  $('cover').hidden=false;
  $('receipt').textContent='';
  $('message').textContent='Preparing the Cinema scene…';
  draw(report);
  let engine;
  try {
    const gl=$('view').getContext('webgl2',{antialias:false,alpha:false,preserveDrawingBuffer:true,powerPreference:'high-performance'});
    if(!gl||gl.isContextLost()) throw Error('WebGL 2 unavailable');
    const ext=gl.getExtension('WEBGL_debug_renderer_info');
    report.renderer=String(gl.getParameter(ext?ext.UNMASKED_RENDERER_WEBGL:gl.RENDERER)||'Unavailable')
      .replace(/[^a-zA-Z0-9 .,()_+@#%\/-]/g,' ').slice(0,200);
    report.device=classify(report.renderer);
    $('gpu').textContent=report.device+' · '+report.renderer;
    await send(report);
    const [scene,source]=await Promise.all([
      load('scene.bin').then(r=>r.arrayBuffer()).then(parseScene),
      load('cinema.glsl').then(r=>r.text())
    ]);
    engine=renderer(gl,scene,source);
    for(const [i,row] of report.rows.entries()){
      if(cancel)break;
      const clip=i===3?scene.short:scene.long;
      const frames=quick?(i===3?[3,11,19]:[36,96,168]):clip.keys();
      row.state='Rendering';
      draw(report);
      $('message').textContent='Rendering '+labels[i]+'. Keep this tab visible.';
      const start=performance.now();
      try{
        const frame=engine.prepare(row.w,row.h);
        const seen=new Set();
        for(const index of frames){
          await new Promise(resolve=>requestAnimationFrame(resolve));
          if(cancel)break;
          const hash=frame(clip[index]);
          if(seen.has(hash)) throw Error('Repeated frame');
          seen.add(hash);
          $('cover').hidden=true;
          row.frames++;
          draw(report);
        }
        row.state=cancel?'Stopped':'Rendered';
      }catch(e){
        row.error=describe(e);row.state='Failed';
      }finally{
        row.ms=Math.round(performance.now()-start);
        engine.release();draw(report);
      }
      await send(report);
    }
  }catch(e){
    const error=describe(e);
    $('gpu').textContent=report.device+' · '+report.renderer;
    for(const row of report.rows)if(row.state==='Waiting'){row.state='Failed';row.error=error;}
  }finally{
    engine?.dispose();
    for(const row of report.rows)if(row.state==='Waiting')row.state='Skipped';
    report.phase=cancel?'stopped':'finished';
    draw(report);
    const count=report.rows.filter(r=>r.state==='Rendered').length;
    $('message').textContent=(cancel?'Stopped. ':'')+count+' of 4 resolutions rendered. '+
      (report.device==='Hardware reported'?'The browser reports a GPU.':'Physical GPU rendering is unconfirmed.')+
      ' This is a browser graphics test only.';
    if(url)URL.revokeObjectURL(url);
    url=URL.createObjectURL(new Blob([JSON.stringify(report,null,2)],{type:'application/json'}));
    $('download').href=url;
    $('out').hidden=false;
    $('stop').disabled=true;
    await send(report);
    $('run').disabled=$('quick').disabled=$('share').disabled=false;
  }
};
