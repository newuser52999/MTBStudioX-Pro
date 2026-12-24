// WebGL 2 port of cinema_renderer.cpp. Geometry, camera paths and the GLSL
// source are generated/copied from the editor when the test site is built.
export function parseScene(buffer) {
  let offset = 0;
  function take(Type, count) {
    const view = new Type(buffer, offset, count);
    offset += view.byteLength;
    return view;
  }
  const uint = () => take(Uint32Array, 1)[0];
  if (uint() !== 2) throw Error('Unsupported scene version');
  const vertices = uint(), indices = uint(), scale = take(Float32Array, 1)[0];
  const mesh = take(Float32Array, vertices * 12);
  const triangles = take(Uint32Array, indices);
  const noise = take(Uint8Array, 256 * 256);
  function clip(length) {
    if (uint() !== length) throw Error('Unexpected frame count');
    return Array.from({length}, () => ({
      eye: take(Float32Array, 3), travel: take(Float32Array, 1)[0],
      vp: take(Float32Array, 16), inverseVP: take(Float32Array, 16),
      bones: take(Float32Array, 52 * 16)
    }));
  }
  const long = clip(216), short = clip(24);
  if (offset !== buffer.byteLength) throw Error('Invalid scene size');
  return {mesh, triangles, noise, scale, long, short};
}

export function classify(name) {
  if (/swiftshader|llvmpipe|softpipe|swrast|software|basic render|warp|gdi generic/i.test(name)) return 'Software';
  if (/virtualbox|vmware|virgl|virtual gpu/i.test(name)) return 'Unconfirmed';
  return /nvidia|geforce|quadro|radeon|amd|intel|adreno|apple (m|a)\d|mali-/i.test(name) ? 'Hardware reported' : 'Unconfirmed';
}

