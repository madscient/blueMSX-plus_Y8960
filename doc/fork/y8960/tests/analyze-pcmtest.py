"""Judge a recording of pcmtest.rom: the bursts heard and the level of each.

Usage:  py analyze-pcmtest.py <recording.wav>

The recording must be of the final mix with the machine's keyboard channel
muted (run-pcmtest.ps1 sees to that). The bursts are found by their level
against silence; each one's fundamental is measured near 1kHz, Hann-windowed
over its middle, and set against burst A, one SSG channel.

The expected levels come from the cartridge's RTL (v0.9.19, mixier.v), in the
units of its mix: one SSG channel at its maximum in the centre swings
723 * 16 = 11568, the PCM at full scale 255 * 64 = 16320, the 1-bit sound
2^14 = 16384. All three are square waves here, so their fundamentals stand
as their swings.

Exit status is non-zero if any check fails.
"""
import array
import math
import sys
import wave

STEPS = [
    ("A", "SSG channel A"),
    ("B", "PCM, single buffer"),
    ("C", "PCM, double buffer"),
    ("D", "1-bit sound, ABh"),
    ("E", "1-bit sound, AAh"),
    ("F", "PCM, master 40h"),
    ("G", "PCM, the SSG's volume 40h"),
    ("H", "PCM, through 7FE0h"),
    ("I", "1-bit sound, short pulses"),
    ("J", "SSG, then the mute"),
    ("K", "OPLL, then the mute"),
    ("L", "OPL2, then the mute"),
    ("M", "OPM, then the mute"),
    ("N", "SCC, then the mute"),
]

PCM_DB = 20 * math.log10(16320 / 11568)
ONEBIT_DB = 20 * math.log10(16384 / 11568)


def read(path):
    w = wave.open(path, "rb")
    rate, chans, width = w.getframerate(), w.getnchannels(), w.getsampwidth()
    if width != 2:
        raise SystemExit("expected 16-bit samples, got %d bytes" % width)
    data = array.array("h", w.readframes(w.getnframes()))
    if chans == 2:
        mono = [data[i] + data[i + 1] for i in range(0, len(data), 2)]
    else:
        mono = list(data)
    return rate, mono


def bursts(rate, x):
    """Spans louder than a twentieth of the loudest 10ms, at least 0.2 s long.
    The OPLL's tone is about a tenth of the 1-bit sound's."""
    n = rate // 100
    rms = []
    for i in range(0, len(x) - n, n):
        s = x[i:i + n]
        m = sum(s) / n
        rms.append(math.sqrt(sum((v - m) ** 2 for v in s) / n))
    top = max(rms) if rms else 0
    found, start = [], None
    for i, r in enumerate(rms + [0]):
        if r > top / 20 and start is None:
            start = i
        elif r <= top / 20 and start is not None:
            if (i - start) * n >= rate // 5:
                found.append((start * n, i * n))
            start = None
    return found


def fundamental(rate, x, a, b):
    """The largest DFT magnitude near the frequency the zero crossings give,
    over the middle 60% of a burst, per unit of window: the bursts are found
    with different lengths (the 1-bit sound leaves a tail of the level it
    stood at), so an unscaled magnitude would grow with the length."""
    length = b - a
    a, b = a + length // 5, b - length // 5
    s = x[a:b]
    m = sum(s) / len(s)
    s = [v - m for v in s]
    n = len(s)
    w = [0.5 - 0.5 * math.cos(2 * math.pi * i / (n - 1)) for i in range(n)]
    sw = [s[i] * w[i] for i in range(n)]
    crossings = sum(1 for i in range(1, n) if (s[i - 1] < 0) != (s[i] < 0))
    f0 = crossings / 2 * rate / n
    best, bestf = 0, f0
    for k in range(-24, 25):
        f = f0 + k * 0.25
        c = sum(sw[i] * math.cos(2 * math.pi * f * i / rate) for i in range(n))
        d = sum(sw[i] * math.sin(2 * math.pi * f * i / rate) for i in range(n))
        mag = math.hypot(c, d)
        if mag > best:
            best, bestf = mag, f
    return best / sum(w), bestf


def main():
    rate, x = read(sys.argv[1])
    found = bursts(rate, x)
    print("%d bursts" % len(found))
    fails = 0

    def check(what, ok):
        nonlocal fails
        print("%-58s %s" % (what, "ok" if ok else "FAIL"))
        if not ok:
            fails += 1

    check("%d bursts, one per step" % len(STEPS), len(found) == len(STEPS))
    if len(found) != len(STEPS):
        for a, b in found:
            print("  burst at %.2f s, %.2f s long" % (a / rate, (b - a) / rate))
        return 1

    level = {}
    for (name, what), (a, b) in zip(STEPS, found):
        mag, f = fundamental(rate, x, a, b)
        level[name] = 20 * math.log10(mag) if mag > 0 else -999
        print("  %s %-28s at %6.2f s, %6.1f Hz, %+7.2f dB" %
              (name, what, a / rate, f, level[name] - (level.get("A", level[name]))))

    rel = lambda n: level[n] - level["A"]
    check("B: the PCM stands to the SSG as 16320 to 11568 (%+.2f dB)" % PCM_DB,
          abs(rel("B") - PCM_DB) < 0.15)
    check("C: the double buffer as loud as the single", abs(level["C"] - level["B"]) < 0.2)
    check("D: the 1-bit sound stands to the SSG as 16384 to 11568 (%+.2f dB)" % ONEBIT_DB,
          abs(rel("D") - ONEBIT_DB) < 0.15)
    check("E: AAh as loud as ABh", abs(level["E"] - level["D"]) < 0.2)
    check("F: the master at 40h halves the PCM", abs(level["F"] - level["B"] + 6.02) < 0.2)
    check("G: the SSG's volume leaves the PCM alone", abs(level["G"] - level["B"]) < 0.2)
    check("H: 7FE0h as loud as A4h", abs(level["H"] - level["B"]) < 0.2)
    check("I: short pulses run into one, as loud as D", abs(level["I"] - level["D"]) < 0.2)
    # The block plays on for 0.5 s more under the mute, with the 1-bit sound.
    for (name, what), (a, b) in list(zip(STEPS, found))[9:]:
        check("%s: %s stops it at about 0.5 s (%.2f s)" % (name, what, (b - a) / rate),
              0.3 < (b - a) / rate < 0.55)

    print("PASS" if not fails else "FAILED")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
