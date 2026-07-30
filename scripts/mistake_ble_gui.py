#!/usr/bin/env python3
"""InkSight 错题本 BLE 推送工具（Windows/Tkinter）。"""

from __future__ import annotations

import asyncio
import json
import queue
import struct
import sys
import threading
import time
import tkinter as tk
from datetime import datetime
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

try:
    from PIL import Image, ImageOps, ImageTk
except ImportError as exc:
    raise SystemExit("缺少 Pillow，请执行：python -m pip install Pillow") from exc

try:
    from bleak import BleakClient, BleakScanner
except ImportError:
    BleakClient = None
    BleakScanner = None


DEVICE_NAME = "InkSight-Mistake"
APP_VERSION = "v2 原生渲染版"
RX_UUID = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
TX_UUID = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"
WIDTH = 400
HEIGHT = 300
RAW_IMAGE_SIZE = WIDTH * HEIGHT // 8
RECV_BUFFER_SIZE = 16_384
REPO_ROOT = Path(__file__).resolve().parent.parent
BACKEND_ROOT = REPO_ROOT / "backend"
MISTAKE_MODE_PATH = BACKEND_ROOT / "core" / "modes" / "builtin" / "mistake.json"
# ESP32 当前 MistakeHeader 是 34 字节字段 + 2 字节尾部对齐。
HEADER_FORMAT = "<4sHHIIHBBI10s2x"
HEADER_SIZE = struct.calcsize(HEADER_FORMAT)


def render_question(
    text: str,
    source_image: Path | None = None,
    category: str = "未分类",
    difficulty: int = 2,
) -> Image.Image:
    if source_image:
        canvas = Image.new("L", (WIDTH, HEIGHT), 255)
        with Image.open(source_image) as original:
            image = ImageOps.exif_transpose(original).convert("L")
            image.thumbnail((WIDTH - 24, HEIGHT - 24), Image.Resampling.LANCZOS)
            x = (WIDTH - image.width) // 2
            y = (HEIGHT - image.height) // 2
            canvas.paste(image, (x, y))
        # 连续色调图片才需要抖动。
        return canvas.convert("1", dither=Image.Dither.FLOYDSTEINBERG)

    # 直接调用 InkSight 生产环境使用的 JSON 模式渲染器。
    if str(BACKEND_ROOT) not in sys.path:
        sys.path.insert(0, str(BACKEND_ROOT))
    from core.json_renderer import render_json_mode

    with MISTAKE_MODE_PATH.open("r", encoding="utf-8") as mode_file:
        mode_def = json.load(mode_file)
    difficulty_label = {1: "简单", 2: "中等", 3: "困难"}.get(difficulty, "中等")
    content = dict(mode_def.get("content", {}).get("static_data", {}))
    content.update(
        {
            "question": text.strip() or "请输入题目",
            "options": [],
            "answer": "",
            "explanation": "",
            "category": category.strip() or "未分类",
            "difficulty": difficulty_label,
        }
    )
    now = datetime.now()
    return render_json_mode(
        mode_def,
        content,
        date_str=f"{now.month}月{now.day}日",
        weather_str="",
        battery_pct=100,
        time_str=now.strftime("%H:%M"),
        screen_w=WIDTH,
        screen_h=HEIGHT,
        colors=2,
        language="zh",
    )


def build_packet(image: Image.Image, category: str, difficulty: int) -> bytes:
    raw = image.tobytes()
    if len(raw) != RAW_IMAGE_SIZE:
        raise ValueError(f"位图大小错误：{len(raw)}，应为 {RAW_IMAGE_SIZE}")
    category_bytes = category.encode("utf-8")
    if len(category_bytes) > 0xFFFF:
        raise ValueError("分类名称过长")
    flags = 0x02 if category_bytes else 0
    header = struct.pack(
        HEADER_FORMAT,
        b"IMS1",
        WIDTH,
        HEIGHT,
        len(raw),
        0,  # 当前 16KB 固件缓冲区只发送题目，不附带答案。
        len(category_bytes),
        difficulty,
        flags,
        int(time.time()),
        b"\0" * 10,
    )
    packet = header + category_bytes + raw
    if len(packet) > RECV_BUFFER_SIZE:
        raise ValueError(f"数据包 {len(packet)} 字节，超过设备 16KB 接收缓冲区")
    return packet


