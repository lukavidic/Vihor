#!/usr/bin/env python3
"""
server_8084.py - TCP server za test ESP-01 (#65), umjesto PC aplikacije (#75)

Radi ono sto ce raditi aplikacija (docs/architecture/app-interface.md):
  - slusa na portu 8084, prima jedno vozilo (nova veza zamjenjuje staru)
  - ispisuje svaki primljeni red sa vremenom prijema; red koji ne odgovara
    formatu "[vrijeme s] NIVO MOD: tijelo" oznacava sa "?"
  - salje PING svake sekunde
  - ako 3 s ne stigne nista, javlja prekid i zatvara vezu
  - ako HELLO ne stigne 5 s poslije spajanja, zatvara vezu

Pokretanje (Python 3, bez dodatnih paketa):
    python server_8084.py
Komande (otkucati pa Enter):
    start   posalji START          stop   posalji STOP
    x       posalji nepoznatu komandu (FOO)
    ping    zaustavi / nastavi PING (test prekida od 3 s)
    stat    prikazuj / sakrij STAT (podrazumijevano sakriven)
    close   zatvori vezu sa vozilom
    s       stanje servera          q      kraj
"""
import re
import socket
import sys
import threading
import time

PORT = 8084
LINE_RE = re.compile(r"^\[(\d+\.\d)s\] (INFO|WARN|ERROR) ([A-Z]{3}): (.*)$")

lock = threading.Lock()
conn = None              # trenutna veza sa vozilom
conn_id = 0
t_last_rx = 0.0
t_connected = 0.0
hello_seen = False
ping_on = True
show_stat = False
stat_count = 0
last_stat = ""
bad_count = 0
running = True


def now():
    return time.strftime("%H:%M:%S")


def say(text):
    print(f"{now()}  {text}", flush=True)


def close_conn(reason):
    global conn
    with lock:
        c = conn
        conn = None
    if c is not None:
        try:
            c.close()
        except OSError:
            pass
        say(f"--- veza zatvorena: {reason}")


def send(text):
    with lock:
        c = conn
    if c is None:
        say("--- nema vozila, nije poslano")
        return False
    try:
        c.sendall((text + "\n").encode("ascii"))
        return True
    except OSError as e:
        close_conn(f"greska pri slanju ({e})")
        return False


def handle_line(raw):
    global t_last_rx, hello_seen, stat_count, last_stat, bad_count
    line = raw.rstrip("\r")
    m = LINE_RE.match(line)
    if not m:
        bad_count += 1
        say(f"?  {line!r}   <- ne odgovara formatu")
        return
    body = m.group(4)
    if body.startswith("HELLO"):
        hello_seen = True
    if body.startswith("STAT "):
        stat_count += 1
        last_stat = line
        if not show_stat:
            return
    level = m.group(2)
    mark = {"INFO": " ", "WARN": "!", "ERROR": "X"}[level]
    say(f"{mark}  {line}")


def reader(c, my_id):
    global t_last_rx
    buf = b""
    while running:
        try:
            data = c.recv(512)
        except OSError:
            break
        if not data:
            break
        with lock:
            if my_id != conn_id:
                return
        t_last_rx = time.time()
        buf += data
        while b"\n" in buf:
            part, buf = buf.split(b"\n", 1)
            if len(part) + 1 > 100:
                say(f"?  red duzi od 100 bajtova ({len(part) + 1})")
            try:
                handle_line(part.decode("ascii"))
            except UnicodeDecodeError:
                say(f"?  {part!r}   <- nije ASCII")
    with lock:
        still_mine = (my_id == conn_id and conn is c)
    if still_mine:
        close_conn("vozilo je zatvorilo vezu")


def acceptor(srv):
    global conn, conn_id, t_last_rx, t_connected, hello_seen
    while running:
        try:
            c, addr = srv.accept()
        except OSError:
            break
        c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        if conn is not None:
            close_conn("stigla nova veza (zamjenjuje staru)")
        with lock:
            conn = c
            conn_id += 1
            my_id = conn_id
            t_last_rx = time.time()
            t_connected = time.time()
            hello_seen = False
        say(f"+++ vozilo spojeno sa {addr[0]}:{addr[1]}")
        threading.Thread(target=reader, args=(c, my_id), daemon=True).start()


def ticker():
    """PING svake sekunde, prekid poslije 3 s tisine, HELLO u roku od 5 s."""
    while running:
        time.sleep(1.0)
        with lock:
            c = conn
        if c is None:
            continue
        if ping_on:
            send("PING")
        if time.time() - t_last_rx > 3.0:
            close_conn("3 s bez ijedne poruke od vozila")
        elif not hello_seen and time.time() - t_connected > 5.0:
            close_conn("HELLO nije stigao za 5 s")


def local_ips():
    ips = set()
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("10.255.255.255", 1))
        ips.add(s.getsockname()[0])
        s.close()
    except OSError:
        pass
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            ips.add(info[4][0])
    except OSError:
        pass
    return sorted(ip for ip in ips if not ip.startswith("127."))


def main():
    global running, ping_on, show_stat
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        srv.bind(("0.0.0.0", PORT))
    except OSError as e:
        print(f"Ne mogu da slusam na portu {PORT}: {e}")
        sys.exit(1)
    srv.listen(2)
    say(f"server slusa na portu {PORT}")
    ips = local_ips()
    if ips:
        say("IP adresa ovog racunara (upisati u wifi_secrets.h): " + ", ".join(ips))
    say("komande: start, stop, x, ping, stat, close, s, q")

    threading.Thread(target=acceptor, args=(srv,), daemon=True).start()
    threading.Thread(target=ticker, daemon=True).start()

    try:
        while True:
            cmd = input().strip().lower()
            if cmd == "start":
                if send("START"):
                    say(">>> START")
            elif cmd == "stop":
                if send("STOP"):
                    say(">>> STOP")
            elif cmd == "x":
                if send("FOO"):
                    say(">>> FOO (nepoznata komanda)")
            elif cmd == "ping":
                ping_on = not ping_on
                say(f"--- PING {'ukljucen' if ping_on else 'ISKLJUCEN (vozilo treba da prekine vezu za 3 s)'}")
            elif cmd == "stat":
                show_stat = not show_stat
                say(f"--- STAT se {'prikazuje' if show_stat else 'ne prikazuje'}")
            elif cmd == "close":
                close_conn("zatvoreno komandom close")
            elif cmd == "s":
                say(f"--- vozilo: {'spojeno' if conn else 'nije spojeno'}, HELLO: {'da' if hello_seen else 'ne'}, "
                    f"STAT primljeno: {stat_count}, neispravnih redova: {bad_count}, PING: {'da' if ping_on else 'ne'}")
                if last_stat:
                    say(f"--- zadnji STAT: {last_stat}")
            elif cmd == "q":
                break
            elif cmd:
                say("--- nepoznata komanda servera (start, stop, x, ping, stat, close, s, q)")
    except (KeyboardInterrupt, EOFError):
        pass
    running = False
    close_conn("kraj")
    srv.close()


if __name__ == "__main__":
    main()
