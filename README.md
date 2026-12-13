# FM demodulator

A mono FM receiver for Linux, written in C. Listen live with a HackRF One
or play back a raw IQ recording. Audio goes to the default ALSA device
unless you specify a WAV file.

![Live waterfall from 99.4 to 107.4 MHz on a HackRF One tuned to 103.4 MHz](screenshots/tui.png)

## Build and test

On Ubuntu 24.04:

```sh
sudo apt install build-essential cmake gengetopt python3 \
    libliquid-dev libsoapysdr-dev libasound2-dev libncurses-dev

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

For live reception, install `soapysdr-module-hackrf` as well.

## Usage

Tune a HackRF One to 103.4 MHz at 8 MS/s, as shown above:

```sh
./build/demodulator --tui --hackrf --frequency 103.4e6 --sample-rate 8000000
```

Press `q` to quit. Omit `--tui` to listen without the waterfall.
For IQ files, the waterfall shows frequency offsets from the center of
the recording. Use a UTF-8 terminal with 256 colors for best results.

Convert an IQ recording captured at 2 MS/s to WAV:

```sh
./build/demodulator --file capture.iq --sample-rate 2000000 --wav output.wav
```

IQ files must be headerless CF32: alternating I and Q values stored as
32-bit floats in native byte order. Set `--sample-rate` to match the
recording. The default is 800 kS/s for files and 8 MS/s for HackRF.

Audio defaults to 16-bit mono at 48 kHz with 75 µs de-emphasis. Use
`--deemphasis 50` for stations that use 50 µs. Run `./build/demodulator --help`
for all options.

Press Ctrl+C to stop reception and finalize the WAV file.
