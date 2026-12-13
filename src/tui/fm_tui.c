#define _XOPEN_SOURCE 700
#include "fm_tui.h"
#include <errno.h>
#include <locale.h>
#include <math.h>
#include <ncursesw/curses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

#define FFT_SIZE 1024
#define HISTORY 256
#define LEVELS 15
#define RANGE_DB 35
#define FRAME_MS 100

typedef struct {
    SCREEN *screen;
    FILE *diagnostics;
    int saved_stderr;
    const fm_cli_options_t *options;
    int64_t next_frame;
    int rows_per_cell;
    cchar_t pixels[LEVELS][LEVELS];
    uint8_t history[HISTORY][FFT_SIZE];
    int newest;
    int floor_db;
    fftplan plan;
    float window[FFT_SIZE];
    float complex input[FFT_SIZE];
    float complex spectrum[FFT_SIZE];
    size_t used;
    atomic_bool ready;
} fm_tui_t;

static bool defer_diagnostics(fm_tui_t *tui) {
    if(!isatty(STDERR_FILENO)) {
        return true;
    }
    fflush(stderr);
    FILE *log = tmpfile();
    if(!log) {
        perror("tmpfile");
        return false;
    }
    int saved = dup(STDERR_FILENO);
    if(saved < 0 || dup2(fileno(log), STDERR_FILENO) < 0) {
        perror("redirect stderr");
        if(saved >= 0) {
            close(saved);
        }
        fclose(log);
        return false;
    }
    tui->diagnostics = log;
    tui->saved_stderr = saved;
    return true;
}

static void restore_diagnostics(fm_tui_t *tui) {
    FILE *log = tui->diagnostics;
    if(!log) {
        return;
    }
    fflush(stderr);
    int rc;
    do {
        rc = dup2(tui->saved_stderr, STDERR_FILENO);
    } while(rc < 0 && errno == EINTR);
    if(rc < 0) {
        fprintf(stdout, "Cannot restore stderr: %s\n", strerror(errno));
    }
    close(tui->saved_stderr);
    rewind(log);
    char buffer[4096];
    size_t count;
    while((count = fread(buffer, 1, sizeof(buffer), log)) > 0) {
        fwrite(buffer, 1, count, rc < 0 ? stdout : stderr);
    }
    fclose(log);
}

static void capture(void *ctx, const float complex *iq, size_t count) {
    fm_tui_t *tui = ctx;
    if(atomic_load(&tui->ready)) {
        return;
    }
    size_t remaining = FFT_SIZE - tui->used;
    if(count > remaining) {
        count = remaining;
    }
    memcpy(tui->input + tui->used, iq, count * sizeof(*iq));
    tui->used += count;
    if(tui->used == FFT_SIZE) {
        tui->used = 0;
        atomic_store(&tui->ready, true);
    }
}

static void append_spectrum(fm_tui_t *tui) {
    if(!atomic_load(&tui->ready)) {
        return;
    }
    for(int i = 0; i < FFT_SIZE; ++i) {
        tui->input[i] *= tui->window[i];
    }
    fft_execute(tui->plan);
    atomic_store(&tui->ready, false);

    tui->newest = (tui->newest + HISTORY - 1) % HISTORY;
    float total_db = 0;
    for(int i = 0; i < FFT_SIZE; ++i) {
        int bin = (i + FFT_SIZE / 2) % FFT_SIZE;
        float amplitude = cabsf(tui->spectrum[bin]) * (2.0f / FFT_SIZE);
        float db = 20.0f * log10f(fmaxf(amplitude, 1e-5f));
        db = fminf(0, fmaxf(-100, db));
        total_db += db;
        tui->history[tui->newest][i] = (uint8_t) (100 + db);
    }
    int target = (int) (total_db / FFT_SIZE) - 6;
    if(abs(tui->floor_db - target) > 3) {
        tui->floor_db = target < -100        ? -100
                        : target > -RANGE_DB ? -RANGE_DB
                                             : target;
    }
}

