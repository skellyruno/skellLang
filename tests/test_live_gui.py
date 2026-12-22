import sys
import unittest
from unittest.mock import patch
from skelllang.live import main


class PreviewTest(unittest.TestCase):
    def test_preview(self):
        try:
            import tkinter as tk
            from tkinter import ttk
            root = tk.Tk()
        except (ImportError, RuntimeError) as exc:
            self.skipTest(str(exc))
        except tk.TclError as exc:
            self.skipTest(str(exc))
        root.withdraw()
        self.addCleanup(root.destroy)
        with patch.object(tk, "Tk", return_value=root), patch.object(root, "mainloop"), patch.object(sys, "argv", ["live"]):
            main()
        root.update()
        editor = next(w for w in root.winfo_children() if isinstance(w, tk.Text))
        panel = next(w for w in root.winfo_children() if isinstance(w, ttk.Frame))
        graph = next(w for w in panel.winfo_children() if isinstance(w, ttk.Treeview))
        original = editor.get("1.0", "end-1c")
        graph.selection_set("tone")
        root.update()
        self.assertEqual(str(editor.tag_ranges("active_fx")[0]), "3.0")
        toolbar = next(w for w in panel.winfo_children() if isinstance(w, ttk.Frame))
        actions = {w["text"]: w for w in toolbar.winfo_children()}
        actions["Breakpoint"].invoke()
        self.assertTrue(graph.tag_has("stop", "tone"))
        actions["Step"].invoke()
        self.assertEqual(graph.selection(), ("warmth",))
        actions["Continue"].invoke()
        self.assertEqual(graph.selection(), ("tone",))
        actions["Restart"].invoke()
        self.assertEqual(graph.selection(), ("warmth",))
        graph.selection_set("tone")
        next(w for w in panel.winfo_children() if isinstance(w, ttk.Button) and w["text"] == "Move earlier").invoke()
        root.update()
        self.assertEqual(graph.get_children(), ("gain", "tone", "warmth"))
        self.assertIn("lowpass", editor.get("2.0", "2.end"))
        editor.edit_undo()
        root.update()
        self.assertEqual(editor.get("1.0", "end-1c"), original)
        editor.insert("end", "bad")
        root.update()
        self.assertFalse(graph.get_children())
