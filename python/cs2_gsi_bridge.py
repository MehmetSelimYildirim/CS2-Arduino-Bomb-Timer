#!/usr/bin/env python3
"""
CS2 Game State Integration (GSI) -> Arduino Seri Port Köprüsü
-------------------------------------------------------------
Counter-Strike 2'nin yerel HTTP sunucusuna (127.0.0.1:3000) gönderdiği
JSON formatındaki oyun durumunu dinler ve bomba olaylarını USB seri port
üzerinden Arduino Uno'ya iletir.

Kullanım:
    python cs2_gsi_bridge.py
    python cs2_gsi_bridge.py --port COM3
    python cs2_gsi_bridge.py --port /dev/ttyUSB0 --baud 115200
"""

import argparse
import json
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import serial
import serial.tools.list_ports

C4_TIMER_SECONDS = 40.0
DEFAULT_HOST = "127.0.0.1"
DEFAULT_HTTP_PORT = 3000
DEFAULT_BAUD = 115200


def find_arduino_port() -> str | None:
    """Bilgisayara bağlı Arduino Uno veya CH340 USB-Seri portunu otomatik bulur."""
    ports = list(serial.tools.list_ports.comports())
    keywords = ("arduino", "ch340", "usb serial", "usb-serial", "ttyacm", "ttyusb")

    for port in ports:
        desc = f"{port.description} {port.manufacturer or ''} {port.device}".lower()
        if any(key in desc for key in keywords):
            return port.device

    if ports:
        return ports[0].device
    return None


class BombBridgeState:
    """CS2 bomba durumunu takip eder ve Arduino'ya yalnızca gerekli komutları gönderir."""

    def __init__(self, ser: serial.Serial | None):
        self.ser = ser
        self.lock = threading.Lock()
        self.state = "idle"  # idle | planted | exploded | defused
        self.plant_monotonic: float | None = None
        self.last_sent_second: int = -1
        self.synced_remaining: float = C4_TIMER_SECONDS

    def send_command(self, cmd: str) -> None:
        line = f"{cmd}\n"
        print(f"[ARDUINO <-] {cmd}")
        if self.ser and self.ser.is_open:
            try:
                self.ser.write(line.encode("ascii"))
                self.ser.flush()
            except serial.SerialException as exc:
                print(f"[HATA] Seri port yazma hatası: {exc}")

    def handle_gsi_payload(self, payload: dict) -> None:
        round_info = payload.get("round", {})
        bomb_status = round_info.get("bomb")  # "planted", "exploded", "defused", None
        round_phase = round_info.get("phase")  # "freezetime", "live", "over"
        countdowns = payload.get("phase_countdowns", {})

        with self.lock:
            # 1. Yeni raund / bekleme modu algılandı
            if round_phase == "freezetime" or (bomb_status is None and round_phase == "live"):
                if self.state != "idle":
                    self.state = "idle"
                    self.plant_monotonic = None
                    self.last_sent_second = -1
                    self.send_command("IDLE")
                return

            # 2. Bomba kuruldu (Planted)
            if bomb_status == "planted":
                now = time.monotonic()

                # CS2 phase_countdowns verisi varsa doğrudan gerçek süreyi al
                ends_in = None
                if countdowns.get("phase") == "bomb" and "phase_ends_in" in countdowns:
                    try:
                        ends_in = float(countdowns["phase_ends_in"])
                    except (TypeError, ValueError):
                        ends_in = None

                if self.state != "planted":
                    self.state = "planted"
                    self.plant_monotonic = now
                    initial_sec = int(round(ends_in)) if ends_in is not None else int(C4_TIMER_SECONDS)
                    initial_sec = max(0, min(45, initial_sec))
                    self.synced_remaining = float(initial_sec)
                    self.last_sent_second = initial_sec
                    self.send_command(f"PLANTED:{initial_sec}")
                else:
                    if ends_in is not None:
                        rem_sec = max(0, int(round(ends_in)))
                        self.synced_remaining = ends_in
                    else:
                        elapsed = now - (self.plant_monotonic or now)
                        rem_sec = max(0, int(round(C4_TIMER_SECONDS - elapsed)))

                    if rem_sec != self.last_sent_second:
                        self.last_sent_second = rem_sec
                        self.send_command(f"TICK:{rem_sec}")
                return

            # 3. Bomba patladı (Exploded)
            if bomb_status == "exploded":
                if self.state != "exploded":
                    self.state = "exploded"
                    self.plant_monotonic = None
                    self.send_command("EXPLODED")
                return

            # 4. Bomba etkisiz hale getirildi (Defused)
            if bomb_status == "defused":
                if self.state != "defused":
                    self.state = "defused"
                    self.plant_monotonic = None
                    self.send_command("DEFUSED")
                return

    def tick_loop(self, stop_event: threading.Event) -> None:
        """CS2 veri paketleri arasında da saniyelik geri sayım senkronizasyonunu korur."""
        while not stop_event.is_set():
            time.sleep(0.2)
            with self.lock:
                if self.state == "planted" and self.plant_monotonic is not None:
                    elapsed = time.monotonic() - self.plant_monotonic
                    rem_sec = max(0, int(round(C4_TIMER_SECONDS - elapsed)))
                    if rem_sec < self.last_sent_second:
                        self.last_sent_second = rem_sec
                        self.send_command(f"TICK:{rem_sec}")


