"""GUI and command line for the GU440 image sender."""

import argparse
from pathlib import Path
import queue
import sys
import threading

from image_codec import (COLORS, HEIGHT, IMAGE_BYTES, MODES, WIDTH, convert, encode,
                         frame_raster, load_raster, preview, rotate_payload, scale_raster, validate)
from link import connect


MODE_LABELS = ("纯黑白红", "纯黑白", "灰度抖动", "红色＋灰度抖动")


def history_label(index, entry):
    return f"旧图 {index + 1} · 编号 {entry.image_id} · CRC {entry.crc:08X}"


def show_gui(probe, frequency):
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
    from PIL import Image, ImageTk

    root = tk.Tk()
    root.title("VUSION GU440 价签图片")
    root.columnconfigure(0, weight=1)
    frame = ttk.Frame(root, padding=16)
    frame.grid(sticky="nsew")
    frame.columnconfigure(0, weight=1)

    previews = ttk.Frame(frame)
    previews.grid(sticky="ew")
    previews.columnconfigure((0, 1), weight=1)
    shown_scale = 3 if root.winfo_screenheight() >= 950 else 2
    shown_width, shown_height = WIDTH * shown_scale, HEIGHT * shown_scale

    def panel(column, title, placeholder):
        group = ttk.LabelFrame(previews, text=title, padding=6)
        group.grid(row=0, column=column, padx=(0, 8) if column == 0 else (8, 0), sticky="nsew")
        canvas = tk.Canvas(group, width=shown_width, height=shown_height,
                           bg="#faf8f3", borderwidth=0, highlightthickness=1, highlightbackground="#b9b9b9")
        canvas.pack()
        art = canvas.create_image(0, 0, anchor="nw")
        hint = canvas.create_text(shown_width / 2, shown_height / 2, text=placeholder, fill="#535353")
        return canvas, art, hint

    crop, crop_art, crop_hint = panel(0, "裁切画布", "选一张图片")
    result, result_art, result_hint = panel(1, "价签预览 · 104 × 212", "等待预览")
    info = tk.StringVar(value="选择图片后可拖动裁切，滚轮缩放。")
    zoom_label = tk.StringVar(value="100%")
    slider_value = tk.DoubleVar(value=0)
    rotated = tk.BooleanVar()
    events = queue.Queue()
    source = None
    artwork = None
    encoded = None
    image = None
    scaled = None
    scaled_key = None
    pending_preview = None
    zoom = 0.0
    offset_x = offset_y = 0.0
    drag_at = None
    busy = False
    saved_images = []

    def set_controls():
        editing = artwork is not None and not busy
        for control in (palette, slider, fit):
            control.state(["!disabled" if editing else "disabled"])
        for control in (choose, history):
            control.state(["disabled" if busy else "!disabled"])
        for control in (flip, push):
            control.state(["!disabled" if image is not None and not busy else "disabled"])
        for control in (choices, restore):
            control.state(["!disabled" if saved_images and not busy else "disabled"])
        crop.configure(cursor="fleur" if editing else "arrow")

    def show_picture(canvas, item, hint, bitmap, placeholder=""):
        canvas.photo = ImageTk.PhotoImage(bitmap) if bitmap is not None else None
        canvas.itemconfigure(item, image=canvas.photo if canvas.photo is not None else "")
        canvas.itemconfigure(hint, text=placeholder)

    def update_preview():
        nonlocal image, scaled, scaled_key, pending_preview
        if pending_preview is not None:
            root.after_cancel(pending_preview)
            pending_preview = None
        if source is None:
            return
        if artwork is None:
            image = rotate_payload(encoded) if rotated.get() else encoded
            show_picture(crop, crop_art, crop_hint, None, "已编码图片可旋转")
        else:
            key = (zoom, rotated.get())
            if key != scaled_key:
                scaled = scale_raster(artwork, 2 ** zoom, key[1])
                scaled_key = key
            canvas = frame_raster(scaled, offset_x, offset_y)
            image = encode(canvas, MODES[palette.current()])
            background = Image.new("RGBA", canvas.size, (*COLORS[0], 255))
            original = Image.alpha_composite(background, canvas).convert("RGB")
            original = original.resize((shown_width, shown_height), Image.Resampling.NEAREST)
            show_picture(crop, crop_art, crop_hint, original)
        show_picture(result, result_art, result_hint, preview(image, shown_scale))
        set_controls()

    def schedule_preview():
        nonlocal pending_preview
        if pending_preview is None:
            pending_preview = root.after(16, update_preview)

    def set_zoom(value, x=0.0, y=0.0):
        nonlocal zoom, offset_x, offset_y
        if artwork is None or busy:
            return
        value = min(3.0, max(-2.0, value))
        if value != zoom:
            ratio = 2 ** (value - zoom)
            offset_x = x + (offset_x - x) * ratio
            offset_y = y + (offset_y - y) * ratio
            zoom = value
            if slider_value.get() != zoom:
                slider_value.set(zoom)
            zoom_label.set(f"{2 ** zoom:.0%}")
            schedule_preview()

    def wheel(event):
        x = event.x / shown_scale - WIDTH / 2
        y = event.y / shown_scale - HEIGHT / 2
        delta = (event.delta / 120 if event.delta else (1 if event.num == 4 else -1))
        set_zoom(zoom + delta * 0.2, x, y)
        return "break"

    def begin_drag(event):
        nonlocal drag_at
        if artwork is not None and not busy:
            drag_at = event.x, event.y

    def move_drag(event):
        nonlocal drag_at, offset_x, offset_y
        if drag_at is None or busy:
            return
        offset_x += (event.x - drag_at[0]) / shown_scale
        offset_y += (event.y - drag_at[1]) / shown_scale
        drag_at = event.x, event.y
        schedule_preview()

    def end_drag(_event):
        nonlocal drag_at
        drag_at = None

    def fit_crop():
        nonlocal zoom, offset_x, offset_y
        zoom = offset_x = offset_y = 0.0
        slider_value.set(0)
        zoom_label.set("100%")
        update_preview()

    def rotate():
        nonlocal offset_x, offset_y
        offset_x, offset_y = -offset_x, -offset_y
        update_preview()

    def select():
        nonlocal source, artwork, encoded, scaled_key
        filename = filedialog.askopenfilename(
            parent=root,
            filetypes=[("图片", "*.png *.jpg *.jpeg *.webp *.bmp *.gif *.epd"),
                       ("所有文件", "*.*")],
        )
        if not filename:
            return
        path = Path(filename)
        try:
            if path.suffix.lower() == ".epd":
                loaded, payload = None, validate(path.read_bytes())
            else:
                loaded, payload = load_raster(path), None
        except (ValueError, OSError, Image.DecompressionBombError) as error:
            messagebox.showerror("无法打开图片", str(error), parent=root)
            return
        source, artwork, encoded = path, loaded, payload
        scaled_key = None
        rotated.set(False)
        bar["value"] = 0
        info.set(source.name)
        fit_crop()

    def run(operation, data):
        try:
            with connect(probe, frequency) as link:
                if operation == "history":
                    events.put(("history", link.history()))
                    return
                if operation == "restore":
                    status = link.restore(data)
                else:
                    status = link.push(data, lambda count, tries: events.put(("progress", (count, tries))))
            events.put(("done", status.finished_id))
        except Exception as error:
            events.put(("error", str(error)))

    def start(operation, data=None):
        nonlocal busy
        busy = True
        set_controls()
        info.set("正在连接合宙 DAPLink…")
        bar["value"] = 0
        threading.Thread(target=run, args=(operation, data), daemon=True).start()

    def push_current():
        if pending_preview is not None:
            update_preview()
        if image is not None:
            start("push", image)

    def restore_selected():
        selected = choices.current()
        if selected >= 0:
            start("restore", saved_images[selected])

    def set_history(entries):
        saved_images[:] = entries
        choices.configure(values=[history_label(index, entry) for index, entry in enumerate(entries)])
        if entries:
            choices.current(0)
        else:
            choices.set("")
        set_controls()

    def receive_events():
        nonlocal busy
        while not events.empty():
            kind, data = events.get_nowait()
            if kind == "progress":
                count, attempts = data
                bar["value"] = count
                info.set(f"已发送 {count}/{IMAGE_BYTES} B · {attempts} 次发包"
                         if count < IMAGE_BYTES else "数据已发完，正在等待价签校验和刷新…")
                continue
            busy = False
            set_controls()
            if kind == "done":
                set_history([])
                info.set(f"价签刷新完成 · 传输号 {data}")
            elif kind == "history":
                set_history(data)
                info.set(f"读到 {len(data)} 张旧图" if data else "价签还没有旧图")
            else:
                info.set("操作未完成")
                messagebox.showerror("图片更新", data, parent=root)
        root.after(120, receive_events)

    editing = ttk.Frame(frame)
    editing.grid(sticky="ew", pady=(10, 4))
    editing.columnconfigure(1, weight=1)
    choose = ttk.Button(editing, text="选图", command=select)
    choose.grid(row=0, column=0, sticky="w")
    palette = ttk.Combobox(editing, state="readonly", width=14, values=MODE_LABELS)
    palette.current(0)
    palette.grid(row=0, column=1, sticky="w", padx=(8, 0))
    palette.bind("<<ComboboxSelected>>", lambda _event: update_preview())
    flip = ttk.Checkbutton(editing, text="旋转 180°", variable=rotated, command=rotate)
    flip.grid(row=0, column=2, columnspan=2, sticky="e")
    ttk.Label(editing, text="缩放").grid(row=1, column=0, sticky="w", pady=8)
    slider = ttk.Scale(editing, from_=-2, to=3, variable=slider_value,
                       command=lambda value: set_zoom(float(value)))
    slider.grid(row=1, column=1, sticky="ew", padx=(8, 0))
    ttk.Label(editing, textvariable=zoom_label, width=6, anchor="e").grid(row=1, column=2, padx=8)
    fit = ttk.Button(editing, text="适合画布", command=fit_crop)
    fit.grid(row=1, column=3, sticky="e")

    transfers = ttk.Frame(frame)
    transfers.grid(sticky="ew")
    transfers.columnconfigure(1, weight=1)
    ttk.Label(transfers, textvariable=info, wraplength=shown_width * 2 - 10).grid(
        row=0, column=0, columnspan=3, sticky="w")
    bar = ttk.Progressbar(transfers, maximum=IMAGE_BYTES)
    bar.grid(row=1, column=0, columnspan=2, sticky="ew", padx=(0, 8), pady=8)
    push = ttk.Button(transfers, text="更新价签", command=push_current)
    push.grid(row=1, column=2, sticky="e")
    history = ttk.Button(transfers, text="读取旧图列表", command=lambda: start("history"))
    history.grid(row=2, column=0, sticky="w")
    choices = ttk.Combobox(transfers, state="readonly", width=23)
    choices.grid(row=2, column=1, sticky="ew", padx=8)
    restore = ttk.Button(transfers, text="切换到旧图", command=restore_selected)
    restore.grid(row=2, column=2, sticky="e")

    crop.bind("<MouseWheel>", wheel)
    crop.bind("<Button-4>", wheel)
    crop.bind("<Button-5>", wheel)
    crop.bind("<ButtonPress-1>", begin_drag)
    crop.bind("<B1-Motion>", move_drag)
    crop.bind("<ButtonRelease-1>", end_drag)
    set_controls()
    receive_events()
    root.mainloop()


