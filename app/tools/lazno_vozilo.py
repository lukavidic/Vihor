#!/usr/bin/env python3
"""Lazno vozilo za rucno testiranje aplikacije. Radi na Linuxu i Windowsu (Python 3.8+).

Salje HELLO i STAT kao pravo vozilo (docs/architecture/app-interface.md), odgovara na START i STOP,
a komandama se izazivaju upozorenja, greske i prekid veze. Pocetak simulatora vozila (#76).
Kad aplikacija zatvori vezu, vozilo staje i ponovo se spaja svakih 5 s (HELLO CONN=2, 3...).

Pokretanje iz foldera app, dok aplikacija radi:
    python3 tools/lazno_vozilo.py                  (Linux, macOS)
    python tools/lazno_vozilo.py                   (Windows)
    python3 tools/lazno_vozilo.py 192.168.1.10 8084  (aplikacija na drugom racunaru)

Komande (slovo pa Enter):
    w = upozorenje baterije (WARN)     e = greska topa (ERROR)      n = neispravan red
    b = baterija -10 % (ispod 30 % WARN, na 5 % i manje kao f)
    f = kriticna baterija -> FAILSAFE (vozilo staje, START se odbija)
    p = pauza: vozilo cuti, aplikacija za 3 s prekida vezu, a vozilo se za 5 s ponovo spoji
        (ponovo p prije prekida = nastavi bez prekida)
    s = spori start: prvi STAT poslije RES=OK kasni 2 s / ponovo s = iskljuci
    q = izlaz (vozilo zatvara konekciju)
"""
import random
import socket
import sys
import threading
import time

HOST = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
PORT = int(sys.argv[2]) if len(sys.argv) > 2 else 8084

RETRY_S = 5        # vozilo ponovo pokusava spajanje svakih 5 s (app-interface.md, 5)
SLOW_START_S = 2   # spori start; mora biti manje od 3 s, inace aplikacija prekida vezu
EVENT_S = 5        # dok vozi, TUR naizmjenicno SEARCH / TRACK
LOW_PCT = 30       # ispod ovoga WARN BAT: LOW (FR-13)
CRITICAL_PCT = 5   # na ovome i ispod ERROR BAT: CRITICAL i FAILSAFE (FR-13)

start = time.monotonic()
lock = threading.RLock()  # cuva stanje i slanje, da se poruke iz razlicitih niti ne ispreplicu
st = {"mode": "IDLE", "nav": "NAV_IDLE", "tur": "IDLE", "bat": 100, "vcap": 0.0,
      "paused": False, "slow": False, "running": True,
      "sock": None, "conn": 0, "lost_at": None, "link_failsafe": False,
      "next_stat": 0.0, "next_event": 0.0}


def vbat(bat):
    return 3.9 + 2.5 * bat / 100


def send_raw(text):
    with lock:
        if st["sock"] is None or st["paused"]:
            return
        try:
            st["sock"].sendall((text + "\n").encode("ascii"))
        except OSError:
            return  # prekid primijeti reader, pa se vozilo ponovo spaja
        print("  -> " + text)


def send_log(level, module, body):
    send_raw("[%.1fs] %s %s: %s" % (time.monotonic() - start, level, module, body))


def send_stat():
    send_log("INFO", "SYS", "STAT MODE=%s NAV=%s TUR=%s BAT=%d VBAT=%.2f VCAP=%.1f"
             % (st["mode"], st["nav"], st["tur"], st["bat"], vbat(st["bat"]), st["vcap"]))
    st["next_stat"] = time.monotonic() + 1  # sljedeci tek za 1 s, da ne stignu dva zaredom


def stop_all(mode):
    st.update(mode=mode, nav="NAV_IDLE", tur="IDLE", vcap=0.0)


def battery_critical():
    """Kao pravo vozilo kad baterija postane kriticna: CRITICAL, FAILSAFE i stajanje (app-interface.md, 4.3)."""
    send_log("ERROR", "BAT", "CRITICAL BAT=%d VBAT=%.2f" % (st["bat"], vbat(st["bat"])))
    send_log("ERROR", "SYS", "FAILSAFE REASON=BAT")
    stop_all("FAILSAFE")
    send_stat()


def drain_battery(pct):
    """Smanjuje bateriju i javlja kad predje prag, kao pravo vozilo."""
    old = st["bat"]
    st["bat"] = max(0, old - pct)
    print("Baterija: %d %%" % st["bat"])
    if st["bat"] <= CRITICAL_PCT < old:
        battery_critical()
    elif st["bat"] < LOW_PCT <= old:
        send_log("WARN", "BAT", "LOW BAT=%d VBAT=%.2f" % (st["bat"], vbat(st["bat"])))


def handle_command(cmd):
    print("<- " + cmd)
    if cmd == "PING":
        return
    with lock:
        if cmd == "START":
            if st["bat"] <= 5:
                send_log("INFO", "SYS", "CMD=START RES=REJECTED REASON=BAT")
            elif st["mode"] == "RUN":
                send_log("INFO", "SYS", "CMD=START RES=IGNORED")
            else:
                # Vozilo prelazi u RUN prije nego posalje RES=OK, pa je prvi sljedeci STAT vec MODE=RUN.
                now = time.monotonic()
                st.update(mode="RUN", nav="NAV_CRUISE", tur="SEARCH", next_event=now + EVENT_S)
                send_log("INFO", "SYS", "CMD=START RES=OK")
                send_log("INFO", "NAV", "STATE=NAV_CRUISE")
                send_log("INFO", "TUR", "STATE=SEARCH")
                if st["slow"]:
                    st["next_stat"] = now + SLOW_START_S
                else:
                    send_stat()
        elif cmd == "STOP":
            stop_all("IDLE")
            send_log("INFO", "SYS", "CMD=STOP RES=OK")
            send_stat()
        else:
            send_log("WARN", "SYS", "CMD=UNKNOWN")


