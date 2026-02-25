#include "fileinput.h"
// #include "receiver.h"
// #include "receiverthread.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <kfr/base/reduce.hpp>
#include <kfr/base/univector.hpp>

#include <kfr/dsp/fir_design.hpp>
#include <kfr/dsp/window.hpp>
#include <kfr/io.hpp>
#include <kfr/audio.hpp>

#include <liquid/liquid.h>

#include <QCoreApplication>
#include <QFile>
#include <QAudioSink>
#include <QAudioSource>
#include <QDebug>
#include <QBuffer>
#include <numeric>
#include <qaudiodevice.h>
#include <qmediadevices.h>
// #include "samplerprocesser.h"

#include <fstream>
#include <qobject.h>
#include <QThread>


// int sample_rate = e3;
// int target_rate = 44.1e3;
// int center_freq = 99.5e6;

size_t sample_rate = 800000;
constexpr size_t chunk_size  = 2048;


int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    // QThread* receiverThread = new QThread(&app);
    // SamplesPasser sp(sample_rate * 1.0, 100.5e6, 1.75e6, &app);
    // SamplesProcesser processer(sample_rate * 1.0, 125e3, 101, 75e-6, &app);
    //
    // // FileInput<float> file_input("../../fm_rds_250k_1Msamples.iq");
    FileInput file_input("../../own_samples.iq");
    auto buf = file_input.read();
    //
    //
    // // std::ofstream output("../../own_samples.iq", std::ios_base::out | std::ios_base::binary);
    // Receiver<float, chunk_size> receiver(sample_rate * 1.0, 100.5e6, 1.75e6);
    // for (size_t i = 0u; i != 512u; ++i) receiver.Read();
    //
    // kfr::univector<std::complex<kfr::f32>> buf(sample_rate * 4u);
    //
    // {
    //     auto bufptr = buf.begin();
    //     for (size_t i = 0u; i != (sample_rate * 4u) / chunk_size; ++i) {
    //         auto samples = receiver.Read();
    //
    //         if (samples.size() > 0) {
    //             std::copy(samples.begin(), samples.end(), bufptr);
    //             bufptr += samples.size();
    //             // buf.push_back(samples);
    //             // filter.apply(samples.data(), samples.size());
    //             // output.write(reinterpret_cast<char*>(samples.data()), samples.size() * sizeof(decltype(samples[0])));
    //         }
    //     }
    // }

    qDebug() << "dsp";

    // kfr::univector<std::complex<float>> vec = kfr::make_univector(buf);
    // auto dc = kfr::mean(vec);
    // std::cout << dc << " mean kfr" << std::endl;
    // (0.025737,-0.00811558) mean
    // (0.0257295,-0.00811553) mean kfr
    // vec -= dc;


    std::complex<float> mean{};
    mean = std::accumulate(buf.begin(), buf.end(), std::complex<float>{}) / static_cast<float>(buf.size());
    std::cout << mean << " mean" << std::endl;

    std::transform(buf.begin(), buf.end(), buf.begin(), [mean](auto& item) {
            return item - mean;
        }
    );

    qDebug() << "filter";

    float cutoff = 0.15625f;
    unsigned tapsCount = 150u;
    std::vector<float> taps(tapsCount);
    liquid_firdes_kaiser(tapsCount, cutoff, 60.0f, 0.0f, taps.data());

    firfilt_crcf filter = firfilt_crcf_create(taps.data(), tapsCount);

    auto start = std::chrono::steady_clock::now();
    QVector<std::complex<float>> fs(buf.size());

    qDebug() << "new ver";

    for (size_t i = 0; i != fs.size(); ++i) {
        firfilt_crcf_push(filter, buf[i]);
        firfilt_crcf_execute(filter, &buf[i]);
    }

    firfilt_crcf_destroy(filter);

    // kfr::univector<kfr::f32, 250> taps64;
    // kfr::expression_handle<kfr::f32> hann = kfr::to_handle(kfr::window_hann<kfr::f32>(taps64.size()));

    // kfr::fir_lowpass(taps64, 0.15625, hann, true);

    // kfr::filter_fir<kfr::f32, std::complex<kfr::f32>> filter(taps64);

    qDebug() << "apply";
    // filter.apply(buf);

    // auto* ptr = buf.data();
    // for (size_t i = 0; i != buf.size() / chunk_size; ++i) {
    //     filter.apply(ptr, chunk_size);
    //     ptr += chunk_size;
    // }

    qDebug() << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);

    qDebug() << "decimating";

    sample_rate /= 3;
    std::vector<std::complex<float>> samples(buf.size() / 3);
    for (size_t i = 0; i != samples.size(); ++i) {
        samples[i] = buf[i * 3];
    }

    std::vector<float> demodulated_samples(samples.size() - 1);
    for (size_t i = 1; i != samples.size(); ++i) {
        /// @todo check what would be if we multiply by conj buf[i - 1]
        // demodulated_samples[i - 1] = std::arg(buf[i] * std::conj(buf[i - 1]));
        demodulated_samples[i - 1] = std::arg(samples[i - 1] * std::conj(samples[i]));
    }

    std::vector<float> view = demodulated_samples;

    // kfr::zpk analog;
    // analog.z = kfr::univector<kfr::complex<double>>{};
    // analog.p = {kfr::complex<double>(-1.0 / 75.0e-6)};
    // analog.k = 1.0;

    // auto digital = kfr::internal::bilinear(analog, sample_rate);
    // kfr::iir_params<kfr::f32> params = kfr::to_sos<kfr::f32>(digital);
    // kfr::univector<kfr::f32> iir_output = kfr::iir<kfr::f32>(view, params);

    auto a = std::exp(-1.0 / (sample_rate * 75.0e-6));
    auto b = 1.0 - a;

    std::vector<float> iir_output(view.size());
    float prev = 0.0;
    for (size_t i = 0; i != view.size(); ++i) {
        view[i] = a * view[i - 1] + b * view[i]; 
        prev = view[i];
    }
    iir_output = std::move(view);

    sample_rate /= 6;
    std::vector<double> decimated_samples(iir_output.size() / 6);
    for (size_t i = 0; i != decimated_samples.size(); ++i) {
        decimated_samples[i] = iir_output[i * 6];
    }

    auto norm_denominator = (*std::max_element(decimated_samples.begin(), decimated_samples.end(),
            [](const auto& lhs, const auto& rhs) {
                return std::abs(lhs) < std::abs(rhs);
            }));

    // auto norm_denominator = std::abs(*std::max_element(decimated_samples.begin(), decimated_samples.end(),
    //         [](const auto& lhs, const auto& rhs) {
    //             return std::abs(lhs) < std::abs(rhs);
    //         }));

    std::cout << norm_denominator << std::endl;

    QVector<int16_t> output(decimated_samples.size());
    auto factor = static_cast<int16_t>((1 << 15) - 1);

    std::transform(decimated_samples.begin(), decimated_samples.end(), output.begin(),
            [norm_denominator, factor](auto s){ return static_cast<int16_t>((s / norm_denominator) * factor); });

    std::transform(decimated_samples.begin(), decimated_samples.end(), decimated_samples.begin(),
            [norm_denominator, factor](auto s){ return (s / norm_denominator); });

    // qDebug() << "writing";
    //
    // kfr::audio_data_interleaved data(decimated_samples.data(), 1, decimated_samples.size());  
    //
    // auto encoder = kfr::create_wave_encoder();
    // kfr::audiofile_format format;
    //
    //
    // format.container = kfr::audiofile_container::wave;
    // format.codec = kfr::audiofile_codec::lpcm;
    // format.bit_depth = 16;  // 16-bit PCM
    // qDebug() << sample_rate;
    // format.sample_rate = sample_rate;
    // format.channels = 1;
    //
    // auto opened = encoder->open("../../output.wav", format);
    // if (!opened) {
    //     std::cerr << "Error opening file: " << kfr::to_string(opened.error()) << std::endl;
    //     return 1;
    // }
    //
    // auto written = encoder->write(data);
    // if (!written) {
    //     std::cerr << "Error writing: " << kfr::to_string(written.error()) << std::endl;
    // }

    // auto closed = encoder->close();
    // if (closed) {
    //     std::cout << "Wrote " << *closed << " frames" << std::endl;
    // }

    qDebug() << "done";

    // QFile sourceFile;
    // sourceFile.setFileName("../../output.wav");
    // sourceFile.open(QIODevice::ReadOnly);

    QAudioFormat outputFormat;
    outputFormat.setSampleFormat(QAudioFormat::Int16);
    outputFormat.setChannelCount(1);
    outputFormat.setSampleRate(sample_rate);

    QAudioDevice info(QMediaDevices::defaultAudioOutput());
    if (!info.isFormatSupported(outputFormat)) {
        qWarning() << "Format not supported";
    }

    QBuffer buffer;
    buffer.setData(reinterpret_cast<const char*>(output.data()), output.size() * sizeof(decltype(output[0])));
    qDebug() << buffer.size();
    buffer.open(QIODevice::ReadOnly);

    QAudioSink audio(outputFormat);
    // audio.start(&sourceFile);
    audio.start(&buffer);
    return app.exec();
}