static void init_pixels(fm_tui_t *tui) {
    static const short colors[] =
        {16, 17, 18, 19, 25, 31, 37, 43, 49, 83, 155, 227, 215, 203, 231};
    static const short basic[] = {
        COLOR_BLACK,
        COLOR_BLUE,
        COLOR_CYAN,
        COLOR_GREEN,
        COLOR_YELLOW,
        COLOR_RED,
        COLOR_WHITE
    };
    static const wchar_t shades[] = L"  ..::--=+*#%@@";
    bool color =
        has_colors() && start_color() == OK && COLORS >= 8 && COLOR_PAIRS >= 51;
    bool rich = color && COLORS >= 256 && COLOR_PAIRS >= LEVELS * LEVELS + 2;
    const short *palette = rich ? colors : basic;
    int size = rich ? LEVELS : 7;
    bool halves = color && MB_CUR_MAX > 1 && wcwidth(L'▀') == 1;
    tui->rows_per_cell = halves ? 2 : 1;
    if(color) {
        init_pair(1, COLOR_CYAN, COLOR_BLACK);
        for(int i = 0; i < size * size; ++i) {
            init_pair(2 + i, palette[i / size], palette[i % size]);
        }
    }
    for(int top = 0; top < LEVELS; ++top) {
        for(int bottom = 0; bottom < LEVELS; ++bottom) {
            int fg = top * size / LEVELS;
            int bg = halves ? bottom * size / LEVELS : 0;
            short pair = color ? 2 + fg * size + bg : 0;
            wchar_t glyph[] = {halves ? L'▀' : shades[top], 0};
            setcchar(&tui->pixels[top][bottom], glyph, A_NORMAL, pair, NULL);
        }
    }
}

static int color_level(const fm_tui_t *tui, int power) {
    int db = power - 100 - tui->floor_db;
    if(db <= 0) {
        return 0;
    }
    return db >= RANGE_DB ? LEVELS - 1 : db * (LEVELS - 1) / RANGE_DB;
}

static void draw_waterfall(const fm_tui_t *tui, int width, int height) {
    cchar_t line[FFT_SIZE];
    for(int y = 0; y < height; ++y) {
        int row = (tui->newest + y * tui->rows_per_cell) % HISTORY;
        const uint8_t *top = tui->history[row];
        const uint8_t *bottom = tui->history[(row + 1) % HISTORY];
        for(int x = 0; x < width; ++x) {
            int a = 0, b = 0;
            int end = (x + 1) * FFT_SIZE / width;
            for(int i = x * FFT_SIZE / width; i < end; ++i) {
                if(top[i] > a) {
                    a = top[i];
                }
                if(bottom[i] > b) {
                    b = bottom[i];
                }
            }
            line[x] = tui->pixels[color_level(tui, a)][color_level(tui, b)];
        }
        mvadd_wchnstr(4 + y, 1, line, width);
    }
}

static void draw_scale(const fm_cli_options_t *options, int width) {
    double half = options->dsp.iq_rate / 2.0;
    for(int i = -1; i <= 1; ++i) {
        char label[32];
        if(options->hackrf) {
            snprintf(
                label,
                sizeof(label),
                "%.3f MHz",
                (options->frequency + i * half) / 1e6
            );
        } else if(i == 0) {
            strcpy(label, "0 kHz");
        } else {
            snprintf(label, sizeof(label), "%+.1f kHz", i * half / 1e3);
        }
        int x = (width - (int) strlen(label)) * (i + 1) / 2;
        mvaddstr(2, 1 + x, label);
    }
    mvhline(3, 1, ACS_HLINE, width);
    for(int i = 0; i <= 8; ++i) {
        mvaddch(3, 1 + i * (width - 1) / 8, ACS_TTEE);
    }
}

static void draw_queue(
    int y,
    int x,
    const char *label,
    unsigned count,
    unsigned capacity,
    int width
) {
    mvprintw(y, x, "%-3s %2u/%u", label, count, capacity);
    mvhline(y, x + 11, ACS_HLINE, width);
    int filled = (int) ((uint64_t) width * count / capacity);
    if(filled) {
        mvhline(y, x + 11, ' ' | A_REVERSE | COLOR_PAIR(1), filled);
    }
}

