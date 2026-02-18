#include "fileinput.h"
#include "receiver.h"
#include <algorithm>
#include <iostream>
#include <kfr/base/reduce.hpp>
#include <kfr/base/univector.hpp>

#define KFR_BASETYPE_F32

#include <kfr/dsp/fir_design.hpp>
#include <kfr/dsp/window.hpp>
#include <kfr/io.hpp>
#include <kfr/audio.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QAudioSink>
#include <QDebug>
#include <qmediadevices.h>

#include <fstream>


// int sample_rate = e3;
// int target_rate = 44.1e3;
// int center_freq = 99.5e6;

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    // FileInput<float> file_input("../../fm_rds_250k_1Msamples.iq");
    FileInput<kfr::f32> file_input("../../own_samples.iq");
    kfr::univector<std::complex<kfr::f32>> buf = kfr::make_univector(file_input.Read());


    size_t sample_rate = 800000;
    constexpr size_t chunk_size  = 2048;
    // std::ofstream output("../../own_samples.iq", std::ios_base::out | std::ios_base::binary);
    // Receiver<float, chunk_size> receiver(sample_rate * 1.0, 100.5e6, 1.75e6);
    // for (size_t i = 0u; i != 512u; ++i) receiver.Read();
    // 
    // for (size_t i = 0u; i != (sample_rate * 4u) / chunk_size; ++i) {
    //     auto samples = receiver.Read();
    //     if (samples.size() > 0) {
    //         // filter.apply(samples.data(), samples.size());
    //         output.write(reinterpret_cast<char*>(samples.data()), samples.size() * sizeof(decltype(samples[0])));
    //     }
    // }

    
    qDebug() << "dsp";

    auto dc = kfr::mean(buf);
    buf -= dc;
    qDebug() << "filter";

    kfr::univector<kfr::f32, 64> taps64;
    kfr::expression_handle<kfr::f32> hann = kfr::to_handle(kfr::window_hann<kfr::f32>(taps64.size()));

    kfr::fir_lowpass(taps64, 0.15625, hann, true);

    kfr::filter_fir<kfr::f32, std::complex<kfr::f32>> filter(taps64);

    qDebug() << "apply";
    filter.apply(buf);

    qDebug() << "decimating";
    sample_rate /= 3;
    std::vector<std::complex<kfr::f32>> samples(buf.size() / 3);
    for (size_t i = 0; i != samples.size(); ++i) {
        samples[i] = buf[i * 3];
    }

    std::vector<float> demodulated_samples(samples.size() - 1);
    for (size_t i = 1; i != samples.size(); ++i) {
        /// @todo check what would be if we multiply by conj buf[i - 1]
        // demodulated_samples[i - 1] = std::arg(buf[i] * std::conj(buf[i - 1]));
        demodulated_samples[i - 1] = std::arg(samples[i - 1] * std::conj(samples[i]));
    }
    
    sample_rate /= 6;
    std::vector<double> decimated_samples(demodulated_samples.size() / 6);
    
    for (size_t i = 0; i != decimated_samples.size(); ++i) {
        decimated_samples[i] = demodulated_samples[i * 6];
    }
    
    auto norm_denominator = *std::max_element(decimated_samples.begin(), decimated_samples.end(),
            [](const auto& lhs, const auto& rhs) {
                return std::abs(lhs) < std::abs(rhs);
            });
    
    std::cout << norm_denominator << std::endl;
    
    
    auto factor = static_cast<int16_t>((1 << 16) - 1);
    std::transform(decimated_samples.begin(), decimated_samples.end(), decimated_samples.begin(),
            [norm_denominator](auto s){ return s / norm_denominator; });


    qDebug() << "writing";
    
    kfr::audio_data_interleaved data(decimated_samples.data(), 1, decimated_samples.size());  
    data.multiply(factor);

    auto encoder = kfr::create_wave_encoder();
    kfr::audiofile_format format;

    format.container = kfr::audiofile_container::wave;
    format.codec = kfr::audiofile_codec::lpcm;
    format.bit_depth = 16;  // 16-bit PCM
    qDebug() << sample_rate;
    format.sample_rate = sample_rate;
    format.channels = 1;

    auto opened = encoder->open("../../output.wav", format);
    if (!opened) {
        std::cerr << "Error opening file: " << kfr::to_string(opened.error()) << std::endl;
        return 1;
    }

    auto written = encoder->write(data);
    if (!written) {
        std::cerr << "Error writing: " << kfr::to_string(written.error()) << std::endl;
    }

    auto closed = encoder->close();
    if (closed) {
        std::cout << "Wrote " << *closed << " frames" << std::endl;
    }
    
    qDebug() << "done";
    
    // QFile sourceFile;
    // sourceFile.setFileName("output.wav");
    // sourceFile.open(QIODevice::ReadOnly);
    // 
    // QAudioFormat outputFormat;
    // outputFormat.setSampleFormat(QAudioFormat::Int16);
    // outputFormat.setChannelCount(1);
    // outputFormat.setSampleRate(44100);
    // 
    // QAudioDevice info(QMediaDevices::defaultAudioOutput());
    // if (!info.isFormatSupported(outputFormat)) {
    //     qWarning() << "Format not supported";
    // }
    // 
    // QAudioSink audio(outputFormat);
    // audio.start(&sourceFile);
    
    // return app.exec();
}
