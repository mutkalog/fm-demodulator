import numpy as np
import matplotlib.pyplot as plt

# x = np.fromfile('fm_rds_250k_1Msamples.iq', dtype=np.complex64)
x = np.fromfile('own_samples.iq', dtype=np.complex64)
# x = np.fromfile('gqrx.raw', dtype=np.complex64)
# Fs = 250e3

fft_size = 2048

# center_freq = 99.5e6
# sample_rate = 250e3

center_freq = 100.5e6
sample_rate = 8e5
# sample_rate = 1.75e6

num_rows = len(x) // fft_size
x = x - np.mean(x)
spectrogram = np.zeros((num_rows, fft_size))
for i in range(num_rows):
    chunk = x[i * fft_size:(i+1) * fft_size];
    eps = 1e-12  # можно подобрать
    power = np.abs(np.fft.fftshift(np.fft.fft(chunk))) ** 2
    spectrogram[i, :] = 10 * np.log10(power + eps)

extent = [(center_freq + sample_rate / -2) / 1e6, (center_freq + sample_rate / 2) / 1e6, len(x) / sample_rate, 0]

plt.figure(0)
plt.title("before lowpass")
plt.imshow(spectrogram, aspect='auto', extent=extent) # type: ignore
plt.xlabel("Frequency [MHz]")
plt.ylabel("Time [s]")


from scipy.signal import resample_poly, firwin, bilinear, lfilter
from scipy.io import wavfile

taps = firwin(numtaps=64, cutoff=125e3, fs=sample_rate)
x = np.convolve(x, taps, 'valid')

num_rows = len(x) // fft_size
spectrogram = np.zeros((num_rows, fft_size))
for i in range(num_rows):
    chunk = x[i * fft_size:(i+1) * fft_size];
    eps = 1e-12  # можно подобрать
    power = np.abs(np.fft.fftshift(np.fft.fft(chunk))) ** 2
    spectrogram[i, :] = 10 * np.log10(power + eps)

extent = [(center_freq + sample_rate / -2) / 1e6, (center_freq + sample_rate / 2) / 1e6, len(x) / sample_rate, 0]

plt.figure(1)
plt.title("after lowpass")
plt.imshow(spectrogram, aspect='auto', extent=extent) # type: ignore
plt.xlabel("Frequency [MHz]")
plt.ylabel("Time [s]")

x = x[::3]
sample_rate = sample_rate / 3


num_rows = len(x) // fft_size
spectrogram = np.zeros((num_rows, fft_size))
for i in range(num_rows):
    chunk = x[i * fft_size:(i+1) * fft_size];
    eps = 1e-12  # можно подобрать
    power = np.abs(np.fft.fftshift(np.fft.fft(chunk))) ** 2
    spectrogram[i, :] = 10 * np.log10(power + eps)

extent = [(center_freq + sample_rate / -2) / 1e6, (center_freq + sample_rate / 2) / 1e6, len(x) / sample_rate, 0]

plt.figure(2)
plt.title("after decimating")
plt.imshow(spectrogram, aspect='auto', extent=extent) # type: ignore
plt.xlabel("Frequency [MHz]")
plt.ylabel("Time [s]")
# plt.show()

Fs = sample_rate
N = len(x)

X = np.fft.fftshift(np.fft.fft(x))
X_mag = np.abs(X)
f = np.arange(-Fs/2, Fs/2, Fs/N) 
X = np.fft.fftshift(np.fft.fft(x))
X_mag = np.abs(X)
X_db = 20 * np.log10(X_mag)

plt.figure(3, figsize=(5, 3))
plt.plot(f/1e3, X_db) 
plt.title('Спектр сигнала (FFT)')
plt.xlabel('Частота, кГц')
plt.ylabel('Амплитуда, dBFS')
plt.grid(True)
plt.tight_layout()



x_fm = np.angle(x[:-1] * np.conj(x[1:]))
x_fm = x_fm * np.hamming(len(x_fm)) 


N = int(x_fm.size)

X = np.fft.fft(x_fm)
PSD = np.abs(X)**2 / (N * Fs)
PSD_log = 10.0 * np.log10(PSD)

f = np.fft.fftfreq(N, d=1/Fs)
f = np.fft.fftshift(f)
# f = np.arange(-125000, 125000, 250000/ N)
# f = f[:N]
PSD_shifted = np.fft.fftshift(PSD_log)


plt.figure(4, figsize=(6,4))
plt.plot(f/1e3, PSD_shifted)
plt.title("Спектр демодулированного FM (PSD)")
plt.xlabel("Частота, кГц")
plt.ylabel("Мощность, dB")
plt.grid(True)
plt.xlim(0, 75)
plt.ylim(-85, -20)
plt.tight_layout()
# plt.show()




x_audio = x
# x_audio = np.diff(np.unwrap(np.angle(x_audio)))
x_audio = np.angle(x_audio[0:-1] * np.conj(x_audio[1:])) # see https://wiki.gnuradio.org/index.php/Quadrature_Demod
# x_audio = 0.5 * np.angle(x_audio[0:-1] * np.conj(x_audio[1:])) # see https://wiki.gnuradio.org/index.php/Quadrature_Demod

# De-emphasis filter, H(s) = 1/(RC*s + 1), implemented as IIR via bilinear transform
# bz, az = bilinear(1, [75e-6, 1], fs=sample_rate)
# x_audio = lfilter(bz, az, x_audio)

# decimate by 6 to get mono audio
x_audio = x_audio[::6]
sample_rate_audio = sample_rate/6

# normalize volume so its between -1 and +1
x_audio /= np.max(np.abs(x_audio))

## some machines want int16s
x_audio *= (2**15) - 1
x_audio = x_audio.astype(np.int16)

# x_audio *= (2**31) - 1
# x_audio = x_audio.astype(np.int32)


# Save to wav file, you can open this in Audacity for example
wavfile.write('fm.wav', int(sample_rate_audio), x_audio)

