#include <limits.h>
#include <liquid/liquid.h>
#include <string.h>
#include <math.h>
#include <alsa/asoundlib.h>
#include <time.h>
#include <stdbool.h>

#include "fm_thread.h"
#include "spsc_q.h"

int32_t sample_rate = 800000;

#include "iq_file_dev.h"
#include "hackrf_one_dev.h"
#if defined(DEBUG)
#define dprintf(...) printf(__VA_ARGS__)
#else
#define dprintf(...)
#endif

#define DEFAULT_SAMPLES_CHUNK 8192
#define DECIMATED_SAMPLES_CHUNK DEFAULT_SAMPLES_CHUNK / 6
#define DEFAULT_BYTES_CHUNK(elem_size) DEFAULT_SAMPLES_CHUNK *(elem_size)
#define SAMPLES_COUNT 1000000
#define DECIMATED_SC 1000000 / 6

#define foreach_sample(arr, iter, size) \
    for(typeof(arr) iter = arr; iter < (arr) + (size); ++iter)

static inline float find_abs_max(float *samples_arr, size_t size) {
    float max_val = fabsf(*samples_arr);
    foreach_sample(samples_arr, sample, size) {
        if(fabsf(*sample) > max_val) {
            max_val = *sample;
        }
    }
    return max_val;
}
#include "fm_receiver.h"
static int init_rcvr(const char *path) {
    spsc_queue_t rcvr_pipe;
    int rc = spsc_queue_init(
        &rcvr_pipe, 16, DEFAULT_SAMPLES_CHUNK, sizeof(complex float)
    );
    if(rc) {
        fprintf(stderr, "failed to init rcvr pipe\n");
        return EXIT_FAILURE;
    }

    iq_file_ctx_t file_ctx = {0};
    fm_rcvr_ctx_t rcvr_ctx = {
        .open_params = {
            .dev_type = SDR_RCVR_TYPE_FILE,
            .file_open_params.iq_file = path,
            .file_open_params.sample_size = sizeof(float complex)
        },
        .ops = &iq_file_ops,
        .dev_ctx = &file_ctx
    };
    fm_thread_context_t ctx = {
        .out_pipe = &rcvr_pipe,
        .priv_data = &rcvr_ctx,
        .fm_thread_init = fm_rcvr_thread_init,
        .fm_thread_process = fm_rcvr_thread_process,
        .fm_thread_destroy = fm_rcvr_thread_destroy
    };
    rc = fm_thread_create(&ctx);
    if(rc) {
        fprintf(stderr, "failed to start receiver: %s\n", strerror(rc));
        spsc_queue_destroy(&rcvr_pipe);
        return EXIT_FAILURE;
    }
    float complex samples[DEFAULT_SAMPLES_CHUNK];
    samples_chunk_t block = {.samples = samples};
    size_t total = 0;
    spsc_queue_error_t queue_rc;
    while((queue_rc = spsc_queue_consume(
               &rcvr_pipe, &block, DEFAULT_SAMPLES_CHUNK
           )) == SPSC_QUEUE_ERR_OK) {
        total += (size_t) block.size;
    }
    if(queue_rc != SPSC_QUEUE_ERR_CLOSED) {
        fm_thread_stop(&ctx);
    }
    fm_thread_error_t result = fm_thread_join(&ctx);
    spsc_queue_destroy(&rcvr_pipe);
    if(result != FM_THREAD_ERR_EOF || queue_rc != SPSC_QUEUE_ERR_CLOSED) {
        fprintf(
            stderr, "receiver failed: thread=%d source=%d\n",
            result, rcvr_ctx.last_error
        );
        return EXIT_FAILURE;
    }
    printf("received %zu IQ samples\n", total);
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[]) {
    // spsc_queue_t q;
    // int rc = spsc_queue_init(&q, 10);
    // printf("spsc init error %d\n", rc);
    // rc = spsc_queue_destroy(&q);
    // printf("spsc destroy error %d\n", rc);
    // uint32_t v1 = (1u << 32u) - 1;
    // uint32_t v2 = 0;
    // uint32_t v3 = v2 - v1;
    // printf("v1 %u, v2 %u, %u\n", v1, v2, v2 - v1);
    // exit(0);

    // fm_thread_context_t *rcvr_ctx = calloc(1, sizeof(fm_thread_context_t));
    // rcvr_ctx->fm_thread_init = fm_thread_init;
    // rcvr_ctx->fm_thread_process = fm_thread_process;
    // rcvr_ctx->fm_thread_destroy = fm_thread_destroy;
    // pthread_t tid = fm_thread_create(0, 1, rcvr_ctx);
    // printf("created thread with tid %lX in %s\n", tid, __func__);

    return init_rcvr(argc > 1 ? argv[1] : "own_samples4.iq");
    sdr_rcvr_open_params_t open_params = {
        // .file_open_params.iq_file = "../../fm_rds_250k_1Msamples4.iq"
        .file_open_params.iq_file = "../../own_samples4.iq",
        .file_open_params.sample_size = 8
    };

    // struct sdr_rcvr_open_params_t open_params = {
    //     // .hw_open_params.sample_rate = 10e6,
    //     .hw_open_params.sample_rate = 800000,
    //     .hw_open_params.center_frequency = 100.5e6,
    //     .hw_open_params.bandwidth = 800000,
    // };

    float st1_decim_coef = 250000 * 1.0 / sample_rate * 1.0;
    resamp_crcf filter =
        // resamp_crcf_create(st1_decim_coef, 128, 0.15625f, 80.0f, 32);
        resamp_crcf_create(st1_decim_coef, 128, 0.15f, 80.0f, 32);

    // {
    //     int i = 0;
    //     unsigned num_wrtn;
    //     float complex data[DEFAULT_SAMPLES_CHUNK];
    //     float complex dcmtd_st1[DEFAULT_SAMPLES_CHUNK];
    //     memset(&data, 0, DEFAULT_BYTES_CHUNK(sizeof(float complex)));
    //
    //     while(i++ < 10) {
    //         int rc = resamp_crcf_execute_block(
    //             filter,
    //             data,
    //             DEFAULT_SAMPLES_CHUNK,
    //             dcmtd_st1,
    //             &num_wrtn
    //         );
    //
    //         printf(
    //             "rc = %d, num_in = %d, num_wrtn = %u\n",
    //             rc,
    //             DEFAULT_SAMPLES_CHUNK,
    //             num_wrtn
    //         );
    //     }
    // }
    //
    float st2_decim_coef = 48000.0f / 250000.0f;

    /* Cutoff freq here are 0.096 because it is Naquist freq.
     * All freq components above (target_freq / curr_freq) / 2 are cutted off.
     */
    resamp_rrrf filter_f =
        resamp_rrrf_create(st2_decim_coef, 128, 0.096f, 80.0f, 64);
    // {
    //     int i = 0;
    //     unsigned num_wrtn;
    //     float data[DEFAULT_SAMPLES_CHUNK];
    //     float dcmtd_st2[DEFAULT_SAMPLES_CHUNK];
    //     memset(&data, 0, DEFAULT_BYTES_CHUNK(sizeof(float)));
    //
    //     while(i++ < 10) {
    //         int rc = resamp_rrrf_execute_block(
    //             filter_f,
    //             data,
    //             DEFAULT_SAMPLES_CHUNK,
    //             dcmtd_st2,
    //             &num_wrtn
    //         );
    //
    //         printf(
    //             "rc = %d, num_in = %d, num_wrtn = %u\n",
    //             rc,
    //             DEFAULT_SAMPLES_CHUNK,
    //             num_wrtn
    //         );
    //     }
    // }

    snd_pcm_t *pcm;
    snd_pcm_open(&pcm, "default", SND_PCM_STREAM_PLAYBACK, 0);
    if(snd_pcm_set_params(
           pcm,
           SND_PCM_FORMAT_S16,
           SND_PCM_ACCESS_RW_INTERLEAVED,
           1,
           // sample_rate / 6 / 3,
           sample_rate * st1_decim_coef * st2_decim_coef,
           1,
           100000
       )) {

        printf("SMTH WENT WRONG\n");
    }

    iq_file_ctx_t file_ctx = {0};
    int fd = iq_file_ops.open(&file_ctx, &open_params);
    if(fd) {
        printf("wrong fd\n");
    }

    float complex data[DEFAULT_SAMPLES_CHUNK];
    memset(&data, 0, DEFAULT_BYTES_CHUNK(sizeof(float complex)));
    int read = 0;
    bool start = true;

    float a = exp(-1.0 / ((sample_rate * st1_decim_coef) * 75.0e-6));
    float b = 1.0 - a;

    int i = 0;
    while((read = iq_file_ops
                      // (read = hackrf_one_ops
                      .read(&file_ctx, data, DEFAULT_SAMPLES_CHUNK))
          > 0) {

        printf("read %d\n", read);
        int samples_read = read;

        complex float dcmtd_st1[DEFAULT_SAMPLES_CHUNK];
        uint32_t num_wrtn = 0;

        int rc = resamp_crcf_execute_block(
            filter,
            data,
            samples_read,
            dcmtd_st1,
            &num_wrtn
        );

        printf(
            "rc = %d, num_in = %d, num_wrtn = %u\n",
            rc,
            samples_read,
            num_wrtn
        );
        if(rc) {
            printf("FUCK UP\n");
            continue;
        }

        samples_read = num_wrtn;

        float demodulated_samples[DEFAULT_SAMPLES_CHUNK];
        static float complex prev_d = 0.0;
        for(size_t i = 0; i != samples_read; ++i) {
            demodulated_samples[i] = cargf(prev_d * conj(dcmtd_st1[i]));
            prev_d = dcmtd_st1[i];
        }

        float iir_output[DEFAULT_SAMPLES_CHUNK];
        static float prev = 0.0;
        for(size_t i = 0; i != samples_read; ++i) {
            iir_output[i] = a * prev + b * demodulated_samples[i];
            prev = iir_output[i];
        }

        float ds[DECIMATED_SAMPLES_CHUNK];
        rc = resamp_rrrf_execute_block(
            filter_f,
            iir_output,
            samples_read,
            ds,
            &num_wrtn
        );
        printf(
            "st2: rc = %d, num_in = %d, num_wrtn = %u\n",
            rc,
            samples_read,
            num_wrtn
        );
        if(rc) {
            printf("FUCK UP 2\n");
            continue;
        }

        samples_read = num_wrtn;

        static float max_val = 0.0;
        float pr = max_val;
        max_val = fmax(find_abs_max(ds, samples_read), max_val);
        if(pr != max_val) {
            printf("max val changed %f\n", max_val);
        }

        int16_t factor = INT16_MAX;
        int16_t res[DECIMATED_SAMPLES_CHUNK];
        for(size_t i = 0; i < samples_read; ++i) {
            res[i] = (int) ((ds[i] / max_val) * factor);
        }

        // static float gain = 1.0f;  // начальное усиление
        // float target_gain = fmaxf(find_abs_max(ds, samples_read), 1e-3f);
        // // Плавно подстраиваем gain к целевому значению с постоянной времени
        // // ~0.1 сек
        // float alpha = 0.01f;  // скорость подстройки
        // gain = alpha * target_gain + (1.0f - alpha) * gain;
        //
        // for(size_t i = 0; i < samples_read; ++i) {
        //     res[i] = (int16_t) (ds[i] / gain * factor);
        // }

        size_t chunk_size = samples_read;
        snd_pcm_sframes_t wrtn = snd_pcm_writei(pcm, res, chunk_size);
    }
    iq_file_ops.close(&file_ctx);
}
