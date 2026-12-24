using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Threading;
using System.Threading.Tasks;
using System.Linq;
using System.Windows.Forms;

internal sealed class Window : Form {
    static readonly Color Background=Color.FromArgb(15,23,36),Card=Color.FromArgb(26,38,55),
        White=Color.FromArgb(242,247,251),Grey=Color.FromArgb(173,192,211),
        Mint=Color.FromArgb(112,225,191),Amber=Color.FromArgb(255,186,120);
    readonly Check run=new Check();
    readonly Label title,status,foot;
    readonly Label[] state=new Label[4],detail=new Label[4];
    readonly Button action,open,audio;
    readonly Button[] play=new Button[4];
    readonly ToolTip tip=new ToolTip();
    bool finished,started,checkingAudio;
    int result=2;
    Label TextAt(string text,int x,int y,int w,int h,float size,Color color,bool bold=false){
        var l=new Label{Text=text,ForeColor=color,BackColor=Color.Transparent,AutoEllipsis=true,
            Location=new Point(x,y),Size=new Size(w,h),UseMnemonic=false,
            Font=new Font("Segoe UI",size,bold?FontStyle.Bold:FontStyle.Regular),
            TextAlign=ContentAlignment.MiddleLeft};
        Controls.Add(l);return l;
    }
    Button ControlButton(string label,int x,int width,bool primary){
        var b=new Button{Text=label,Size=new Size(width,40),Location=new Point(x,485),
            BackColor=primary?Mint:Card,ForeColor=primary?Background:White,FlatStyle=FlatStyle.Flat,
            Cursor=Cursors.Hand,Font=new Font("Segoe UI",10,FontStyle.Bold)};
        b.FlatAppearance.BorderSize=0;
        Controls.Add(b);return b;
    }
    public Window(){
        Text="MTBStudioX   |   Cinema GPU check";
        BackColor=Background;Font=new Font("Segoe UI",10);
        ClientSize=new Size(760,550);MaximizeBox=false;StartPosition=FormStartPosition.CenterScreen;
        FormBorderStyle=FormBorderStyle.FixedSingle;
        TextAt("MTBSTUDIOX     /     GPU AND AUDIO CHECK",32,21,550,24,10,Mint,true);
        TextAt("BUILD   "+Package.Build,638,21,100,24,9,Grey,true);
        title=TextAt("Preparing your editor",30,55,700,44,21,White,true);
        status=TextAt("Installing for your Windows account",33,103,695,46,10.5f,Grey);
        for(int n=0;n<4;n++){
            var t=TestCase.Suite[n];
            int y=161+n*62;
            var bg=new Panel{BackColor=Card,Location=new Point(32,y),Size=new Size(696,56)};
            Controls.Add(bg);
            var labels=new[]{
                TextAt(t.Label,48,y,95,56,11,White,true),
                TextAt(t.Width+" × "+t.Height,147,y,130,56,10,Grey),
                TextAt((t.Frames/24)+" s",282,y,42,56,10,Grey),
                detail[n]=TextAt("24 fps",338,y,215,56,9.5f,Grey),
                state[n]=TextAt("Waiting",567,y,154,56,10,Grey,true)
            };
            foreach(var l in labels){l.BackColor=Card;l.Location=new Point(l.Left-bg.Left,0);bg.Controls.Add(l);}
            int row=n;
            var button=play[n]=new Button{Text="Play",BackColor=Background,ForeColor=Mint,
                Location=new Point(628,11),Size=new Size(56,34),FlatStyle=FlatStyle.Flat,
                Cursor=Cursors.Hand,Visible=false,Font=new Font("Segoe UI",9,FontStyle.Bold)};
            button.FlatAppearance.BorderSize=0;
            button.Click+=delegate{Launch(run.Videos[row]);};
            bg.Controls.Add(button);button.BringToFront();
        }
        foot=TextAt("Keep the PC awake. Results stay on this computer.",33,412,695,58,10,Grey);
        open=ControlButton("Open editor",32,152,false);open.Visible=false;
        audio=ControlButton("Test audio",196,152,false);audio.Visible=false;
        audio.Click+=TestAudio;
        action=ControlButton("Stop after this test",517,211,true);action.Enabled=false;
        open.Click+=delegate{Launch(run.EditorPath);};
        action.Click+=delegate{
            if(finished)Launch(run.Folder);
            else{run.Stop=true;action.Enabled=false;action.Text="Stopping after test";}
        };
        FormClosing+=delegate(object sender,FormClosingEventArgs e){
            if(checkingAudio&&e.CloseReason==CloseReason.UserClosing){
                e.Cancel=true;
                foot.Text="Please wait for the editor to finish the audio check.";
                return;
            }
            if(!finished&&e.CloseReason==CloseReason.UserClosing){
                e.Cancel=true;
                run.Stop=true;action.Enabled=false;action.Text="Stopping after step";
                foot.Text="Setup will finish the current step and save any results before you close this window.";
            }
        };
        AutoScaleDimensions=new SizeF(96,96);AutoScaleMode=AutoScaleMode.Dpi;
    }
    async void TestAudio(object sender,EventArgs args){
        if(checkingAudio||!finished||!run.Installed)return;
        checkingAudio=true;
        audio.Enabled=open.Enabled=action.Enabled=false;
        foot.Text="Listen for a short tone. The editor will open, test playback and close automatically.";
        try {
            var report=await Task.Run(()=>{
                if(!Check.ValidPackage(run.App))throw new InvalidDataException("The installed files changed. Restart setup.");
                return AudioCheck.Run(run.EditorPath,Package.Version);
            });
            if(report.Output){
                var answer=MessageBox.Show(this,"Did you hear the short tone from Movie Studio? Choose Cancel if unsure.",
                    "Confirm playback",MessageBoxButtons.YesNoCancel,MessageBoxIcon.Question,MessageBoxDefaultButton.Button3);
                if(answer!=DialogResult.Cancel)report.Heard=answer==DialogResult.Yes;
            }
            report.Save(run.Report,Package.Version);
            foot.Text=report.Status+"  ·  Voice WAV "+(report.Voice?"created":"unverified")+
                (report.EditorPassed?"":"  ·  Editor check incomplete")+
                "\r\nOpen results to review PC-report.zip. Only text logs are included.";
            audio.Text="Retest audio";
        } catch(Exception error){
            foot.Text="Audio check incomplete. "+error.Message+" No new report was saved.";
        } finally {
            checkingAudio=false;
            audio.Enabled=open.Enabled=action.Enabled=true;
        }
    }
    void Launch(string file){
        try{Process.Start(new ProcessStartInfo(file){UseShellExecute=true});}
        catch(Exception e){MessageBox.Show(this,e.Message,Text);}
    }
    void PaintStep(int i,string phase,string info){
        if(i<0){title.Text=phase;status.Text=info;tip.SetToolTip(status,info);return;}
        if(!started){started=true; action.Enabled=!run.Stop;}
        var t=TestCase.Suite[i];
        title.Text="Testing "+t.Label+"   ·   "+(i+1)+" of 4";
        status.Text=info;
        state[i].Text=phase;
        play[i].Visible=phase=="Passed";
        state[i].ForeColor=phase=="Failed"?Amber:Mint;
        detail[i].Text=phase=="Failed"?"See results":info;
        tip.SetToolTip(detail[i],info);
    }
    protected override void OnShown(EventArgs args){
        base.OnShown(args);
        run.Update=(idx,phase,data)=>BeginInvoke(new Action(()=>PaintStep(idx,phase,data)));
        var worker=new Thread(delegate(){
            string error=null;
            try{result=run.Run();}catch(Exception e){result=2;error=e.Message;}
            BeginInvoke(new Action(()=>{
                finished=true;
                if(result!=2){
                    title.Text=run.Passed+" of 4 GPU tests passed";
                    status.Text=result==0?"All films rendered and decoded at their requested resolutions.":run.Stop?"Stopped after the current test.":"Open Results.txt for details on tests that need attention.";
                    for(int i=0;i<4;i++)if(state[i].Text=="Waiting")state[i].Text="Skipped";
                }else if(error!=null){title.Text="Setup needs attention";status.Text=error;}
                audio.Visible=run.Installed&&File.Exists(run.Report);
                foot.Text=audio.Visible?"The films are silent. Lower your volume, then choose Test audio to hear a short tone. The editor will open and close. Results stay on this PC.":"No automatic uploads. Review the error above and try again.";
                action.Text="Open results";action.Enabled=Directory.Exists(run.Folder);
                open.Visible=run.Installed;
            }));
        });
        worker.IsBackground=true;worker.Start();
    }
    [STAThread] static int Main(string[] args){
        bool unattended=args.Length>0&&args[0]=="--unattended";
        if(args.Length>0&&(!unattended||args.Length>2||
           (args.Length==2&&!TestCase.Suite.Any(t=>t.Key==args[1]))))return 2;
        using(var mutex=new Mutex(false,@"Local\MTBStudioXCinemaSetup")){
            try{if(!mutex.WaitOne(0)){if(!unattended)MessageBox.Show("A cinema check is already running.");return 2;}}
            catch(AbandonedMutexException){}
            if(unattended){
                try{
                    return new Check().Run(args.Length==2?args[1]:null,
                                           Environment.GetEnvironmentVariable("QT_OPENGL")=="software");
                }catch(Exception e){Console.Error.WriteLine(e.Message);return 2;}
            }
            Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
            // Return the completed check directly. Do not rely on the process-wide
            // exit code surviving form teardown or on a report still being written.
            using(var window=new Window()){
                Application.Run(window);
                return window.finished ? window.result : 2;
            }
        }
    }
}
