#!/usr/bin/env python3
"""Lazno vozilo za rucno testiranje aplikacije. Radi na Linuxu i Windowsu (Python 3.8+).

Salje HELLO i STAT kao pravo vozilo (docs/architecture/app-interface.md), odgovara na START i STOP,
a komandama se izazivaju upozorenja, greske i prekid veze. Pocetak simulatora vozila (#76).

Pokretanje iz foldera app, dok aplikacija radi:
    python3 tools/lazno_vozilo.py                  (Linux, macOS)
    python tools/lazno_vozilo.py                   (Windows)
    python3 tools/lazno_vozilo.py 192.168.1.10 8084  (aplikacija na drugom racunaru)

Komande (slovo pa Enter):
    w = upozorenje baterije (WARN)     e = greska topa (ERROR)      n = neispravan red
    b = baterija -10 %                 f = kriticna baterija -> FAILSAFE
    p = pauza (vozilo cuti, aplikacija za 3 s javlja prekid) / ponovo p = nastavi
    s = spori start: poslije RES=OK vozilo 3 s ne salje STAT, pa tek onda MODE=RUN / ponovo s = iskljuci
    q = izlaz (vozilo zatvara konekciju)
"""
import random
import socket
import sys
import threading
import time

HOST = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 8084

start = time.monotonic()
lock = threading.Lock()
st = {"mode": "IDLE", "nav": "NAV_IDLE", "tur": "IDLE", "bat": 100, "vcap": 0.0, "paused": False, "running": True,
      "slow": False, "run_at": None}


def send_raw(sock, text):
    with lock:
        sock.sendall((text + "\n").encode("ascii"))
    print("  -> " + text)


def send_log(sock, level, module, body):
    send_raw(sock, "[%.1fs] %s %s: %s" % (time.monotonic() - start, level, module, body))


def send_stat(sock):
    vbat = 3.9 + 2.5 * st["bat"] / 100
    send_log(sock, "INFO", "SYS", "STAT MODE=%s NAV=%s TUR=%s BAT=%d VBAT=%.2f VCAP=%.1f"
             % (st["mode"], st["nav"], st["tur"], st["bat"], vbat, st["vcap"]))


def set_mode(sock, mode):
    st["mode"] = mode
    if mode == "RUN":
        st["nav"], st["tur"] = "NAV_CRUISE", "SEARCH"
        send_log(sock, "INFO", "NAV", "STATE=NAV_CRUISE")
        send_log(sock, "INFO", "TUR", "STATE=SEARCH")
    else:
        st["nav"], st["tur"], st["vcap"] = "NAV_IDLE", "IDLE", 0.0


def handle_command(sock, cmd):
    print("<- " + cmd)
    if cmd == "PING":
        return
    if cmd == "START":
        if st["bat"] <= 5:
            send_log(sock, "INFO", "SYS", "CMD=START RES=REJECTED REASON=BAT")
        elif st["mode"] == "RUN":
            send_log(sock, "INFO", "SYS", "CMD=START RES=IGNORED")
        else:
            send_log(sock, "INFO", "SYS", "CMD=START RES=OK")
            if st["slow"]:
                st["run_at"] = time.monotonic() + 3
            else:
                set_mode(sock, "RUN")
                send_stat(sock)
    elif cmd == "STOP":
        send_log(sock, "INFO", "SYS", "CMD=STOP RES=OK")
        set_mode(sock, "IDLE")
        send_stat(sock)
    else:
        send_log(sock, "WARN", "SYS", "CMD=UNKNOWN")


def reader(sock):
    buf = b""
    try:
        while st["running"]:
            data = sock.recv(256)
            if not data:
                break
            buf += data
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                handle_command(sock, line.decode("ascii", "replace").rstrip("\r"))
    except OSError:
        pass
    if st["running"]:
        print("Aplikacija je zatvorila konekciju.")
        st["running"] = False


def keyboard(sock):
    for line in sys.stdin:
        k = line.strip().lower()
        if k == "w":
            st["bat"] = 29
            send_log(sock, "WARN", "BAT", "LOW BAT=29 VBAT=5.06")
        elif k == "e":
            send_log(sock, "ERROR", "GUN", "FAULT REASON=NO_RISE")
        elif k == "n":
            send_raw(sock, "ovo nije ispravan red")
        elif k == "b":
            st["bat"] = max(0, st["bat"] - 10)
            print("Baterija: %d %%" % st["bat"])
        elif k == "f":
            st["bat"] = 4
            send_log(sock, "ERROR", "BAT", "CRITICAL BAT=4 VBAT=3.98")
            send_log(sock, "ERROR", "SYS", "FAILSAFE REASON=BAT")
            st.update(mode="FAILSAFE", nav="NAV_IDLE", tur="IDLE", vcap=0.0)
            send_stat(sock)
        elif k == "p":
            st["paused"] = not st["paused"]
            print("PAUZA: vozilo cuti, aplikacija za 3 s javlja prekid." if st["paused"] else "Nastavljam slanje.")
        elif k == "s":
            st["slow"] = not st["slow"]
            print("Spori start UKLJUCEN: STAT MODE=RUN stize 3 s poslije RES=OK." if st["slow"] else "Spori start iskljucen.")
        elif k == "q":
            break
    st["running"] = False


def main():
    print("Spajam se na %s:%d ..." % (HOST, PORT))
    try:
        sock = socket.create_connection((HOST, PORT), timeout=5)
    except OSError:
        print("Nije uspjelo spajanje. Da li je aplikacija pokrenuta?")
        sys.exit(1)
    sock.settimeout(None)

    send_log(sock, "INFO", "SYS", "HELLO DEV=VIHOR FW=0.1 CONN=1")
    send_stat(sock)
    print("Spojeno. Komande: w e n b f p s q (slovo pa Enter).")

    threading.Thread(target=reader, args=(sock,), daemon=True).start()
    threading.Thread(target=keyboard, args=(sock,), daemon=True).start()

    next_stat, next_event = time.monotonic() + 1, time.monotonic() + 5
    try:
        while st["running"]:
            now = time.monotonic()
            if st["run_at"] is not None and now >= st["run_at"]:
                st["run_at"] = None
                set_mode(sock, "RUN")
                send_stat(sock)
                next_stat = now + 1
            if not st["paused"] and st["run_at"] is None and now >= next_stat:
                if st["mode"] == "RUN":
                    st["vcap"] = min(40.0, st["vcap"] + 3.7)
                send_stat(sock)
                next_stat = now + 1
            if not st["paused"] and st["mode"] == "RUN" and now >= next_event:
                if st["tur"] == "TRACK":
                    st["tur"] = "SEARCH"
                    send_log(sock, "INFO", "TUR", "STATE=SEARCH")
                else:
                    st["tur"] = "TRACK"
                    send_log(sock, "INFO", "TUR", "STATE=TRACK DIST=%d ANGLE=%d"
                             % (random.randint(300, 1200), random.randint(-90, 90)))
                next_event = now + 5
            time.sleep(0.05)
    except (KeyboardInterrupt, OSError):
        pass
    st["running"] = False
    sock.close()
    print("Vozilo je zatvorilo konekciju.")


if __name__ == "__main__":
    main()
