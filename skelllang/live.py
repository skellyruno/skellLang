"""Plaintext Studio editor. Run python -m skelllang.live [design.skell]."""
import math
from .v0_1 import _compile, SkellLangError, MAX_BYTES


class SignalDebug:
    """Offline mono reference at static control values, starting after gain."""

    def __init__(self, design, samples, rate=48000):
        if design.scene is None or not 1 <= len(samples) <= 4096:
            raise SkellLangError("Debugging needs a valid design and 1–4096 samples")
        if not 8000 <= rate <= 384000:
            raise SkellLangError("Invalid debug sample rate")
        self.design = design
        self.scene = design.scene
        self.rate = rate
        self.output = tuple(float(x) if math.isfinite(x) else 0. for x in samples)
        self.index = 1

    def step(self):
        if self.scene is not self.design.scene:
            raise SkellLangError("Source changed. Restart debugging")
        if self.index == len(self.scene["chain"]):
            return None
        node = self.scene["chain"][self.index]
        self.index += 1
        before = self.output
        if node["enabled"]:
            if node["type"] == "saturate":
                drive = node["drive"]
                norm = 1 / math.tanh(drive)
                self.output = tuple(math.tanh(x * drive) * norm for x in before)
            elif node["type"] == "lowpass":
                cutoff = min(node["cutoff_hz"], self.rate * .45)
                coeff = math.exp(-math.tau * cutoff / self.rate)
                state = 0.
                block = []
                for sample in before:
                    state = coeff * state + (1 - coeff) * sample
                    if abs(state) < 1e-20:
                        state = 0.
                    block.append(state)
                self.output = tuple(block)
        return node["id"], before, self.output

    def resume(self, stops):
        last = None
        while (frame := self.step()) is not None:
            last = frame
            if frame[0] in stops:
                break
        return last


class LiveDesign:
    """Keep one edit's tokens in memory. Every edit gets full scene validation."""

    def __init__(self):
        self._tokens = {}
        self.source = self.scene = None
        self.locations = {}

    def update(self, source):
        current, locations = {}, {}
        self.source = self.scene = None
        self.locations = {}
        try:
            scene = _compile(source, self._tokens, current, locations)
        finally:
            self._tokens = current
        self.source, self.scene, self.locations = source, scene, locations
        return scene

    def move(self, name, direction):
        if self.scene is None or name not in self.locations or direction not in (-1, 1):
            raise SkellLangError("Select a valid effect and direction")
        order = list(self.locations)
        target = order.index(name) + direction
        if not 0 <= target < len(order):
            return self.source
        lines = self.source.splitlines(keepends=True)
        bodies = self.source.splitlines()
        i, j = self.locations[name]-1, self.locations[order[target]]-1
        lines[i], lines[j] = (bodies[j] + lines[i][len(bodies[i]):],
                              bodies[i] + lines[j][len(bodies[j]):])
        candidate = "".join(lines)
        self.update(candidate)
        return candidate


def read_design(path):
    if path.suffix.lower() != ".skell":
        raise SkellLangError("Live preview accepts plaintext .skell files only")
    with path.open("rb") as stream:
        data = stream.read(MAX_BYTES+1)
    if len(data) > MAX_BYTES:
        raise SkellLangError("Design exceeds 32 KiB")
    return data.decode("utf-8")


