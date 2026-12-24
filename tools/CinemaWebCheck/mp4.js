// Keep encoded media on the device. Only the caller's numeric checks and
// codec preferences belong in the diagnostic report.
import {BufferSource, BufferTarget, CanvasSource, Input, MP4, Mp4OutputFormat,
        Output, VideoSampleSink, canEncodeVideo} from './mediabunny.js';

const fps=24;
export async function startMovie(canvas,row,software=false) {
  const options={width:row.w,height:row.h,frameRate:fps,latencyMode:'realtime',
    bitrate:row.h>=4320?48000000:row.h>=2160?30000000:row.h>=1440?20000000:12000000};
  // VP9 in MP4 permits full 8K on browsers with a 4K AVC limit.
  for(const preference of software?['software']:['hardware','software']){
    const candidates=preference==='hardware'?['avc','av1','hevc','vp9']:['avc','vp9'];
    for(const codec of candidates){
      const hardwareAcceleration='prefer-'+preference;
      if(!await canEncodeVideo(codec,{...options,hardwareAcceleration}))continue;
      row.codec=codec;
      row.preference=preference;
      const output=new Output({format:new Mp4OutputFormat(),target:new BufferTarget()});
      const source=new CanvasSource(canvas,{codec,hardwareAcceleration,
        bitrate:options.bitrate,latencyMode:options.latencyMode,keyFrameInterval:1});
      output.addVideoTrack(source,{frameRate:fps});
      await output.start();
      return {
        add: index=>source.add(index/fps,1/fps),
        cancel: async()=>{if(output.state==='started')await output.cancel();},
        async finish(stopped) {
          await output.finalize();
          const data=output.target.buffer;
          if(!data?.byteLength)throw Error('Empty MP4');
          await verify(data,row,stopped);
          if(stopped())return;
          row.bytes=data.byteLength;
          return new Blob([data],{type:'video/mp4'});
        }
      };
    }
  }
  throw Error('No compatible MP4 encoder');
}

// Demux the actual finished file and decode every sample in presentation order.
async function verify(data,row,stopped) {
  const input=new Input({formats:[MP4],source:new BufferSource(data)});
  try {
    const track=await input.getPrimaryVideoTrack();
    if(!track||await track.getCodec()!==row.codec||
       await track.getDisplayWidth()!==row.w||await track.getDisplayHeight()!==row.h)
      throw Error('MP4 format mismatch');
    if(Math.abs(await input.computeDuration()-row.target/fps)>.001)
      throw Error('MP4 duration mismatch');
    const ctx=new OffscreenCanvas(96,54).getContext('2d',{willReadFrequently:true});
    const seen=new Set();
    for await(const sample of new VideoSampleSink(track).samples()){
      try{
        if(stopped())return;
        if(Math.abs(sample.timestamp-row.decoded/fps)>.001)throw Error('MP4 timing mismatch');
        sample.draw(ctx,0,0,96,54);
        const pixels=ctx.getImageData(0,0,96,54).data;
        let hash=2166136261,low=255,high=0;
        for(let i=0;i<pixels.length;i+=4){
          low=Math.min(low,pixels[i]);high=Math.max(high,pixels[i]);
          hash=Math.imul(hash^(pixels[i]|pixels[i+1]<<8|pixels[i+2]<<16),16777619);
        }
        if(high-low<10||seen.has(hash))throw Error('Blank or repeated MP4 frame');
        seen.add(hash);
        row.decoded++;
      }finally{sample.close();}
    }
    if(row.decoded!==row.target)throw Error('MP4 frame count mismatch');
  }finally{input.dispose();}
}
