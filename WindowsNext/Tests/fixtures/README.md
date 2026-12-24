# Timeline sync fixtures

All three files use the same synthetic 64 × 64 color changes. The top
half changes from red to green at 500 ms. The WAV pulses used by the
viewport test are generated at runtime.

The two AAC fixtures were made from timeline_colors.mp4 with FFmpeg.
Run the following commands from this directory to recreate the inputs.
MP4 timescales and codec priming can vary with encoder versions. Keep
the checked-in files for reproducible timestamp assertions.

```sh
ffmpeg -i timeline_colors.mp4 -f lavfi -i "aevalsrc=if(between(t\,0.5\,0.6)\,0.5*sin(2*PI*1000*t)\,0):s=48000:d=1" -map 0:v -map 1:a -c:v copy -c:a aac -b:a 96k -map_metadata -1 -movflags +faststart timeline_sound.mp4
ffmpeg -i timeline_colors.mp4 -itsoffset 0.275 -f lavfi -i "aevalsrc=if(between(t\,0.3\,0.4)\,0.5*sin(2*PI*1000*t)\,0):s=48000:d=0.64" -map 0:v -map 1:a -c:v copy -c:a aac -b:a 96k -map_metadata -1 -movflags +faststart timeline_delay.mp4
```

The delayed track has a 253 ms empty edit and 31 AAC packets of 1,024
frames each. The audible tone should begin around 574 ms, including the
AAC priming interval. Checking the silent and audible regions avoids
requiring bit-identical AAC decoder output.