def reader(sock):
    buf = b""
    try:
        while True:
            data = sock.recv(256)
            if not data:
                break
            buf += data
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                handle_command(line.decode("ascii", "replace").rstrip("\r"))
    except OSError:
        pass
    with lock:
        if st["sock"] is sock:
            st["sock"] = None  # glavna petlja vidi da veze nema
    sock.close()


def connect():
    """Otvara vezu i salje HELLO (pa poruke o prekidu i STAT). Vraca False ako aplikacija ne slusa."""
    try:
        sock = socket.create_connection((HOST, PORT), timeout=5)
    except OSError:
        return False
    sock.settimeout(None)
    with lock:
        st.update(sock=sock, paused=False, conn=st["conn"] + 1)
        send_log("INFO", "SYS", "HELLO DEV=VIHOR FW=0.1 CONN=%d" % st["conn"])
        if st["lost_at"] is not None:
            if st["link_failsafe"]:
                send_log("ERROR", "SYS", "FAILSAFE REASON=LINK")
            send_log("INFO", "NET", "LINK_RESTORED DOWN=%.1f" % (time.monotonic() - st["lost_at"]))
            st.update(lost_at=None, link_failsafe=False)
        send_stat()
    threading.Thread(target=reader, args=(sock,), daemon=True).start()
    return True


def link_lost():
    """Bez veze vozilo ne smije da vozi: ako je radilo, staje (FAILSAFE) i poslije ceka START."""
    with lock:
        st.update(lost_at=time.monotonic(), paused=False)
        if st["mode"] == "RUN":
            st["link_failsafe"] = True
            stop_all("IDLE")


def tick(now):
    with lock:
        if st["paused"]:
            return
        if now >= st["next_stat"]:
            if st["mode"] == "RUN":
                st["vcap"] = min(40.0, st["vcap"] + 3.7)
            send_stat()
        if st["mode"] == "RUN" and now >= st["next_event"]:
            if st["tur"] == "TRACK":
                st["tur"] = "SEARCH"
                send_log("INFO", "TUR", "STATE=SEARCH")
            else:
                st["tur"] = "TRACK"
                send_log("INFO", "TUR", "STATE=TRACK DIST=%d ANGLE=%d"
                         % (random.randint(300, 1200), random.randint(-90, 90)))
            st["next_event"] = now + EVENT_S


def keyboard():
    for line in sys.stdin:
        k = line.strip().lower()
        with lock:
            if k == "w":
                st["bat"] = 29
                send_log("WARN", "BAT", "LOW BAT=29 VBAT=%.2f" % vbat(29))
            elif k == "e":
                send_log("ERROR", "GUN", "FAULT REASON=NO_RISE")
            elif k == "n":
                send_raw("ovo nije ispravan red")
            elif k == "b":
                drain_battery(10)
            elif k == "f":
                st["bat"] = 4
                battery_critical()
            elif k == "p":
                st["paused"] = not st["paused"]
                print("PAUZA: vozilo cuti, aplikacija za 3 s prekida vezu." if st["paused"] else "Nastavljam slanje.")
            elif k == "s":
                st["slow"] = not st["slow"]
                print("Spori start UKLJUCEN: prvi STAT poslije RES=OK kasni %d s." % SLOW_START_S
                      if st["slow"] else "Spori start iskljucen.")
            elif k == "q":
                break
    st["running"] = False


def main():
    print("Spajam se na %s:%d ..." % (HOST, PORT))
    if not connect():
        print("Nije uspjelo spajanje. Da li je aplikacija pokrenuta?")
        sys.exit(1)
    print("Spojeno. Komande: w e n b f p s q (slovo pa Enter).")
    threading.Thread(target=keyboard, daemon=True).start()

    next_retry = None  # kad veze nema: vrijeme sljedeceg pokusaja spajanja
    try:
        while st["running"]:
            now = time.monotonic()
            if st["sock"] is not None:
                tick(now)
            elif next_retry is None:
                link_lost()
                print("Veza je prekinuta. Vozilo stoji i ponovo se spaja za %d s (q = izlaz)." % RETRY_S)
                next_retry = now + RETRY_S
            elif now >= next_retry:
                if connect():
                    print("Ponovo spojeno (CONN=%d)." % st["conn"])
                    next_retry = None
                else:
                    print("Aplikacija ne odgovara, novi pokusaj za %d s (q = izlaz)." % RETRY_S)
                    next_retry = now + RETRY_S
            time.sleep(0.05)
    except KeyboardInterrupt:
        pass
    st["running"] = False
    with lock:
        sock, st["sock"] = st["sock"], None
    if sock is not None:
        sock.close()
    print("Vozilo je zatvorilo konekciju.")


if __name__ == "__main__":
    main()
