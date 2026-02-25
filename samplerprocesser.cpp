#include "samplerprocesser.h"
#include <liquid/liquid.h>

// #include <kfr/dsp/window.hpp>
// #include <kfr/dsp/biquad.hpp>
// #include <kfr/dsp/fir_design.hpp>
// #include <kfr/dsp/iir_design.hpp>


SamplesProcesser::SamplesProcesser(float sampleRate, float cutoff, size_t tapsCount, float stopbandAttenuation, float tau, QObject* parent) 
        : QObject(parent)
        , m_lpf(createLPF(sampleRate, cutoff, tapsCount, 60.0f))
        // , m_iirParams(createDeemphasisIIRParams(tau, sampleRate))
    { }

SamplesProcesser::~SamplesProcesser() 
{
    firfilt_crcf_destroy(m_lpf);
}

void SamplesProcesser::removeDC(QVector<std::complex<float>>& samples)
{
    // auto dc = kfr::mean(samples);
    // samples -= dc;
}

firfilt_crcf SamplesProcesser::createLPF(float sampleRate, float cutoffFrequency, size_t tapsCount, float stopbandAttenuation)
{
    std::vector<float> taps(tapsCount);
    liquid_firdes_kaiser(tapsCount, cutoffFrequency / sampleRate, stopbandAttenuation, 0.0f, taps.data());

    return firfilt_crcf_create(taps.data(), tapsCount);

    // auto start = std::chrono::steady_clock::now();
    // std::vector<std::complex<float>> fs(buf.size());
    // for (size_t i = 0; i != fs.size(); ++i) {
    //     firfilt_crcf_push(filter, buf[i]);
    //     firfilt_crcf_execute(filter, &fs[i]);
    // }
}

void SamplesProcesser::applyLPF(QVector<std::complex<float>>& samples) 
{
    for (size_t i = 0; i != samples.size(); ++i) {
        firfilt_crcf_push(m_lpf, samples[i]);
        firfilt_crcf_execute(m_lpf, &samples[i]);
    }
}

QVector<float> SamplesProcesser::demodulate(const QVector<std::complex<float>>& samples)
{
    QVector<float> demodulatedSamples(samples.size() - 1);
    for (size_t i = 1; i != samples.size(); ++i) {
        /// @todo check what would be if we multiply by conj buf[i - 1]
        // demodulated_samples[i - 1] = std::arg(buf[i] * std::conj(buf[i - 1]));
        demodulatedSamples[i - 1] = std::arg(samples[i - 1] * std::conj(samples[i]));
    }

    return demodulatedSamples;
}

void SamplesProcesser::deemphase(QVector<float> &samples, double sampleRate)
{
    auto a = std::exp(-1.0 / (sampleRate * 75.0e-6));
    auto b = 1.0 - a;
    float prev = 0.0;
    for (size_t i = 0; i != samples.size(); ++i) {
        samples[i] = a * prev + b * view[i]; 
        prev = view[i];
    }
    iir_output = std::move(view);
}

// QVector<int16_t> SamplesProcesser::normalize(const kfr::univector<kfr::f32> &samples, double sampleRate)
// {
//     auto denominator = std::abs(*std::max_element(samples.begin(), samples.end(),
//                                                   [](const auto& lhs, const auto& rhs) {
//                                                       return std::abs(lhs) < std::abs(rhs);
//                                                   }
//                                                   )
//                                 );
//
//     QVector<int16_t> output(samples.size());
//     auto factor = static_cast<int16_t>((1 << 15) - 1);
//
//     std::transform(samples.begin(), samples.end(), output.begin(),
//                    [denominator, factor](auto s) {
//                        return static_cast<int16_t>((s / denominator) * factor);
//                    }
//                    );
//
//     return output;
// }
//
// // kfr::iir_params<kfr::f32> SamplesProcesser::createDeemphasisIIRParams(double tau, double sampleRate)
// // {
// //     kfr::zpk analog;
// //     analog.z = kfr::univector<kfr::complex<double>>{};
// //     analog.p = { kfr::complex<double>(-1.0 / tau) };
// //     analog.k = 1.0;
//
// //     auto digital = kfr::internal::bilinear(analog, sampleRate);
//
// //     return kfr::to_sos<kfr::f32>(digital);
// // }
//
// QVector<int16_t> SamplesProcesser::processSamples(kfr::univector<kfr::complex<kfr::f32> > samples, double sampleRate)
// {
//     removeDC(samples);
//     // m_lpf.apply(samples);
//     samples = decimate(samples, sampleRate, 3);
//     samples.shrink_to_fit();
//     auto demodulated = demodulate(samples);
//     demodulated = deemphase(demodulated, sampleRate);
//     demodulated = decimate(demodulated, sampleRate, 6);
//     demodulated.shrink_to_fit();
//     auto output = normalize(demodulated, sampleRate);
//
//     // emit playoutSamples(output);
//     return output;
// }
