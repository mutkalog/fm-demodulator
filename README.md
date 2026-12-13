# FM demodulator

Моно-FM-приёмник на C для Linux: IQ-файл или HackRF → DSP → WAV или ALSA.
Три потока общаются через две блокирующие очереди.

## Сборка

Нужны CMake, C-компилятор, gengetopt, pthreads, liquid-dsp, SoapySDR и ALSA.
Для HackRF нужен модуль SoapyHackRF. Python 3 используется в CLI-тестах.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Архитектура задаётся параметром CMake `FM_ARCH`:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFM_ARCH=x86-64
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFM_ARCH=native
```

`x86-64` выбирает базовый набор инструкций x86-64, `native` — процессор
машины сборки. По умолчанию параметр пустой: используются настройки
компилятора. Для сброса укажите `-DFM_ARCH=`.

GitHub Actions (`.github/workflows/build.yml`) запускает тесты при push,
pull request и вручную. После успешных тестов собирается боевая версия
для Linux x86-64 на Ubuntu 24.04. Архив с бинарником доступен в артефакте
`demodulator-linux-x86-64`; для запуска нужны совместимые динамические
библиотеки liquid-dsp, SoapySDR и ALSA.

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

Исходники библиотек находятся в `src/<имя библиотеки>/`,
публичные заголовки — в `include/<имя библиотеки>/`.
CLI описан в `src/cli/fm_cli.ggo`; разбор и проверки находятся в
`src/cli/fm_cli.c`, интерфейс — в `include/cli/fm_cli.h`.
CMake генерирует `fm_cmdline.c/.h` в `generated/` внутри каталога сборки.
Приложение `demodulator` содержит `fm_main.c`, CLI и линкуется с библиотеками:

- `fm_utils` — блокирующая очередь и жизненный цикл потоков.
- `fm_devices` — IQ-файл, HackRF, WAV и ALSA.
- `fm_core` — рабочие потоки, DSP и pipeline.

Тесты описаны в `tests/CMakeLists.txt` и используют эти же библиотеки.
Для сборки без тестов укажите `-DBUILD_TESTING=OFF`.

- `fm_receiver.*` — источник IQ через `fm_sdr_rcvr_ops_t`.
- `fm_dsp.*` — ресэмплинг до 250 кГц, FM-дискриминатор, deemphasis и PCM.
- `fm_dsp_thread.*` — передача блоков между DSP и очередями.
- `fm_sink.*` — вывод PCM через `fm_pcm_sink_ops_t`.
- `fm_pipeline.*` — запуск, завершение, обработка ошибок и `join`.

Состояние DSP сохраняется между блоками. Нормализация использует накопленный
пиковый уровень; настройка качества приёма остаётся отдельным этапом.
DSP принимает конечные нормализованные IQ: `|I|, |Q| <= 2`.
Проверки значений выполняются в диагностической сборке (без `NDEBUG`).
При `BUILD_TESTING=ON` диагностика включена, а `-ffast-math` отключён
независимо от типа сборки. Боевая Release-сборка (`BUILD_TESTING=OFF`)
использует `-DNDEBUG` и `-ffast-math`.