def make_handler(bridge: BombBridgeState):
    class GSIRequestHandler(BaseHTTPRequestHandler):
        def do_POST(self) -> None:
            content_length = int(self.headers.get("Content-Length", 0))
            raw_body = self.rfile.read(content_length)

            try:
                payload = json.loads(raw_body.decode("utf-8"))
                bridge.handle_gsi_payload(payload)
            except json.JSONDecodeError:
                pass

            self.send_response(200)
            self.end_headers()

        def log_message(self, format: str, *args) -> None:
            # HTTP log kirliliğini önle; yalnızca bomba olayları yazdırılır
            return

    return GSIRequestHandler


def main() -> None:
    parser = argparse.ArgumentParser(description="CS2 GSI - Arduino Seri Port Köprüsü")
    parser.add_argument("--port", help="Arduino COM portu (Örn: COM3 veya /dev/ttyUSB0)")
    parser.add_argument("--baud", type=int, default=DEFAULT_BAUD, help="Seri port baud hızı")
    parser.add_argument("--http-port", type=int, default=DEFAULT_HTTP_PORT, help="CS2 GSI HTTP portu")
    parser.add_argument("--dry-run", action="store_true", help="Arduino olmadan konsolda test et")
    args = parser.parse_args()

    ser = None
    if not args.dry_run:
        port_name = args.port or find_arduino_port()
        if not port_name:
            print("[HATA] Arduino portu bulunamadı. --port COMx parametresi ile belirtin.")
            sys.exit(1)

        try:
            print(f"[BAĞLANTI] Arduino açılıyor: {port_name} ({args.baud} baud)...")
            ser = serial.Serial(port_name, args.baud, timeout=1)
            # Arduino Uno seri port açıldığında otomatik sıfırlanır; 2 sn bekle
            time.sleep(2.2)
            print("[BAĞLANTI] Arduino hazır!")
        except serial.SerialException as exc:
            print(f"[HATA] Seri port açılamadı ({port_name}): {exc}")
            sys.exit(1)
    else:
        print("[TEST MODU] Dry-run aktif; komutlar yalnızca ekrana yazdırılacak.")

    bridge = BombBridgeState(ser)
    bridge.send_command("IDLE")

    stop_event = threading.Event()
    ticker = threading.Thread(target=bridge.tick_loop, args=(stop_event,), daemon=True)
    ticker.start()

    server = ThreadingHTTPServer((DEFAULT_HOST, args.http_port), make_handler(bridge))
    print(f"[GSI] CS2 dinleniyor -> http://{DEFAULT_HOST}:{args.http_port}")
    print("[BİLGİ] Durdurmak için Ctrl+C tuşlarına basın.")

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[KAPATILIYOR] Köprü durduruluyor...")
    finally:
        stop_event.set()
        server.server_close()
        if ser and ser.is_open:
            bridge.send_command("IDLE")
            ser.close()


if __name__ == "__main__":
    main()