def main():
    parser = argparse.ArgumentParser(description="VUSION GU440 价签图片与固件更新")
    parser.add_argument("--probe", help="指定 CMSIS-DAP 序列号")
    parser.add_argument("--frequency", default=100_000, type=int, help="SWD Hz")
    commands = parser.add_subparsers(dest="command")
    commands.add_parser("gui", help="打开上位机窗口")
    pack = commands.add_parser("pack", help="生成可发送的价签图片文件")
    pack.add_argument("image", type=Path)
    pack.add_argument("output", type=Path)
    pack.add_argument("--preview", type=Path)
    push = commands.add_parser("push", help="经 nRF51822 推送图片并确认全刷")
    push.add_argument("image", type=Path)
    status = commands.add_parser("status", help="查询指定传输号的价签状态")
    status.add_argument("transfer_id", type=int)
    commands.add_parser("history", help="列出价签保留的旧图，最新在前")
    restore = commands.add_parser("restore", help="切换到列表中的旧图并确认全刷")
    restore.add_argument("number", type=int, choices=(1, 2, 3))
    commands.add_parser("firmware-status", help="查询价签无线固件更新状态")
    update = commands.add_parser("firmware-update", help="传输、验证并安装价签固件")
    update.add_argument("firmware", type=Path)
    update.add_argument("--key-file", required=True, type=Path, help="该价签的 16 字节 OTA 密钥文件")
    update.add_argument("--confirm", required=True, action="store_true", help="确认安装此固件")
    for command in (pack, push):
        command.add_argument("--rotate", action="store_true", help="旋转 180 度")
        command.add_argument("--mode", choices=MODES, help="栅格图片的颜色模式")
    args = parser.parse_args()
    if args.command is None or args.command == "gui":
        show_gui(args.probe, args.frequency)
    elif args.command == "pack":
        data = convert(args.image, args.rotate, args.mode)
        with args.output.open("xb") as output:
            output.write(data)
        if args.preview:
            with args.preview.open("xb") as output:
                preview(data).save(output, format="PNG")
        print(f"{args.output} · {len(data)} B")
    elif args.command == "firmware-update":
        from firmware_image import FW_BYTES, load_firmware, load_key

        data = load_firmware(args.firmware)
        key = load_key(args.key_file)

        def progress(count, attempts):
            print(f"FW_PROGRESS {count}/{FW_BYTES} attempts={attempts}", flush=True)

        with connect(args.probe, args.frequency) as link:
            result = link.firmware_update(data, key, progress)
            print(f"FW_INSTALLED transfer={result.transfer_id} crc={result.crc:08X}", flush=True)
    else:
        with connect(args.probe, args.frequency) as link:
            if args.command == "status":
                print(f"PHASE {link.query(args.transfer_id)}")
            elif args.command == "firmware-status":
                result = link.firmware_status()
                print(f"FW_STATUS state={result.state} transfer={result.transfer_id} "
                      f"crc={result.crc:08X} received={result.received}")
            elif args.command == "push":
                def progress(count, attempts):
                    print(f"PROGRESS {count}/{IMAGE_BYTES} attempts={attempts}", flush=True)

                result = link.push(convert(args.image, args.rotate, args.mode), progress)
                print(f"REFRESHED transfer={result.finished_id} attempts={result.attempts}", flush=True)
            elif args.command == "history":
                for index, entry in enumerate(link.history()):
                    print(history_label(index, entry))
            elif args.command == "restore":
                entries = link.history()
                if args.number > len(entries):
                    raise ValueError(f"价签只有 {len(entries)} 张旧图。")
                result = link.restore(entries[args.number - 1])
                print(f"REFRESHED transfer={result.finished_id} attempts={result.attempts}", flush=True)


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print(f"价签更新：{error}", file=sys.stderr)
        raise SystemExit(1) from error