def main():
    import argparse
    from pathlib import Path
    import tkinter as tk
    from tkinter import ttk

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("design", nargs="?", type=Path)
    path = parser.parse_args().design
    source = read_design(path) if path else "skell 1\nfx saturate warmth 2 on\nfx lowpass tone 8500 off\n"
    root = tk.Tk()
    root.title("SkellLang   /   Live Studio preview")
    root.geometry("1000x560")
    model = LiveDesign()
    debug = None
    stops = set()
    status = tk.StringVar()
    ttk.Label(root, textvariable=status, wraplength=950, padding=10).pack(side="bottom", fill="x")
    editor = tk.Text(root, undo=True, width=60, wrap="none", padx=12, pady=12,
                     background="#142035", foreground="#edf6ff", insertbackground="white")
    editor.pack(side="left", expand=True, fill="both")
    editor.tag_configure("active_fx", background="#315675")
    panel = ttk.Frame(root, padding=12)
    panel.pack(side="right", fill="both", expand=True)
    ttk.Label(panel, text="Signal flow   /   Select an effect to inspect its source").pack()
    graph = ttk.Treeview(panel, show="tree", selectmode="browse")
    graph.pack(fill="both", expand=True, pady=10)
    detail = tk.StringVar()
    ttk.Label(panel, textvariable=detail, wraplength=340).pack()

    def inspect(event=None):
        editor.tag_remove("active_fx", "1.0", "end")
        selected = graph.selection()
        if not selected or selected[0] not in model.locations:
            detail.set("")
            return
        name = selected[0]
        line = model.locations[name]
        editor.tag_add("active_fx", f"{line}.0", f"{line}.end")
        editor.see(f"{line}.0")
        node = model.scene["chain"][list(model.locations).index(name)+1]
        field = "drive" if node["type"] == "saturate" else "cutoff_hz"
        pid = f"fx_{name}_{field}"
        knobs = [c["id"] for c in model.scene["components"] if c.get("parameter_id") == pid]
        detail.set(f"Line {line}   ·   {pid} = {node[field]}\nControls   {', '.join(knobs) or 'none'}")

    def refresh(event=None):
        nonlocal debug
        if event and not editor.edit_modified():
            return
        debug = None
        trace.set("")
        editor.edit_modified(False)
        graph.delete(*graph.get_children())
        detail.set("")
        editor.tag_remove("active_fx", "1.0", "end")
        try:
            scene = model.update(editor.get("1.0", "end-1c"))
        except SkellLangError as error:
            status.set(str(error))
            return
        stops.intersection_update(model.locations)
        for index, node in enumerate(scene["chain"]):
            state = "on" if node["enabled"] else "bypassed"
            graph.insert("", "end", iid=node["id"],
                         text=f"{index+1}   ↓   {node['id']}    {node['type']}    {state}",
                         tags=("stop",) if node["id"] in stops else ())
        status.set(f"Validated   ·   {len(scene['components'])} controls   ·   Preview only, copy source to keep edits")

    def move(direction):
        selected = graph.selection()
        if not selected or selected[0] not in model.locations:
            return
        name = selected[0]
        updated = model.move(name, direction)
        editor.edit_separator()
        editor.replace("1.0", "end-1c", updated)
        editor.edit_separator()
        refresh()
        graph.selection_set(name)

    graph.tag_configure("stop", foreground="#b13c13", background="#ffe4c4")
    trace = tk.StringVar()
    ttk.Label(panel, textvariable=trace, wraplength=350).pack(pady=4)
    toolbar = ttk.Frame(panel)
    toolbar.pack()

    def toggle_stop():
        selected = graph.selection()
        if selected and selected[0] in model.locations:
            name = selected[0]
            stops.symmetric_difference_update({name})
            graph.item(name, tags=("stop",) if name in stops else ())
            trace.set("Break after   " + (", ".join(sorted(stops)) or "none"))

    def run(mode):
        nonlocal debug
        if model.scene is None:
            return
        if debug is None or mode == "Restart":
            debug = SignalDebug(model, [.5] + [0.] * 63)
        frame = debug.resume(stops) if mode == "Continue" else debug.step()
        if frame is None:
            trace.set("End of chain. Restart to repeat the impulse.")
            return
        name, before, after = frame
        graph.selection_set(name)
        graph.see(name)
        inspect()
        trace.set(f"48 kHz impulse   ·   {name}   ·   peak {max(map(abs, after)):.6g}\n"
                  + "In     " + "   ".join(f"{x:.5g}" for x in before[:4])
                  + "\nOut   " + "   ".join(f"{x:.5g}" for x in after[:4]))

    for mode in ("Restart", "Step", "Continue"):
        ttk.Button(toolbar, text=mode, command=lambda m=mode: run(m)).pack(side="left")
    ttk.Button(toolbar, text="Breakpoint", command=toggle_stop).pack(side="left")
    for label, delta in (("Move earlier", -1), ("Move later", 1)):
        ttk.Button(panel, text=label, command=lambda d=delta: move(d)).pack(side="left", padx=5)
    graph.bind("<<TreeviewSelect>>", inspect)
    editor.insert("1.0", source)
    editor.edit_reset()
    editor.bind("<<Modified>>", refresh)
    refresh()
    root.mainloop()


if __name__ == "__main__":
    main()
