#!/usr/bin/env python3
"""Standalone editor for the portable Mupen64Plus FZ Libretro profile slots."""
import json
import os
from pathlib import Path
import sys
import tempfile

FORMAT = "FZPROFILE 1"
FOLDER = "mupen64plus-fz-profiles"
CATEGORIES = {
    "emulation": "Emulación y entrada", "gln": "GLES2N64", "glide": "Glide64mk2",
    "rice": "Rice", "gliden": "GLideN64",
}


def read_slot(path, defaults, valid):
    with path.open(encoding="utf-8") as file:
        if file.readline().rstrip("\r\n") != FORMAT:
            raise ValueError("Formato de perfil incompatible.")
        name = path.stem
        values = defaults.copy()
        for line in file:
            key, _, value = line.rstrip("\r\n").partition("=")
            if key == "name" and value:
                name = value
            if key in valid:
                if value not in valid[key]:
                    raise ValueError(f"Valor inválido para {key}.")
                values[key] = value
    return name, values


def write_slot(path, name, values):
    if not name or len(name.encode("utf-8")) > 240 or any(c in name for c in "\r\n\0"):
        raise ValueError("Escribe un nombre de hasta 240 bytes sin saltos de línea.")
    fd, temporary = tempfile.mkstemp(prefix=".profile-", dir=path.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as file:
            file.write(f"{FORMAT}\nname={name}\n")
            for key, value in values.items():
                file.write(f"{key}={value}\n")
            file.flush()
            os.fsync(file.fileno())
        os.replace(temporary, path)
    finally:
        Path(temporary).unlink(missing_ok=True)


def main():
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk

    schema_path = Path(__file__).with_name("profile-data.json")
    if not schema_path.is_file():
        schema_path = Path(__file__).with_name("build") / "profile-data.json"
    schema = json.loads(schema_path.read_text())
    factory = schema["factory"]
    defaults = factory["defaults"]
    options = schema["options"]
    valid = {option["key"]: {*option["values"], option["default"]} for option in options}
    slots = [f"slot-{index:02d}" for index in range(1, schema["slots"] + 1)]

    window = tk.Tk()
    window.geometry("780x620")
    window.title("Perfiles de Mupen64Plus FZ Libretro")
    window.withdraw()
    root = sys.argv[1] if len(sys.argv) > 1 else filedialog.askdirectory(
        title="Selecciona el directorio Sistema de RetroArch", parent=window)
    if not root:
        window.destroy()
        return
    folder = Path(root).expanduser() / FOLDER
    folder.mkdir(exist_ok=True)
    window.deiconify()
    window.columnconfigure(0, weight=1)
    window.rowconfigure(1, weight=1)

    controls = ttk.Frame(window, padding=12)
    controls.grid(sticky="ew")
    controls.columnconfigure(1, weight=1)
    source = ttk.Combobox(controls, state="readonly", width=36)
    source.grid(row=0, column=1, sticky="ew")
    ttk.Label(controls, text="Perfil o plantilla").grid(row=0, column=0, sticky="w", padx=(0, 8))
    name = tk.StringVar()
    ttk.Label(controls, text="Nombre del perfil").grid(row=1, column=0, sticky="w")
    ttk.Entry(controls, textvariable=name).grid(row=1, column=1, sticky="ew", pady=6)
    destination = ttk.Combobox(controls, state="readonly", values=slots, width=10)
    destination.grid(row=1, column=2, padx=6)
    destination.current(0)
    ttk.Label(controls, text="Ranura de destino").grid(row=0, column=2)
    ttk.Label(controls, text=str(folder), wraplength=590).grid(row=2, columnspan=5, sticky="w")

    notebook = ttk.Notebook(window)
    notebook.grid(row=1, column=0, sticky="nsew", padx=12, pady=(0, 12))
    fields = {}
    for key, title in CATEGORIES.items():
        tab = ttk.Frame(notebook)
        notebook.add(tab, text=title)
        canvas = tk.Canvas(tab, highlightthickness=0)
        scrollbar = ttk.Scrollbar(tab, orient="vertical", command=canvas.yview)
        canvas.configure(yscrollcommand=scrollbar.set)
        scrollbar.pack(side="right", fill="y")
        canvas.pack(side="left", fill="both", expand=True)
        page = ttk.Frame(canvas, padding=12)
        window_id = canvas.create_window((0, 0), window=page, anchor="nw")
        page.bind("<Configure>", lambda event, view=canvas: view.configure(scrollregion=view.bbox("all")))
        canvas.bind("<Configure>", lambda event, view=canvas, wid=window_id: view.itemconfigure(wid, width=event.width))
        page.columnconfigure(1, weight=1)
        rows = [item for item in options if item["category"] == key]
        for row, item in enumerate(rows):
            option = item["key"]
            fields[option] = tk.StringVar(value=defaults[option])
            ttk.Label(page, text=item["label"]).grid(row=row, column=0, sticky="w", padx=(0, 12), pady=3)
            ttk.Combobox(page, textvariable=fields[option], state="readonly",
                         values=list(dict.fromkeys([item["default"], *item["values"]]))).grid(
                             row=row, column=1, sticky="ew", pady=3)

    source_keys = []

    def path(slot):
        return folder / f"{slot}.fzp"

    def refresh(selected):
        labels = ["Valores de fábrica", *list(factory)[1:]]
        source_keys[:] = list(factory)
        for slot in slots:
            if not path(slot).is_file():
                continue
            try:
                title, _ = read_slot(path(slot), defaults, valid)
            except (OSError, ValueError):
                title = "Perfil ilegible"
            labels.append(f"{slot}  {title}")
            source_keys.append(slot)
        source["values"] = labels
        source.current(source_keys.index(selected) if selected in source_keys else 0)

    def load(event=None):
        selected = source_keys[source.current()]
        try:
            if selected in factory:
                title, values = ("" if selected == "defaults" else selected), factory[selected]
            else:
                title, values = read_slot(path(selected), defaults, valid)
                destination.set(selected)
            name.set(title)
            for key, value in values.items():
                fields[key].set(value)
        except (OSError, ValueError) as error:
            messagebox.showerror("No se pudo recuperar el perfil", str(error), parent=window)

    def save():
        slot = destination.get()
        if path(slot).exists() and not messagebox.askyesno(
                "Guardar perfil", f"¿Reemplazar el perfil de {slot}?", parent=window):
            return
        try:
            write_slot(path(slot), name.get().strip(), {key: field.get() for key, field in fields.items()})
            refresh(slot)
        except (OSError, ValueError) as error:
            messagebox.showerror("No se pudo guardar", str(error), parent=window)

    def delete():
        slot = destination.get()
        if not path(slot).exists() or not messagebox.askyesno(
                "Eliminar perfil", f"¿Eliminar el perfil de {slot}?", parent=window):
            return
        try:
            path(slot).unlink()
            refresh("defaults")
            load()
        except OSError as error:
            messagebox.showerror("No se pudo eliminar", str(error), parent=window)

    source.bind("<<ComboboxSelected>>", load)
    ttk.Button(controls, text="Guardar", command=save).grid(row=1, column=3, padx=4)
    ttk.Button(controls, text="Eliminar", command=delete).grid(row=1, column=4)
    ttk.Button(controls, text="Restaurar selección", command=load).grid(row=0, column=3, columnspan=2)
    refresh("defaults")
    load()
    window.mainloop()


if __name__ == "__main__":
    main()
