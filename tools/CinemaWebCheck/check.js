import {parseScene, renderer, classify} from './render.js';

const $=id=>document.getElementById(id);
const sizes=[[1920,1080],[2560,1440],[3840,2160],[7680,4320]];
const labels=['1080p','1440p','4K','8K'];
let cancel=false, url;
const downloads=[];
const codecs={avc:'H.264',vp9:'VP9',av1:'AV1',hevc:'HEVC'};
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
    state.className=['Rendered','Verified'].includes(r.state)?'pass':r.error?'fail':'';
    if(r.error||r.ms) {
      const note=document.createElement('small');
      note.textContent=r.error||(r.ms/1000).toFixed(2)+' s';
      state.appendChild(note);
    }
    if(r.codec){
      const detail=document.createElement('small');
      detail.textContent=codecs[r.codec]+' · '+r.preference+(r.retried?' retry':' requested');
      state.appendChild(detail);
      if(r.decoded){
        const count=document.createElement('small');
        count.textContent=r.decoded+' decoded';
        frames.appendChild(count);
      }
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
  if(/^(WebCodecs unavailable|No compatible MP4 encoder|Empty MP4|MP4 (format|duration|timing|frame count) mismatch|Blank or repeated MP4 frame)$/.test(msg))return msg;
  return 'Could not run scene';
}

$('stop').onclick=()=>{cancel=true;$('stop').disabled=true;};
// Retry only media failures. A GL error must remain visible on the first attempt.
async function movieStep(action){
  try{return await action();}
  catch(error){throw new MovieError(error.message,{cause:error});}
}
class MovieError extends Error {}

async function renderClip(engine,clip,indices,row,report,startMovie,software=false){
  let movie;
  try{
    const frame=engine.prepare(row.w,row.h,!!startMovie);
    if(startMovie)movie=await movieStep(()=>startMovie($('view'),row,software));
    const seen=new Set();
    for(const index of indices){
      await new Promise(resolve=>requestAnimationFrame(resolve));
      if(cancel)return;
      const hash=frame(clip[index]);
      if(seen.has(hash))throw Error('Repeated frame');
      seen.add(hash);
      $('cover').hidden=true;
      if(movie)await movieStep(()=>movie.add(row.frames));
      row.frames++;
      draw(report);
    }
    if(movie){
      row.state='Decoding';draw(report);
      const file=await movieStep(()=>movie.finish(()=>cancel));
      if(cancel)return;
      const link=document.createElement('a');
      link.href=URL.createObjectURL(file);
      downloads.push(link.href);
      link.download='Cinema-'+row.h+'p.mp4';
      link.textContent='Save '+labels[report.rows.indexOf(row)]+' · '+codecs[row.codec];
      $('films').appendChild(link);
    }
  }finally{
    engine.release();
    if(movie)await movie.cancel();
  }
}

$('run').onclick=()=>run(false);
$('mp4').onclick=()=>run(true);
async function run(exporting){
  const quick=$('quick').checked;
  const report={
    id:Array.from(crypto.getRandomValues(new Uint8Array(16)),b=>b.toString(16).padStart(2,'0')).join(''),
    kind:exporting?'webgl2-mp4':'webgl2',phase:'running',renderer:'Unavailable',device:'Unconfirmed',quick,
    rows:sizes.map(([w,h],i)=>({w,h,target:quick?3:i===3?24:216,frames:0,state:'Waiting',error:'',ms:0}))
  };
  for(const link of downloads)URL.revokeObjectURL(link);
  downloads.length=0;
  $('films').replaceChildren();
  if(exporting)for(const row of report.rows)
    Object.assign(row,{codec:'',preference:'',bytes:0,decoded:0,retried:false});
  cancel=false;
  $('run').disabled=$('mp4').disabled=$('quick').disabled=$('share').disabled=true;
  $('stop').disabled=false;
  $('out').hidden=true;
  $('still').hidden=true;$('view').hidden=false;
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
    let startMovie;
    if(exporting){
      if(!globalThis.VideoEncoder||!globalThis.VideoDecoder)throw Error('WebCodecs unavailable');
      startMovie=(await import('./mp4.js')).startMovie;
    }
    engine=renderer(gl,scene,source);
    for(const [i,row] of report.rows.entries()){
      if(cancel)break;
      const clip=i===3?scene.short:scene.long;
      const frames=quick?(i===3?[3,11,19]:[36,96,168]):[...clip.keys()];
      row.state='Rendering';
      draw(report);
      $('message').textContent='Rendering '+labels[i]+'. Keep this tab visible.';
      const start=performance.now();
      try{
        try{
          await renderClip(engine,clip,frames,row,report,startMovie);
        }catch(e){
          if(cancel||row.preference!=='hardware'||!(e instanceof MovieError))throw e;
          Object.assign(row,{frames:0,decoded:0,codec:'',preference:'',state:'Retrying',retried:true});
          draw(report);
          await renderClip(engine,clip,frames,row,report,startMovie,true);
        }
        row.state=cancel?'Stopped':exporting?'Verified':'Rendered';
      }catch(e){
        row.error=describe(e);
        if(e instanceof MovieError&&row.error==='Could not run scene')
          row.error=row.state==='Decoding'?'MP4 decode failed':'MP4 encoding failed';
        row.state='Failed';
      }finally{
        row.ms=Math.round(performance.now()-start);
        draw(report);
      }
      await send(report);
    }
  }catch(e){
    const error=describe(e);
    $('gpu').textContent=report.device+' · '+report.renderer;
    for(const row of report.rows)if(row.state==='Waiting'){row.state='Failed';row.error=error;}
  }finally{
    engine?.dispose();
    if(exporting){
      // Release the large WebGL drawing buffer while keeping the final preview.
      const still=$('still');
      const ctx=downloads.length?still.getContext('2d'):null;
      still.hidden=true;
      if(ctx){
        try{
          ctx.drawImage($('view'),0,0,still.width,still.height);
          still.hidden=false;
        }catch(error){console.warn(error);}
      }
      $('view').hidden=!still.hidden;
      $('view').width=480;$('view').height=270;
      $('cover').hidden=!still.hidden;
    }
    for(const row of report.rows)if(row.state==='Waiting')row.state='Skipped';
    report.phase=cancel?'stopped':'finished';
    draw(report);
    const count=report.rows.filter(r=>r.state===(exporting?'Verified':'Rendered')).length;
    $('message').textContent=(cancel?'Stopped. ':'')+count+(exporting?' of 4 MP4 files verified. ':' of 4 resolutions rendered. ')+
      (report.device==='Hardware reported'?'The browser reports a GPU.':'Physical GPU rendering is unconfirmed.')+
      (exporting?' Encoding preferences are requests only.':' This is a browser graphics test only.');
    if(url)URL.revokeObjectURL(url);
    url=URL.createObjectURL(new Blob([JSON.stringify(report,null,2)],{type:'application/json'}));
    $('download').href=url;
    $('out').hidden=false;
    $('stop').disabled=true;
    await send(report);
    $('run').disabled=$('mp4').disabled=$('quick').disabled=$('share').disabled=false;
  }
}
