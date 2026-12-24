"""Bake Stage Studio's portable player sheet and backdrop from the editor scene."""
import argparse
import base64
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from xml.sax.saxutils import escape

from playwright.sync_api import sync_playwright

here = Path(__file__).resolve().parent
root = here.parents[1]
args = argparse.ArgumentParser()
args.add_argument("--portrait", action="store_true", help="Bake the open-face sheet")
args.add_argument("--write", action="store_true", help="Replace the packaged art after validation")
options = args.parse_args()
resources = root / "WindowsNext/Source/Editor/resources"
build = root / "build-browser"
exporter = build / ("export_cinema.exe" if sys.platform == "win32" else "export_cinema")
if not exporter.is_file():
    exporter = build / "Release" / exporter.name
if not exporter.is_file() or not exporter.resolve().is_relative_to(root):
    args.error("Build export_cinema in build-browser first")
with tempfile.TemporaryDirectory() as folder:
    mesh = Path(folder) / "stage.bin"
    command = [exporter, mesh, "--stage"]
    maps = []
    if options.portrait:
        rcc = shutil.which("rcc")
        if not rcc:
            args.error("Add the Qt 6 resource compiler to PATH for --portrait")
        bundle = Path(folder) / "portrait.rcc"
        # Only register our own locally built asset bundle in the exporter.
        manifest = Path(folder) / "resources.qrc"
        path = escape((resources / "portrait.mesh").as_posix())
        manifest.write_text('<RCC><qresource prefix="/editor"><file alias="portrait.mesh">'
                            + path + '</file></qresource></RCC>', encoding="utf-8")
        subprocess.run([rcc, "--binary", manifest, "-o", bundle], check=True)
        command.append(bundle)
        maps = [base64.b64encode((resources / name).read_bytes()).decode()
                for name in ("skin.jpg", "skin-normal.jpg")]
    subprocess.run(command, check=True)
    data = base64.b64encode(mesh.read_bytes()).decode()

with sync_playwright() as engine:
    browser = engine.chromium.launch(executable_path=shutil.which("chromium"), headless=True,
                                     args=["--enable-unsafe-swiftshader"])
    page = browser.new_page()
    page.set_content('<canvas width="256" height="256"></canvas>')
    source = (here / "render.js").read_text().replace("export function", "function")
    shader = (root / "integrations/VideoGeneration/cinema.glsl").read_text()
    images = page.evaluate("async ([data, shader, maps]) => {" + source + """
      const scene=parseScene(Uint8Array.from(atob(data),c=>c.charCodeAt(0)).buffer);
      const canvas=document.querySelector('canvas');
      const gl=canvas.getContext('webgl2',{preserveDrawingBuffer:true,antialias:true});
      const skinMaps=await Promise.all(maps.map(async data=>{
        const image=new Image();
        image.src='data:image/jpeg;base64,'+data;
        await image.decode();
        return image;
      }));
      const r=renderer(gl,scene,shader,skinMaps);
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
    }""", [data, shader, maps])
    browser.close()
destination = resources if options.write else build / "stage-preview"
if not destination.resolve().is_relative_to(root):
    args.error("Stage output must be inside the project")
destination.mkdir(parents=True, exist_ok=True)
names = ["ember-face.png"] if options.portrait else ["ember.png", "basin.jpg"]
for name, image in zip(names, images):
    # Replace the destination entry atomically without following a file symlink.
    with tempfile.TemporaryDirectory(dir=destination) as folder:
        output = Path(folder) / name
        output.write_bytes(base64.b64decode(image.split(",")[1], validate=True))
        output.replace(destination / name)