export function renderer(gl, scene, source, skinMaps=[]) {
  const fb = gl.FRAMEBUFFER, tex = gl.TEXTURE_2D;
  const attributes = ['point','normal','color','joint','surface'];
  const objects = [];
  const own = (obj, remove) => {
    if (!obj) throw Error('GPU allocation failed');
    objects.push(() => remove.call(gl, obj));
    return obj;
  };
  function dispose() {
    gl.bindFramebuffer(fb, null);
    gl.bindVertexArray(null);
    gl.useProgram(null);
    for (const remove of objects.reverse()) remove();
    objects.length = 0;
  }
  function program(stage) {
    const p = own(gl.createProgram(), gl.deleteProgram);
    for (const [type, macro] of [[gl.VERTEX_SHADER,'VERTEX'], [gl.FRAGMENT_SHADER,'FRAGMENT']]) {
      const s = own(gl.createShader(type), gl.deleteShader);
      gl.shaderSource(s, '#version 300 es\nprecision highp float;\nprecision highp int;\n#define '+stage+'\n#define '+macro+'\n'+source);
      gl.compileShader(s);
      if (!gl.getShaderParameter(s,gl.COMPILE_STATUS)) {
        console.error(gl.getShaderInfoLog(s));
        throw Error(stage+' shader compilation failed');
      }
      gl.attachShader(p,s);
    }
    attributes.forEach((name,i) => gl.bindAttribLocation(p,i,name));
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw Error(stage+' shader link failed');
    gl.useProgram(p);
    const location = name => gl.getUniformLocation(p,name);
    const norm = Math.hypot(.89,.32,.45);
    gl.uniform3f(location('sun'),.89/norm,.32/norm,.45/norm);
    gl.uniform1f(location('scale'),scene.scale);
    gl.uniform1i(location('shade'),0);
    gl.uniform1i(location('field'),1);
    if (skinMaps.length===2) {
      gl.uniform1i(location('skinMap'),2);
      gl.uniform1i(location('skinNormal'),3);
    }
    const eye=location('eye'), travel=location('travel'), bones=location('bones[0]');
    const vp=location('vp'), inverse=location('inverseVP');
    return f => {
      gl.useProgram(p);
      gl.uniform3fv(eye,f.eye);
      gl.uniform1f(travel,f.travel);
      gl.uniformMatrix4fv(bones,false,f.bones);
      gl.uniformMatrix4fv(vp,false,f.vp);
      gl.uniformMatrix4fv(inverse,false,f.inverseVP);
    };
  }
  const w = gl.drawingBufferWidth, h = gl.drawingBufferHeight;
  const pixels = new Uint8Array(w*h*4);
  function check() {
    if (gl.isContextLost()) throw Error('Graphics context lost');
    const code = gl.getError();
    if (code !== gl.NO_ERROR) throw Error(code === gl.OUT_OF_MEMORY ? 'Out of graphics memory' : 'WebGL error '+code);
  }
  function target(width,height,depth) {
    const limit=Math.min(gl.getParameter(gl.MAX_RENDERBUFFER_SIZE),gl.getParameter(gl.MAX_TEXTURE_SIZE));
    const viewport=gl.getParameter(gl.MAX_VIEWPORT_DIMS);
    if (Math.max(width,height)>limit || width>viewport[0] || height>viewport[1]) throw Error('Resolution above device limit');
    const frame = own(gl.createFramebuffer(), gl.deleteFramebuffer);
    gl.bindFramebuffer(fb,frame);
    const color = own(gl.createTexture(),gl.deleteTexture);
    gl.bindTexture(tex,color);
    gl.texStorage2D(tex,1,gl.RGBA8,width,height);
    gl.texParameteri(tex,gl.TEXTURE_MIN_FILTER,gl.LINEAR);
    gl.texParameteri(tex,gl.TEXTURE_MAG_FILTER,gl.LINEAR);
    for (const wrap of [gl.TEXTURE_WRAP_S,gl.TEXTURE_WRAP_T]) gl.texParameteri(tex,wrap,gl.CLAMP_TO_EDGE);
    gl.framebufferTexture2D(fb,gl.COLOR_ATTACHMENT0,tex,color,0);
    if (depth) {
      const rb=own(gl.createRenderbuffer(),gl.deleteRenderbuffer);
      gl.bindRenderbuffer(gl.RENDERBUFFER,rb);
      gl.renderbufferStorage(gl.RENDERBUFFER,gl.DEPTH_COMPONENT24,width,height);
      gl.framebufferRenderbuffer(fb,gl.DEPTH_ATTACHMENT,gl.RENDERBUFFER,rb);
    }
    check();
    if (gl.checkFramebufferStatus(fb)!==gl.FRAMEBUFFER_COMPLETE) throw Error('Framebuffer unavailable');
    return {frame,color};
  }
  try {
    const cast=program('CAST'), land=program('LAND'), actor=program('ACTOR');
    const vao=own(gl.createVertexArray(),gl.deleteVertexArray);
    gl.bindVertexArray(vao);
    for (const [type,data] of [[gl.ARRAY_BUFFER,scene.mesh],[gl.ELEMENT_ARRAY_BUFFER,scene.triangles]]) {
      gl.bindBuffer(type,own(gl.createBuffer(),gl.deleteBuffer));
      gl.bufferData(type,data,gl.STATIC_DRAW);
    }
    [3,3,3,1,2].forEach((count,i) => {
      gl.enableVertexAttribArray(i);
      gl.vertexAttribPointer(i,count,gl.FLOAT,false,48,[0,12,24,36,40][i]);
    });
    skinMaps.forEach((map,i)=>{
      gl.activeTexture(gl.TEXTURE2+i);
      gl.bindTexture(tex,own(gl.createTexture(),gl.deleteTexture));
      gl.texImage2D(tex,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,map);
      gl.generateMipmap(tex);
    });
    gl.activeTexture(gl.TEXTURE0);
    const shadow=target(1024,1024,true);
    for (const filter of [gl.TEXTURE_MIN_FILTER,gl.TEXTURE_MAG_FILTER])
      gl.texParameteri(tex,filter,gl.NEAREST);
    gl.activeTexture(gl.TEXTURE1);
    gl.bindTexture(tex,own(gl.createTexture(),gl.deleteTexture));
    gl.texImage2D(tex,0,gl.R8,256,256,0,gl.RED,gl.UNSIGNED_BYTE,scene.noise);
    gl.texParameteri(tex,gl.TEXTURE_MIN_FILTER,gl.LINEAR_MIPMAP_LINEAR);
    gl.generateMipmap(tex);
    skinMaps.forEach((map,i)=>{
      gl.activeTexture(gl.TEXTURE2+i);
      gl.bindTexture(tex,own(gl.createTexture(),gl.deleteTexture));
      gl.texImage2D(tex,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,map);
      gl.generateMipmap(tex);
    });
    gl.activeTexture(gl.TEXTURE0);
    const draw = () => gl.drawElements(gl.TRIANGLES,scene.triangles.length,gl.UNSIGNED_INT,0);
    const base=objects.length;
    function release() {
      gl.bindFramebuffer(fb,null);
      while (objects.length>base) objects.pop()();
    }
    function prepare(width,height,movie=false,layer='all') {
      release();
      // WebCodecs captures the canvas. In export mode render at the native
      // dimensions directly into that buffer and blit only the check image.
      if(movie){
        gl.canvas.width=width;gl.canvas.height=height;
        if(gl.drawingBufferWidth!==width||gl.drawingBufferHeight!==height)
          throw Error('Resolution above device limit');
      }
      const output=movie?null:target(width,height,true).frame;
      const preview=movie && layer==='all'?target(w,h,false).frame:null;
      gl.bindTexture(tex,shadow.color);
      return f => {
        gl.enable(gl.DEPTH_TEST);
        gl.bindFramebuffer(fb,shadow.frame);
        gl.viewport(0,0,1024,1024);
        gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
        if (layer!=='land') { cast(f);draw(); }
        gl.disable(gl.DEPTH_TEST);
        gl.bindFramebuffer(fb,output);
        gl.viewport(0,0,width,height);
        gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT);
        if (layer!=='actor') { land(f);gl.drawArrays(gl.TRIANGLES,0,3); }
        gl.enable(gl.DEPTH_TEST);
        if (layer!=='land') { actor(f);draw(); }
        if (layer!=='all') { check();return; }
        // The render target is full resolution. Downsample only for display
        // and readback to avoid allocating another 127 MiB per 8K frame.
        gl.bindFramebuffer(gl.DRAW_FRAMEBUFFER,preview);
        gl.blitFramebuffer(0,0,width,height,0,0,w,h,gl.COLOR_BUFFER_BIT,gl.LINEAR);
        gl.bindFramebuffer(gl.READ_FRAMEBUFFER,preview);
        gl.readPixels(0,0,w,h,gl.RGBA,gl.UNSIGNED_BYTE,pixels);
        gl.bindFramebuffer(fb,null);
        check();
        let hash=2166136261, lo=255, hi=0;
        for (let i=0;i<pixels.length;i+=4) {
          const value=pixels[i];
          lo=Math.min(lo,value);hi=Math.max(hi,value);
          hash=Math.imul(hash ^ (value | (pixels[i+1]<<8) | (pixels[i+2]<<16)),16777619);
        }
        if (hi-lo<10) throw Error('Blank output');
        return hash;
      };
    }
    check();
    return {prepare,release,dispose};
  } catch (e) { dispose();throw e; }
}