class MistakeGui(tk.Tk):
    def __init__(self) -> None:
        super().__init__()
        self.title(f"InkSight 错题推送 · {APP_VERSION}")
        self.geometry("880x620")
        self.minsize(820, 560)
        self.source_image: Path | None = None
        self.preview_image = render_question("")
        self.preview_tk: ImageTk.PhotoImage | None = None
        self.devices: dict[str, str] = {}
        self.events: queue.Queue[tuple[str, object]] = queue.Queue()
        self.busy = False
        self._build_ui()
        self.after(100, self._poll_events)
        self._refresh_preview()

    def _build_ui(self) -> None:
        root = ttk.Frame(self, padding=14)
        root.pack(fill=tk.BOTH, expand=True)
        root.columnconfigure(0, weight=1)
        root.columnconfigure(1, weight=1)
        root.rowconfigure(0, weight=1)

        editor = ttk.LabelFrame(root, text="题目", padding=12)
        editor.grid(row=0, column=0, sticky="nsew", padx=(0, 8))
        editor.columnconfigure(1, weight=1)
        editor.rowconfigure(1, weight=1)

        ttk.Label(editor, text="分类").grid(row=0, column=0, sticky="w")
        self.category = ttk.Entry(editor)
        self.category.insert(0, "未分类")
        self.category.grid(row=0, column=1, sticky="ew", padx=(8, 0))

        self.text = tk.Text(editor, height=12, wrap=tk.WORD, font=("Microsoft YaHei UI", 12))
        self.text.insert("1.0", "请输入要推送的题目")
        self.text.grid(row=1, column=0, columnspan=2, sticky="nsew", pady=10)
        self.text.bind("<KeyRelease>", lambda _event: self._on_text_changed())

        options = ttk.Frame(editor)
        options.grid(row=2, column=0, columnspan=2, sticky="ew")
        ttk.Label(options, text="难度").pack(side=tk.LEFT)
        self.difficulty = ttk.Combobox(
            options, values=("1 - 简单", "2 - 中等", "3 - 困难"), state="readonly", width=10
        )
        self.difficulty.current(1)
        self.difficulty.pack(side=tk.LEFT, padx=8)
        ttk.Button(options, text="选择图片", command=self._choose_image).pack(side=tk.LEFT, padx=4)
        ttk.Button(options, text="使用文字", command=self._use_text).pack(side=tk.LEFT, padx=4)

        preview = ttk.LabelFrame(root, text="电子墨水屏预览（400×300）", padding=12)
        preview.grid(row=0, column=1, sticky="nsew", padx=(8, 0))
        preview.columnconfigure(0, weight=1)
        preview.rowconfigure(0, weight=1)
        self.preview_label = ttk.Label(preview, anchor=tk.CENTER)
        self.preview_label.grid(row=0, column=0, sticky="nsew")
        self.source_label = ttk.Label(preview, text=f"来源：文字 · {APP_VERSION}")
        self.source_label.grid(row=1, column=0, pady=(8, 0))

        connection = ttk.LabelFrame(root, text="设备与发送", padding=12)
        connection.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(14, 0))
        connection.columnconfigure(1, weight=1)
        ttk.Label(connection, text="BLE 设备").grid(row=0, column=0)
        self.device_box = ttk.Combobox(connection, state="readonly")
        self.device_box.grid(row=0, column=1, sticky="ew", padx=8)
        self.scan_button = ttk.Button(connection, text="扫描", command=self._scan)
        self.scan_button.grid(row=0, column=2, padx=4)
        self.send_button = ttk.Button(connection, text="推送题目", command=self._send)
        self.send_button.grid(row=0, column=3, padx=(4, 0))

        self.progress = ttk.Progressbar(connection, maximum=100)
        self.progress.grid(row=1, column=0, columnspan=4, sticky="ew", pady=(10, 4))
        self.status = ttk.Label(connection, text="准备就绪")
        self.status.grid(row=2, column=0, columnspan=4, sticky="w")

    def _on_text_changed(self) -> None:
        if self.source_image is None:
            self._refresh_preview()

    def _choose_image(self) -> None:
        filename = filedialog.askopenfilename(
            title="选择题目图片",
            filetypes=(("图片", "*.png;*.jpg;*.jpeg;*.bmp;*.webp"), ("所有文件", "*.*")),
        )
        if filename:
            self.source_image = Path(filename)
            self.source_label.config(text=f"来源：{self.source_image.name}")
            self._refresh_preview()

    def _use_text(self) -> None:
        self.source_image = None
        self.source_label.config(text=f"来源：文字 · {APP_VERSION}")
        self._refresh_preview()

    def _refresh_preview(self) -> None:
        try:
            self.preview_image = render_question(
                self.text.get("1.0", tk.END),
                self.source_image,
                self.category.get(),
                self.difficulty.current() + 1,
            )
            display = self.preview_image.convert("RGB").resize((400, 300))
            self.preview_tk = ImageTk.PhotoImage(display)
            self.preview_label.config(image=self.preview_tk)
        except Exception as exc:
            self.status.config(text=f"预览失败：{exc}")

    def _set_busy(self, busy: bool, status: str) -> None:
        self.busy = busy
        state = tk.DISABLED if busy else tk.NORMAL
        self.scan_button.config(state=state)
        self.send_button.config(state=state)
        self.status.config(text=status)

    def _run_async(self, coroutine) -> None:
        def runner() -> None:
            try:
                asyncio.run(coroutine)
            except Exception as exc:
                self.events.put(("error", str(exc)))

        threading.Thread(target=runner, daemon=True).start()

    def _scan(self) -> None:
        if BleakScanner is None:
            messagebox.showerror("缺少依赖", "请先执行：python -m pip install bleak")
            return
        self._set_busy(True, "正在扫描 BLE 设备…")
        self.progress["value"] = 0
        self._run_async(self._scan_async())

    async def _scan_async(self) -> None:
        found = await BleakScanner.discover(timeout=6.0, return_adv=True)
        devices: dict[str, str] = {}
        for address, (device, advertisement) in found.items():
            name = device.name or advertisement.local_name or ""
            if name == DEVICE_NAME or DEVICE_NAME.lower() in name.lower():
                devices[f"{name}  ({address})"] = address
        self.events.put(("scan_done", devices))

    def _send(self) -> None:
        if BleakClient is None:
            messagebox.showerror("缺少依赖", "请先执行：python -m pip install bleak")
            return
        label = self.device_box.get()
        address = self.devices.get(label)
        if not address:
            messagebox.showwarning("未选择设备", "请先扫描并选择 InkSight-Mistake")
            return
        self._refresh_preview()
        try:
            packet = build_packet(
                self.preview_image,
                self.category.get().strip(),
                self.difficulty.current() + 1,
            )
        except Exception as exc:
            messagebox.showerror("打包失败", str(exc))
            return
        self._set_busy(True, f"正在连接并发送 {len(packet)} 字节…")
        self.progress["value"] = 0
        self._run_async(self._send_async(address, packet))

    async def _send_async(self, address: str, packet: bytes) -> None:
        async with BleakClient(address, timeout=15.0) as client:
            if not client.is_connected:
                raise RuntimeError("BLE 连接失败")
            displayed = asyncio.Event()
            device_result = {"message": ""}

            def on_notification(_sender, data: bytearray) -> None:
                message = bytes(data).decode("utf-8", errors="replace").strip()
                device_result["message"] = message
                if message.startswith(("DISPLAYED:", "ERROR:")):
                    displayed.set()

            await client.start_notify(TX_UUID, on_notification)
            chunk_size = max(20, min(240, client.mtu_size - 3))
            try:
                characteristic = client.services.get_characteristic(RX_UUID)
                if characteristic and characteristic.max_write_without_response_size:
                    chunk_size = min(
                        chunk_size, characteristic.max_write_without_response_size
                    )
            except Exception:
                pass
            total = len(packet)
            for offset in range(0, total, chunk_size):
                chunk = packet[offset : offset + chunk_size]
                await client.write_gatt_char(RX_UUID, chunk, response=False)
                percent = min(100, int((offset + len(chunk)) * 100 / total))
                self.events.put(("progress", percent))
                # 每批稍作让步，避免 ESP32 的 NimBLE 接收队列被瞬间灌满。
                if offset and (offset // chunk_size) % 12 == 0:
                    await asyncio.sleep(0.02)
            try:
                await asyncio.wait_for(displayed.wait(), timeout=20.0)
            except TimeoutError as exc:
                raise RuntimeError("设备未确认保存/显示，请保持连接并重试") from exc
            result = device_result["message"]
            if result.startswith("ERROR:"):
                raise RuntimeError(f"设备拒绝数据：{result}")
            await client.stop_notify(TX_UUID)
        self.events.put(("send_done", f"{len(packet)} 字节，{result}"))

    def _poll_events(self) -> None:
        try:
            while True:
                kind, payload = self.events.get_nowait()
                if kind == "progress":
                    self.progress["value"] = int(payload)
                    self.status.config(text=f"正在发送… {payload}%")
                elif kind == "scan_done":
                    self.devices = dict(payload)
                    labels = list(self.devices)
                    self.device_box["values"] = labels
                    if labels:
                        self.device_box.current(0)
                        self._set_busy(False, f"找到 {len(labels)} 台错题本设备")
                    else:
                        self._set_busy(False, "没有找到 InkSight-Mistake，请确认设备在等待页")
                elif kind == "send_done":
                    self.progress["value"] = 100
                    self._set_busy(False, f"设备确认完成：{payload}")
                    messagebox.showinfo("推送成功", f"设备确认完成：{payload}")
                elif kind == "error":
                    self._set_busy(False, f"操作失败：{payload}")
                    messagebox.showerror("操作失败", str(payload))
        except queue.Empty:
            pass
        self.after(100, self._poll_events)


def main() -> None:
    app = MistakeGui()
    app.mainloop()


if __name__ == "__main__":
    main()
