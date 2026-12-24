"""Bake Stage Studio's portable player sheet and backdrop from the editor scene."""
import argparse
import base64
from pathlib import Path
import subprocess
import tempfile

from playwright.sync_api import sync_playwright

here = Path(__file__).resolve().parent
root = here.parents[1]
args = argparse.ArgumentParser()
args.add_argument("exporter", type=Path, help="Built export_cinema executable")
args.add_argument("--browser")
args.add_argument("--output", type=Path, default=root / "WindowsNext/Source/Editor/resources")
options = args.parse_args()
with tempfile.TemporaryDirectory() as folder:
    mesh = Path(folder) / "stage.bin"
    subprocess.run([options.exporter.resolve(), mesh, "--stage"], check=True)
    data = base64.b64encode(mesh.read_bytes()).decode()

with sync_playwright() as engine:
    browser = engine.chromium.launch(executable_path=options.browser, headless=True,
                                     args=["--enable-unsafe-swiftshader"])
    page = browser.new_page()
    page.set_content('<canvas width="256" height="256"></canvas>')
    source = (here / "render.js").read_text().replace("export function", "function")
    shader = (root / "integrations/VideoGeneration/cinema.glsl").read_text()
    images = page.evaluate("([data, shader]) => {" + source + """
      const scene=parseScene(Uint8Array.from(atob(data),c=>c.charCodeAt(0)).buffer);
      const canvas=document.querySelector('canvas');
      const gl=canvas.getContext('webgl2',{preserveDrawingBuffer:true,antialias:true});
      const r=renderer(gl,scene,shader);
      const sheet=document.createElement('canvas'), ctx=sheet.getContext('2d');
      sheet.width=7*256;sheet.height=3*256;
      const draw=r.prepare(256,256,true,'actor');
      const frames=[scene.long[1],...scene.short.slice(0,20)];
      frames.forEach((frame,i)=>{
        draw(frame);
        const x=i%7*256,y=Math.floor(i/7)*256;
        ctx.drawImage(canvas,x,y);
        const pixels=ctx.getImageData(x,y,256,256).data;
        let count=0;
        for(let j=0;j<65536;j++) if(pixels[4*j+3]>0){
          if(j%256===0 || j%256===255 || j<256 || j>=255*256)
            throw Error('Clipped player at frame '+i);
          count++;
        }
        if(count<5000) throw Error('Empty player at frame '+i);
      });
      r.prepare(1920,1080,true,'land')({...scene.long[0],travel:-1000});
      const sky=canvas.toDataURL('image/jpeg',.93);
      r.dispose();
      return [sheet.toDataURL(),sky];
    }""", [data, shader])
    browser.close()
options.output.mkdir(parents=True, exist_ok=True)
for name, image in zip(["ember.png", "basin.jpg"], images):
    (options.output / name).write_bytes(base64.b64decode(image.split(",")[1]))
