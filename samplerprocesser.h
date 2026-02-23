#ifndef SAMPLES_PROCESSER_H
#define SAMPLES_PROCESSER_H

// #include <kfr/all.hpp>
#include <QDebug>
#include <QObject>
#include <cassert>

// #include <kfr/dsp/window.hpp>
#include <kfr/base/univector.hpp>
// #include <kfr/dsp/biquad.hpp>
// #include <kfr/dsp/fir.hpp>
// #include <kfr/dsp/biquad.hpp>
// #include <kfr/dsp/fir_design.hpp>
// #include <kfr/dsp/iir_design.hpp>


class SamplesProcesser : public QObject 
{
    Q_OBJECT

public:
    SamplesProcesser(double sampleRate, double cutoff, size_t tapsCount, double tau, QObject* parent = nullptr) 
        : QObject(parent)
        // , m_lpf(createLPF(sampleRate, cutoff, tapsCount))
        // , m_iirParams(createDeemphasisIIRParams(tau, sampleRate))
    {}

private:
    void removeDC(kfr::univector<kfr::complex<kfr::f32>>& samples);
//     kfr::filter_fir<kfr::f32, kfr::complex<kfr::f32>> createLPF(double sampleRate, double cutoffFrequency, size_t tapsCount);

    template <typename U> kfr::univector<U> decimate(const kfr::univector<U>& samples, double& sampleRate, size_t factor);

    kfr::univector<kfr::f32> demodulate(const kfr::univector<kfr::complex<kfr::f32>>& samples);
//     kfr::iir_params<kfr::f32> createDeemphasisIIRParams(double tau, double sampleRate);
    kfr::univector<kfr::f32> deemphase(const kfr::univector<kfr::f32>& samples, double sampleRate);
    QVector<int16_t> normalize(const kfr::univector<kfr::f32>& samples, double sampleRate);

// private:
//     kfr::filter_fir<kfr::f32, kfr::complex<kfr::f32>> m_lpf;
//     kfr::iir_params<kfr::f32> m_iirParams;
//
// signals:
//     void playoutSamples(QVector<int16_t> samples);
//
public slots:
    QVector<int16_t> processSamples(kfr::univector<kfr::complex<kfr::f32>> samples, double sampleRate);
};

template<typename U>
inline kfr::univector<U>
SamplesProcesser::decimate(const kfr::univector<U> &samples, double& sampleRate, size_t factor)
{
    assert(!samples.empty());
    sampleRate = std::round(sampleRate / factor);
    kfr::univector<U> decimatedSamples(samples.size() / factor);

    for (size_t i = 0; i != decimatedSamples.size(); ++i) {
        decimatedSamples[i] = samples[i * 6];
    }

    return decimatedSamples;
}

#endif // SAMPLES_PROCESSER_H
