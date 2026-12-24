using System;
using System.IO;

// Unit fixtures exercise evidence handling. Hardware is never claimed by CI.
class AudioCheckTests {
    static void Require(bool passed) { if(!passed)throw new Exception("Audio result regression"); }
    static void Main(){
        const string v="2026.12.24.171";
        string live="MTBStudioX Pro Editor self-test "+v+" (source) Qt 6.9.0\r\n"+
            "Movie: subtitle ok, split ok, 2 clips; audio clip ok, played to 0.39 s, 1 stream(s), output Test headset\r\n"+
            "PASS workspace 7 Movie Studio\r\nVoice: line ok, 2 local voices, speech WAV 91958 bytes after 93 ms\r\n"+
            "PASS workspace 8 Voice Studio\r\nRESULT PASS\r\n";
        var ok=AudioCheck.Parse(live,v,0);
        Require(ok.EditorPassed && ok.Timeline && ok.Voice && ok.Output && !ok.Heard.HasValue);
        Require(!ok.Summary(v).Contains("Test headset") && ok.Status=="Listening check skipped");
        ok.Heard=false; Require(ok.Status=="Tone not heard");
        ok.Heard=true; Require(ok.Status=="Tone heard");
        var silent=AudioCheck.Parse(live.Replace("Test headset","none (no audio output device), offline mix peak 0.366"),v,0);
        silent.Heard=true; Require(silent.Timeline && !silent.Output && silent.Status=="No live audio output");
        Require(!AudioCheck.Parse(live.Replace("1 stream","0 stream"),v,0).Output);
        Require(!AudioCheck.Parse(live.Replace("PASS workspace 7","FAIL workspace 7"),v,1).Timeline);
        Require(!AudioCheck.Parse(live.Replace("speech WAV","skipped"),v,0).Voice);
        Require(!AudioCheck.Parse(live,v,3).EditorPassed);
        Require(!AudioCheck.Parse(live.Replace("RESULT PASS",""),v,0).EditorPassed);
        try{AudioCheck.Parse(live,"0.0.0.0",0);throw new Exception("Wrong build accepted");}
        catch(InvalidDataException){}
        Console.WriteLine("PASS audio evidence checks");
    }
}
