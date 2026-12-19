# Generates ready.wav, the short "text is ready" chime. No external input.
import wave, numpy as np
rate = 44100
t = np.arange(int(rate * 0.55)) / rate
def note(freq, start, length=0.42):
    x = np.clip(t - start, 0, None)
    env = np.where(t >= start, (1 - np.exp(-x / 0.004)) * np.exp(-x / 0.12), 0) * (x < length)
    return env * (np.sin(2 * np.pi * freq * x) + 0.25 * np.sin(4 * np.pi * freq * x) + 0.08 * np.sin(6 * np.pi * freq * x))
signal = note(880.0, 0.0) + 0.9 * note(1318.5, 0.11)
fade = np.minimum(1, (len(t) - np.arange(len(t))) / (rate * 0.03))
signal = signal * fade / np.abs(signal).max() * 0.5
with wave.open("ready.wav", "wb") as f:
    f.setnchannels(1); f.setsampwidth(2); f.setframerate(rate)
    f.writeframes((signal * 32767).astype("<i2").tobytes())
