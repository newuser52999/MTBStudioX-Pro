"""Interactive editor for the character and shot list, independent of Wan."""
import os
from pathlib import Path
import queue
import sys
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from PIL import ImageTk

sys.path.insert(0, str(Path(__file__).resolve().parent))
from direct import DEFAULTS, GAITS, PALETTES, SIZES, create, export, load_recipe, plan
from cinema import Renderer


class Studio:
    def __init__(self, root):
        self.root = root
        root.title("MTBStudioX Pro   /   Character cinema")
        root.resizable(False, False)
        style = ttk.Style()
        style.theme_use("clam")
        bg, fg, dim, accent = "#161c25", "#edf2f5", "#aab9ca", "#ff9566"
        style.configure(".", background=bg, foreground=fg, fieldbackground="#242e3d",
                        bordercolor="#364457", darkcolor=bg, lightcolor=bg,
                        arrowcolor=fg, troughcolor="#344050", font=("Segoe UI", 10))
        style.map("TCombobox", fieldbackground=[("readonly", "#242e3d")])
        style.configure("TButton", padding=(10, 7), background="#304055")
        style.map("TButton", background=[("active", "#435269")])
        style.configure("Export.TButton", background=accent, foreground=bg)
        style.map("Export.TButton", background=[("active", "#ffc091")])

        style.configure("Sub.TLabel", foreground=dim)
        style.configure("Mark.TLabel", foreground=accent, font=("Segoe UI", 10, "bold"))
        main = ttk.Frame(root, padding=20)
        main.pack()
        left, right = ttk.Frame(main), ttk.Frame(main)
        left.grid(row=0, column=0, sticky="nw", padx=(0, 24))
        right.grid(row=0, column=1, sticky="n")
        ttk.Label(left, text="01    CHARACTER", style="Mark.TLabel").grid(
            row=0, column=0, columnspan=2, sticky="w", pady=(3, 15))
        self.fields = {}
        rows = [("name", "Name", None), ("palette", "Suit", tuple(PALETTES)),
                ("height", "Height (m)", (1.4, 2.2, .05)), ("build", "Build", (.85, 1.2, .05)),
                ("legs", "Leg ratio", (.46, .54, .01)), ("gait", "Gait", GAITS),
                ("speed", "Speed", (.5, 1.5, .05)), ("quality", "Resolution", tuple(SIZES))]
        for row, (key, label, spec) in enumerate(rows, 1):
            ttk.Label(left, text=label).grid(row=row, column=0, sticky="w", padx=(0, 14))
            variable = self.fields[key] = tk.StringVar(value=str(DEFAULTS[key]))
            args = dict(textvariable=variable, width=14)
            if spec is None:
                entry = ttk.Entry(left, **args)
            elif isinstance(spec[0], str):
                entry = ttk.Combobox(left, values=spec, state="readonly", **args)
            else:
                entry = ttk.Spinbox(left, from_=spec[0], to=spec[1], increment=spec[2], **args)
            entry.grid(row=row, column=1, sticky="ew", pady=5, ipady=4)
        ttk.Button(left, text="Open recipe...", command=self.load).grid(
            row=10, column=0, columnspan=2, sticky="ew", pady=(20, 7))
        self.character = ttk.Button(left, text="Export animated GLB", command=lambda: self.save(True))
        self.character.grid(row=11, column=0, columnspan=2, sticky="ew")
        ttk.Label(right, text="02    SHOTS", style="Mark.TLabel").pack(anchor="w")
        ttk.Label(right, text="Wide, portrait, track or reveal   /   use lowercase and frame counts at 24 fps",
                  style="Sub.TLabel").pack(anchor="w", pady=(6, 8))
        self.fields["shots"] = tk.StringVar(value=DEFAULTS["shots"])
        ttk.Entry(right, textvariable=self.fields["shots"]).pack(fill="x", ipady=5)
        self.picture = tk.Label(right, borderwidth=0, bg=bg)
        self.placeholder = tk.PhotoImage(width=640, height=360)
        self.picture.configure(image=self.placeholder)
        self.picture.pack(pady=(14, 8))
        self.timeline = ttk.Scale(right, from_=0, to=215, command=self.schedule)
        self.timeline.pack(fill="x")
        footer = ttk.Frame(right)
        footer.pack(fill="x", pady=(12, 0))
        self.position = tk.StringVar()
        ttk.Label(footer, textvariable=self.position).pack(side="left")
        self.movie = ttk.Button(footer, text="Export film + GLB", style="Export.TButton",
                                command=lambda: self.save(False))
        self.movie.pack(side="right")
        self.stop = ttk.Button(footer, text="Stop", state="disabled", command=self.cancel)
        self.stop.pack(side="right", padx=8)
        self.status = tk.StringVar(value="Preparing preview...")
        ttk.Label(main, textvariable=self.status, style="Sub.TLabel", wraplength=850).grid(
            row=1, column=0, columnspan=2, sticky="w", pady=(12, 0))
        self.pending = self.cached = self.renderer = None
        self.busy = False
        self.events = queue.Queue()
        self.abort = threading.Event()
        for variable in self.fields.values():
            variable.trace_add("write", self.schedule)
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.schedule()

    def options(self):
        return {k: float(v.get()) if isinstance(DEFAULTS[k], float) else v.get()
                for k, v in self.fields.items()}

    def schedule(self, *_):
        if self.pending:
            self.root.after_cancel(self.pending)
        self.pending = self.root.after(80, self.preview)

    def preview(self):
        self.pending = None
        try:
            job = plan(self.options())
            if job != self.cached:
                rig, self.pose, mesh = create(job)
                if self.renderer:
                    self.renderer.close()
                self.cached = self.renderer = None
                self.renderer = Renderer(rig, mesh, SIZES["draft"])
                self.cached = job
                self.timeline.configure(to=job["frames"]-1)
            index = min(round(self.timeline.get()), job["frames"]-1)
            shot = next(s for s in reversed(job["shots"]) if s["start"] <= index)
            u = (index-shot["start"])/(shot["frames"]-1)
            frame = self.renderer.frame(self.pose[index], shot["move"], u)
            self.image = ImageTk.PhotoImage(frame)
            self.picture.configure(image=self.image)
            self.position.set(f'{shot["move"].title()}    {index+1} / {job["frames"]}    '
                              f'{job["width"]} × {job["height"]}    {job["frames"]/24:.2f} s')
            if not self.busy:
                self.status.set("Drag the slider to preview a frame. Each export saves a new folder.")
        except Exception as error:
            self.picture.configure(image=self.placeholder)
            self.position.set("Preview unavailable")
            self.status.set(str(error))

    def load(self):
        path = filedialog.askopenfilename(filetypes=[("Explorer recipe", "*.json")])
        if path:
            try:
                for key, value in load_recipe(Path(path)).items():
                    self.fields[key].set(str(value))
                self.timeline.set(0)
            except (ValueError, OSError) as error:
                messagebox.showerror("Open recipe", str(error))

    def save(self, only):
        try:
            recipe = self.options()
            plan(recipe)
        except ValueError as error:
            messagebox.showerror("Settings", str(error))
            return
        folder = filedialog.askdirectory(title="Choose an output folder")
        if not folder:
            return
        self.busy = True
        self.abort.clear()
        self.movie.configure(state="disabled")
        self.character.configure(state="disabled")
        self.stop.configure(state="normal" if not only else "disabled")
        self.status.set("Generating character...")

        def progress(text):
            self.events.put(("progress", text))

        def run():
            try:
                path = export(Path(folder), recipe, only, progress, self.abort.is_set)
                self.events.put(("saved", path))
            except Exception as error:
                self.events.put(("error", str(error)))

        threading.Thread(target=run).start()
        self.root.after(100, self.poll)

    def poll(self):
        try:
            while True:
                kind, value = self.events.get_nowait()
                if kind != "progress":
                    break
                self.status.set(value)
        except queue.Empty:
            self.root.after(100, self.poll)
            return
        self.busy = False
        self.movie.configure(state="normal")
        self.character.configure(state="normal")
        self.stop.configure(state="disabled")
        self.status.set(f"Saved {value}" if kind == "saved" else value)
        if kind == "saved" and sys.platform == "win32":
            os.startfile(str(value.parent))

    def cancel(self):
        self.abort.set()
        self.status.set("Stopping render...")

    def close(self):
        if self.busy:
            self.cancel()
            self.root.after(200, self.close)
        else:
            if self.renderer:
                self.renderer.close()
            self.root.destroy()


if __name__ == "__main__":
    window = tk.Tk()
    Studio(window)
    window.mainloop()
