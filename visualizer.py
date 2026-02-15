import numpy as np
import matplotlib.pyplot as plt
#
# x = np.fromfile('fm_rds_250k_1Msamples.iq', dtype=np.complex64)
x = np.fromfile('own_samples.iq', dtype=np.complex64)
Fs = 250e3
N = len(x)

X = np.fft.fftshift(np.fft.fft(x))
X_mag = np.abs(X)
f = np.arange(-Fs/2, Fs/2, Fs/N) 
X = np.fft.fftshift(np.fft.fft(x))
X_mag = np.abs(X)
X_db = 20 * np.log10(X_mag)

plt.figure(0, figsize=(5, 3))
plt.plot(f/1e3, X_db) 
plt.title('Спектр сигнала (FFT)')
plt.xlabel('Частота, кГц')
plt.ylabel('Амплитуда, dBFS')
plt.grid(True)
plt.tight_layout()



x_fm = np.angle(x[:-1] * np.conj(x[1:]))
x_fm = x_fm * np.hamming(len(x_fm)) 

Fs = 250e3

N = int(x_fm.size)

X = np.fft.fft(x_fm)
PSD = np.abs(X)**2 / (N * Fs)
PSD_log = 10.0 * np.log10(PSD)

f = np.fft.fftfreq(N, d=1/Fs)
f = np.fft.fftshift(f)
# f = np.arange(-125000, 125000, 250000/ N)
# f = f[:N]
PSD_shifted = np.fft.fftshift(PSD_log)


plt.figure(1, figsize=(6,4))
plt.plot(f/1e3, PSD_shifted)
plt.title("Спектр демодулированного FM (PSD)")
plt.xlabel("Частота, кГц")
plt.ylabel("Мощность, dB")
plt.grid(True)
plt.xlim(0, 75)
plt.ylim(-85, -20)
plt.tight_layout()
plt.show()
