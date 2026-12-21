#!/usr/bin/env python3
"""Lazno vozilo za rucno testiranje aplikacije. Radi na Linuxu i Windowsu (Python 3.8+).

Salje HELLO i STAT kao pravo vozilo (docs/architecture/app-interface.md), odgovara na START i STOP,
a komandama se izazivaju upozorenja, greske i prekid veze. Simulator vozila (#76).
Kad aplikacija zatvori vezu, vozilo staje i ponovo se spaja svakih 5 s (HELLO CONN=2, 3...).

Dok vozi (poslije START), vozilo prolazi kroz sva stanja iz app-interface.md (4.2, 4.3):
    NAV: NAV_CRUISE, povremeno prepreka NAV_SLOW (REASON=OBSTACLE) -> NAV_AVOID -> nazad,
         a ispod 30 % baterije vozi sporije: NAV_SLOW REASON=BAT
    TUR: SEARCH -> TRACK -> AIM -> FIRE -> COOLDOWN -> SEARCH (AIM ceka da top bude napunjen)
    GUN: CHARGE (punjenje), READY (VCAP=40.0), FIRE (ispaljivanje)
    Na STOP i FAILSAFE: NAV_IDLE i TUR IDLE.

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
    t = meta: top se odmah napuni, a kula odmah krene TRACK -> AIM -> FIRE -> COOLDOWN
    o = prepreka: odmah NAV_SLOW -> NAV_AVOID -> nazad na voznju
    a = automatski meta i prepreke: iskljuci / ponovo a = ukljuci (pocetno ukljuceno)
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
# Koliko traje svako stanje kule (s). AIM traje bar ovoliko, a dalje ceka da top bude napunjen.
# FIRE i AIM traju duze od 1 s, da ih uhvati bar jedan STAT i da se vide u panelu aplikacije.
TUR_S = {"SEARCH": 5, "TRACK": 2, "AIM": 1.5, "FIRE": 1.2, "COOLDOWN": 3}
OBSTACLE_EVERY_S = 12  # dok vozi, prepreka otprilike ovoliko cesto
SLOW_S = 1.5           # NAV_SLOW zbog prepreke, pa NAV_AVOID
AVOID_S = 2            # NAV_AVOID, pa nazad na voznju
VCAP_FULL = 40.0       # top je napunjen (GUN: READY)
CHARGE_V_PER_S = 3.7   # punjenje topa po sekundi (oko 11 s do punog)
LOW_PCT = 30       # ispod ovoga WARN BAT: LOW (FR-13)
CRITICAL_PCT = 5   # na ovome i ispod ERROR BAT: CRITICAL i FAILSAFE (FR-13)

start = time.monotonic()
lock = threading.RLock()  # cuva stanje i slanje, da se poruke iz razlicitih niti ne ispreplicu
st = {"mode": "IDLE", "nav": "NAV_IDLE", "tur": "IDLE", "bat": 100, "vcap": 0.0,
      "paused": False, "slow": False, "running": True, "auto": True,
      "sock": None, "conn": 0, "lost_at": None, "link_failsafe": False,
      "next_stat": 0.0,
      "gun_ready": False,     # top napunjen (poslao READY), ceka FIRE
      "obstacle": None,      # None, "SLOW" ili "AVOID": gdje je vozilo u zaobilazenju prepreke
      "tur_next": 0.0,       # kad kula prelazi u sljedece stanje
      "nav_next": 0.0}       # kad je sljedeci korak prepreke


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
    """Vozilo staje: obje masine u IDLE, top razoruzan. Vraca sta je stalo, za announce_idle."""
    moving, aiming = st["nav"] != "NAV_IDLE", st["tur"] != "IDLE"
    st.update(mode=mode, nav="NAV_IDLE", tur="IDLE", vcap=0.0, gun_ready=False, obstacle=None)
    return moving, aiming


def announce_idle(moving, aiming):
    """Svaka promjena stanja masine ide u log (app-interface.md, 4.3), pa i povratak u IDLE."""
    if moving:
        send_log("INFO", "NAV", "STATE=NAV_IDLE")
    if aiming:
        send_log("INFO", "TUR", "STATE=IDLE")


def drive_state():
    """Normalna voznja: ispod 30 % baterije PWM je ogranicen na 50 % (FR-13), pa vozilo ide sporije."""
    if st["bat"] < LOW_PCT:
        return "NAV_SLOW", "STATE=NAV_SLOW REASON=BAT"
    return "NAV_CRUISE", "STATE=NAV_CRUISE"


def set_nav(nav, body):
    st["nav"] = nav
    send_log("INFO", "NAV", body)


def set_tur(tur, now, body=None):
    st["tur"] = tur
    st["tur_next"] = now + TUR_S[tur] if tur in TUR_S else float("inf")
    send_log("INFO", "TUR", body or "STATE=" + tur)


def tur_track(now):
    set_tur("TRACK", now, "STATE=TRACK DIST=%d ANGLE=%d"
            % (random.randint(300, 1200), random.randint(-90, 90)))


def gun_charge():
    st["gun_ready"] = False
    send_log("INFO", "GUN", "CHARGE VCAP=%.1f" % st["vcap"])


def gun_full():
    st.update(vcap=VCAP_FULL, gun_ready=True)
    send_log("INFO", "GUN", "READY VCAP=%.1f" % VCAP_FULL)


def obstacle_start(now):
    st["obstacle"] = "SLOW"
    st["nav_next"] = now + SLOW_S
    set_nav("NAV_SLOW", "STATE=NAV_SLOW REASON=OBSTACLE DIST=%d" % random.randint(400, 700))


def battery_low_drive():
    """Baterija je pala ispod 30 % dok vozi: vozilo prelazi na sporu voznju (ako ne zaobilazi prepreku)."""
    if st["mode"] == "RUN" and st["obstacle"] is None and st["nav"] == "NAV_CRUISE":
        set_nav(*drive_state())


def battery_critical():
    """Kao pravo vozilo kad baterija postane kriticna: CRITICAL, FAILSAFE i stajanje (app-interface.md, 4.3)."""
    send_log("ERROR", "BAT", "CRITICAL BAT=%d VBAT=%.2f" % (st["bat"], vbat(st["bat"])))
    send_log("ERROR", "SYS", "FAILSAFE REASON=BAT")
    announce_idle(*stop_all("FAILSAFE"))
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
        battery_low_drive()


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
                nav, nav_body = drive_state()
                st.update(mode="RUN", nav=nav, tur="SEARCH", tur_next=now + TUR_S["SEARCH"],
                          obstacle=None, nav_next=now + OBSTACLE_EVERY_S)
                send_log("INFO", "SYS", "CMD=START RES=OK")
                send_log("INFO", "NAV", nav_body)
                send_log("INFO", "TUR", "STATE=SEARCH")
                gun_charge()
                if st["slow"]:
                    st["next_stat"] = now + SLOW_START_S
                else:
                    send_stat()
        elif cmd == "STOP":
            stopped = stop_all("IDLE")
            send_log("INFO", "SYS", "CMD=STOP RES=OK")
            announce_idle(*stopped)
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


def step_turret(now):
    """Kula: SEARCH -> TRACK -> AIM -> FIRE -> COOLDOWN -> SEARCH."""
    tur = st["tur"]
    if tur == "SEARCH":
        if st["auto"]:
            tur_track(now)
        else:
            st["tur_next"] = now + 0.2  # bez automatike kula trazi dok ne stigne t
    elif tur == "TRACK":
        set_tur("AIM", now)
    elif tur == "AIM":
        if st["gun_ready"]:
            set_tur("FIRE", now)
            send_log("INFO", "GUN", "FIRE VCAP=%.1f" % (st["vcap"] - 0.2))
            st.update(vcap=0.0, gun_ready=False)  # kondenzator se isprazni u kalem
        else:
            st["tur_next"] = now + 0.2  # nisani dok se top ne napuni
    elif tur == "FIRE":
        set_tur("COOLDOWN", now)
        gun_charge()
    elif tur == "COOLDOWN":
        set_tur("SEARCH", now)


def step_obstacle(now):
    """Prepreka: NAV_SLOW (REASON=OBSTACLE) -> NAV_AVOID -> nazad na voznju."""
    if st["obstacle"] is None:
        if st["auto"]:
            obstacle_start(now)
        else:
            st["nav_next"] = now + 0.2
    elif st["obstacle"] == "SLOW":
        st["obstacle"] = "AVOID"
        st["nav_next"] = now + AVOID_S
        set_nav("NAV_AVOID", "STATE=NAV_AVOID DIST=%d" % random.randint(150, 300))
    else:
        st["obstacle"] = None
        st["nav_next"] = now + OBSTACLE_EVERY_S
        set_nav(*drive_state())


def tick(now):
    with lock:
        if st["paused"]:
            return
        if st["mode"] == "RUN":
            if now >= st["tur_next"]:
                step_turret(now)
            if now >= st["nav_next"]:
                step_obstacle(now)
        if now >= st["next_stat"]:
            if st["mode"] == "RUN" and not st["gun_ready"] and st["tur"] != "FIRE":
                st["vcap"] = min(VCAP_FULL, st["vcap"] + CHARGE_V_PER_S)
                if st["vcap"] >= VCAP_FULL:
                    gun_full()
            send_stat()


def keyboard():
    for line in sys.stdin:
        k = line.strip().lower()
        with lock:
            if k == "w":
                st["bat"] = 29
                send_log("WARN", "BAT", "LOW BAT=29 VBAT=%.2f" % vbat(29))
                battery_low_drive()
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
            elif k == "t":
                if st["mode"] != "RUN":
                    print("Meta radi samo dok vozilo vozi (prvo START).")
                elif st["tur"] != "SEARCH":
                    print("Kula je vec u ciklusu (%s), sacekaj SEARCH." % st["tur"])
                else:
                    if not st["gun_ready"]:
                        gun_full()
                    tur_track(time.monotonic())
            elif k == "o":
                if st["mode"] != "RUN":
                    print("Prepreka radi samo dok vozilo vozi (prvo START).")
                elif st["obstacle"] is not None:
                    print("Vozilo vec zaobilazi prepreku.")
                else:
                    obstacle_start(time.monotonic())
            elif k == "a":
                st["auto"] = not st["auto"]
                print("Automatski meta i prepreke UKLJUCENI." if st["auto"]
                      else "Automatski meta i prepreke ISKLJUCENI (samo t i o).")
            elif k == "q":
                break
    st["running"] = False


def main():
    print("Spajam se na %s:%d ..." % (HOST, PORT))
    if not connect():
        print("Nije uspjelo spajanje. Da li je aplikacija pokrenuta?")
        sys.exit(1)
    print("Spojeno. Komande: w e n b f p s t o a q (slovo pa Enter).")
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
