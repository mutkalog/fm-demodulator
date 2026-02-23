#include "samplerprocesser.h"

#include <kfr/dsp/window.hpp>
#include <kfr/dsp/biquad.hpp>
#include <kfr/dsp/fir_design.hpp>
#include <kfr/dsp/iir_design.hpp>

void SamplesProcesser::removeDC(kfr::univector<kfr::complex<kfr::f32> > &samples)
{
    // auto dc = kfr::mean(samples);
    // samples -= dc;
}

// kfr::filter_fir<kfr::f32, kfr::complex<kfr::f32> > SamplesProcesser::createLPF(double sampleRate, double cutoffFrequency, size_t tapsCount)
// {
//     kfr::univector<kfr::f32> taps(tapsCount);
//     kfr::expression_handle<kfr::f32> hann = kfr::to_handle(kfr::window_hann<kfr::f32>(taps.size()));

//     kfr::fir_lowpass(taps, cutoffFrequency / sampleRate, hann, true);

//     kfr::filter_fir<kfr::f32, std::complex<kfr::f32>> filter(taps);

//     return filter;
// }

kfr::univector<kfr::f32> SamplesProcesser::demodulate(const kfr::univector<kfr::complex<kfr::f32> > &samples)
{
    kfr::univector<kfr::f32> demodulatedSamples(samples.size() - 1);
    for (size_t i = 1; i != samples.size(); ++i) {
        /// @todo check what would be if we multiply by conj buf[i - 1]
        // demodulated_samples[i - 1] = std::arg(buf[i] * std::conj(buf[i - 1]));
        demodulatedSamples[i - 1] = std::arg(samples[i - 1] * std::conj(samples[i]));
    }

    return demodulatedSamples;
}

kfr::univector<kfr::f32> SamplesProcesser::deemphase(const kfr::univector<kfr::f32> &samples, double sampleRate)
{
    // kfr::univector<kfr::f32> output = kfr::iir<kfr::f32>(samples, m_iirParams);
    // return output;
}

QVector<int16_t> SamplesProcesser::normalize(const kfr::univector<kfr::f32> &samples, double sampleRate)
{
    auto denominator = std::abs(*std::max_element(samples.begin(), samples.end(),
                                                  [](const auto& lhs, const auto& rhs) {
                                                      return std::abs(lhs) < std::abs(rhs);
                                                  }
                                                  )
                                );

    QVector<int16_t> output(samples.size());
    auto factor = static_cast<int16_t>((1 << 15) - 1);

    std::transform(samples.begin(), samples.end(), output.begin(),
                   [denominator, factor](auto s) {
                       return static_cast<int16_t>((s / denominator) * factor);
                   }
                   );

    return output;
}

// kfr::iir_params<kfr::f32> SamplesProcesser::createDeemphasisIIRParams(double tau, double sampleRate)
// {
//     kfr::zpk analog;
//     analog.z = kfr::univector<kfr::complex<double>>{};
//     analog.p = { kfr::complex<double>(-1.0 / tau) };
//     analog.k = 1.0;

//     auto digital = kfr::internal::bilinear(analog, sampleRate);

//     return kfr::to_sos<kfr::f32>(digital);
// }

QVector<int16_t> SamplesProcesser::processSamples(kfr::univector<kfr::complex<kfr::f32> > samples, double sampleRate)
{
    removeDC(samples);
    // m_lpf.apply(samples);
    samples = decimate(samples, sampleRate, 3);
    samples.shrink_to_fit();
    auto demodulated = demodulate(samples);
    demodulated = deemphase(demodulated, sampleRate);
    demodulated = decimate(demodulated, sampleRate, 6);
    demodulated.shrink_to_fit();
    auto output = normalize(demodulated, sampleRate);

    // emit playoutSamples(output);
    return output;
}
