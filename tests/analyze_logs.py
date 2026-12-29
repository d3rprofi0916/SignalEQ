"""Read the two earlier Diagnose.log snapshots locally. Output only counters."""
from pathlib import Path
import re
import sys

def number(text, key):
    match = re.search(r'\b' + key + r'=(\d+)\b', text)
    if not match:
        raise ValueError(f'Kein Feld {key}')
    return int(match[1])

def time_ms(text):
    return int(re.search(r'\+(\d+)ms', text)[1])

def report(paths):
    files = sorted((Path(p).read_bytes() for p in paths), key=len)
    if len(files) != 2 or not files[-1].startswith(files[0]):
        raise ValueError("Für dieses Paar muss das kürzere Protokoll ein Präfix des längeren sein.")
    print(f"Zwei Stände, {len(files[0])} und {len(files[1])} Bytes. Gemeinsames Präfix einmal gezählt.")
    lines = files[-1].decode("utf-8-sig").splitlines()
    count = 0
    for i, line in enumerate(lines):
        if " Renderfehler " not in line:
            continue
        def after(name):
            return next(s for s in lines[i+1:] if name in s)
        init = next(s for s in reversed(lines[:i]) if " Stream initialisiert " in s)
        t = after(" Zeitbedarf ")
        stats = after(" Streamfehler ")
        n = number(line, "Kapazitaet_Frames")
        padding = number(line, "Aktuell_Frames")
        available = number(stats, "FIFO")
        remaining = number(line, "FIFO_Frames")
        assert number(stats, 'Render') == padding and n == number(init, 'Render_Frames')
        check = number(line, "Pruefen_Lesen_ms")
        wait = number(line, "Wartezeit_ms")
        print(f"\n{number(init, 'Wunsch_ms')} ms, {number(init, 'Quelle_Hz')} Hz, Lauf {number(stats,'Lauf_ms')} ms")
        print(f"Vor Rendern {number(t,'Zum_Render_ms')} ms, davon Warten {wait} ms und Prüfen/Lesen {check} ms")
        print(f"Intervallmaxima in ms, Prüfen {number(t,'Pruefen_ms')}, Lesen {number(t,'Lesen_ms')}, DSP/Schreiben {number(t,'DSP_Schreiben_ms')}")
        print(f"Frames im Gerät {padding}/{n}, Bedarf {n-padding}, FIFO vor/nach {available}/{remaining}, Differenz {available-remaining}")
        print(f"Renderfehler bis Wiedergabestart {time_ms(after(' Wiedergabe gestartet '))-time_ms(line)} ms")
        count += 1
    print(f"\n{count} verschiedene Renderfehler")
if __name__ == '__main__':
    report(sys.argv[1:])
