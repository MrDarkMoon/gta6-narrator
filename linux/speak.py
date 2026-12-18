#!/usr/bin/env python3
"""Speaks the narrator mod's speech.txt with Piper.

Usage: speak.py <mod folder>/speech.txt <voice>.onnx
Needs: pip install piper-tts, and aplay (alsa-utils).
Lines: I|text = stop and speak, Q|text = speak after the current line.
PIPER_VOLUME (default 1.0) and PIPER_LENGTH (default 1.0, lower is faster) adjust the voice.
"""
import os, queue, subprocess, sys, threading, time

jobs = queue.Queue()
generation = 0  # raised by every I line, so older lines are dropped
player = None
lock = threading.Lock()


def speaker(voice, config):
    global player
    while True:
        gen, text = jobs.get()
        p = None
        try:
            for chunk in voice.synthesize(text, syn_config=config):
                with lock:
                    if gen != generation:
                        break
                    if p is None:
                        p = player = subprocess.Popen(
                            ['aplay', '-q', '-t', 'raw', '-f', 'S16_LE', '-r', str(chunk.sample_rate), '-c', '1'],
                            stdin=subprocess.PIPE)
                p.stdin.write(chunk.audio_int16_bytes)
            if p:
                p.stdin.close()
                p.wait()
        except (BrokenPipeError, OSError):  # stopped by a newer line
            pass


def handle(line):
    global generation
    kind, _, text = line.partition('|')
    if kind not in ('I', 'Q') or not text.strip():
        return
    with lock:
        if kind == 'I':
            generation += 1
            if player and player.poll() is None:
                player.kill()
        jobs.put((generation, text))


def follow(path):
    pos, rest = (os.path.getsize(path) if os.path.exists(path) else 0), b''
    while True:
        size = os.path.getsize(path) if os.path.exists(path) else 0
        if size < pos:
            pos, rest = 0, b''  # the mod empties the file when the game starts
        if size > pos:
            with open(path, 'rb') as f:
                f.seek(pos)
                data = f.read()
            pos += len(data)
            *lines, rest = (rest + data).split(b'\n')
            for line in lines:
                handle(line.decode('utf-8', 'replace').rstrip('\r'))
        time.sleep(0.03)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    from piper import PiperVoice, SynthesisConfig
    config = SynthesisConfig(length_scale=float(os.environ.get('PIPER_LENGTH', '1.0')),
                             volume=float(os.environ.get('PIPER_VOLUME', '1.0')))
    threading.Thread(target=speaker, args=(PiperVoice.load(sys.argv[2]), config), daemon=True).start()
    print('ready, watching', sys.argv[1], flush=True)
    follow(sys.argv[1])


if __name__ == '__main__':
    main()