static void draw(const fm_tui_t *tui, const fm_pipeline_snapshot_t *snapshot) {
    static const char *const states[] = {
        [FM_THREAD_ST_IDLE] = "idle",
        [FM_THREAD_ST_STARTING] = "starting",
        [FM_THREAD_ST_RUNNING] = "running",
        [FM_THREAD_ST_STOPPING] = "stopping"
    };
    const fm_cli_options_t *options = tui->options;
    erase();
    if(COLS < 54 || LINES < 11) {
        addnstr("Resize to 54x11 or press q to quit", COLS - 1);
        refresh();
        return;
    }
    int width = COLS - 2;
    int height = LINES - 8;
    if(width > FFT_SIZE) {
        width = FFT_SIZE;
    }
    if(height > HISTORY / tui->rows_per_cell) {
        height = HISTORY / tui->rows_per_cell;
    }
    attron(A_BOLD | A_REVERSE | COLOR_PAIR(1));
    mvhline(0, 0, ' ', width + 2);
    mvprintw(
        0,
        1,
        "FM Receiver   %s",
        options->hackrf ? "HackRF One" : "IQ file"
    );
    mvaddstr(0, width - 5, "q Quit");
    attrset(A_NORMAL);
    mvprintw(
        1,
        1,
        "IQ %.3f MS/s   %s %g kHz   %u us",
        options->dsp.iq_rate / 1e6,
        options->wav ? "WAV" : "ALSA",
        options->dsp.audio_rate / 1e3,
        options->dsp.deemphasis_us
    );
    draw_scale(options, width);
    draw_waterfall(tui, width, height);
    int y = 4 + height;
    mvprintw(y, 1, "%4d ", tui->floor_db);
    for(int i = 0; i < LEVELS; ++i) {
        add_wch(&tui->pixels[i][i]);
    }
    printw(" %3d dBFS", tui->floor_db + RANGE_DB);
    mvprintw(y, width - 14, "Hann   %d FFT", FFT_SIZE);
    attron(A_BOLD);
    mvprintw(y + 2, 1, "Source %s", states[snapshot->source]);
    mvprintw(y + 2, 1 + width / 3, "DSP %s", states[snapshot->dsp]);
    mvprintw(y + 2, 1 + width * 2 / 3, "Sink %s", states[snapshot->sink]);
    attroff(A_BOLD);
    draw_queue(
        y + 3,
        1,
        "IQ",
        snapshot->iq_count,
        snapshot->queue_size,
        width / 2 - 13
    );
    draw_queue(
        y + 3,
        1 + width / 2,
        "PCM",
        snapshot->pcm_count,
        snapshot->queue_size,
        width / 2 - 13
    );
    refresh();
}

static bool update(void *ctx, const fm_pipeline_snapshot_t *snapshot) {
    fm_tui_t *tui = ctx;
    int key = getch();
    if(key == 'q' || key == 'Q') {
        return true;
    }
    struct timespec now;
    if(clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
        return false;
    }
    int64_t ms = (int64_t) now.tv_sec * 1000 + now.tv_nsec / 1000000;
    if(ms >= tui->next_frame || key == KEY_RESIZE) {
        append_spectrum(tui);
        draw(tui, snapshot);
        tui->next_frame = ms + FRAME_MS;
    }
    return false;
}

bool fm_tui_open(
    fm_pipeline_monitor_t *monitor,
    const fm_cli_options_t *options
) {
    if(!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fprintf(stderr, "--tui requires a terminal on stdin and stdout\n");
        return false;
    }
    fm_tui_t *tui = calloc(1, sizeof(*tui));
    if(!tui) {
        perror("calloc");
        return false;
    }
    if(!defer_diagnostics(tui)) {
        free(tui);
        return false;
    }
    *monitor = (fm_pipeline_monitor_t
    ){.ctx = tui, .update = update, .samples = capture};
    tui->options = options;
    tui->floor_db = -100;
    atomic_init(&tui->ready, false);
    for(int i = 0; i < FFT_SIZE; ++i) {
        tui->window[i] = 0.5f - 0.5f * cosf(2 * M_PI * i / FFT_SIZE);
    }
    tui->plan = fft_create_plan(
        FFT_SIZE,
        tui->input,
        tui->spectrum,
        LIQUID_FFT_FORWARD,
        0
    );
    setlocale(LC_CTYPE, "");
    tui->screen = newterm(NULL, stdout, stdin);
    if(!tui->plan || !tui->screen || cbreak() == ERR || noecho() == ERR
       || nodelay(stdscr, true) == ERR) {
        fm_tui_close(monitor);
        fprintf(stderr, "Cannot initialize --tui\n");
        return false;
    }
    curs_set(0);
    init_pixels(tui);
    return true;
}

void fm_tui_close(fm_pipeline_monitor_t *monitor) {
    fm_tui_t *tui = monitor->ctx;
    if(tui->screen) {
        endwin();
        delscreen(tui->screen);
        fflush(stdout);
    }
    if(tui->plan) {
        fft_destroy_plan(tui->plan);
    }
    restore_diagnostics(tui);
    free(tui);
    *monitor = (fm_pipeline_monitor_t){0};
}
