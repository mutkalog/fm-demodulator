# FM demodulator

Моно-FM-приёмник на C для Linux: IQ-файл или HackRF → DSP → WAV или ALSA.
Три потока общаются через две блокирующие очереди.

## Сборка

Нужны CMake, C-компилятор, pthreads, liquid-dsp, SoapySDR и ALSA.
Для HackRF нужен модуль SoapyHackRF. Python 3 используется в CLI-тестах.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

## Запуск

```sh
# IQ → WAV
./build/demodulator --file own_samples4.iq --sample-rate 800000 --wav output.wav

# IQ → аудиовыход
./build/demodulator --file own_samples4.iq --sample-rate 800000 --audio default

# HackRF → аудиовыход
./build/demodulator --hackrf --frequency 100.5e6 --sample-rate 8000000 --deemphasis 50

# Проверка вывода без звуковой карты
./build/demodulator --file own_samples4.iq --audio null
```

Файл IQ: чередующиеся I/Q `float32` в порядке байтов хоста (CF32), без заголовка.
Частоту дискретизации файла нужно указать через `--sample-rate`.
Выход: PCM16 mono, по умолчанию 48 кГц; `--audio-rate` меняет частоту.
Deemphasis: 50 или 75 мкс, по умолчанию 75.

EOF дочитывает обе очереди и доигрывает звук. Ctrl+C/SIGTERM прерывает обработку,
закрывает устройства и завершает WAV-заголовок. Код выхода при сигнале — 128 + номер сигнала.
Переполнение HackRF пока считается ошибкой и останавливает цепочку.

Готовность каждого потока ожидается до 2 секунд по `CLOCK_MONOTONIC`.
Управляющий поток проверяет состояния и флаг остановки каждые 10 мс.
Таймаут запрашивает остановку; `join` всё равно ждёт возврата из `init`.

## Модули

- `fm_receiver.*` — источник IQ через `sdr_rcvr_ops_t`.
- `fm_dsp.*` — ресэмплинг до 250 кГц, FM-дискриминатор, deemphasis и PCM.
- `fm_dsp_thread.*` — передача блоков между DSP и очередями.
- `fm_sink.*` — вывод PCM через `pcm_sink_ops_t`.
- `fm_pipeline.*` — запуск, завершение, обработка ошибок и `join`.

Состояние DSP сохраняется между блоками. Нормализация использует накопленный
пиковый уровень; настройка качества приёма остаётся отдельным этапом.
DSP принимает конечные нормализованные IQ: `|I|, |Q| <= 2`.
Проверки значений выполняются в диагностической сборке (без `NDEBUG`).
В Release `-ffast-math` включён только для `fm_dsp.c`.
