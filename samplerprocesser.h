#ifndef SAMPLES_PROCESSER_H
#define SAMPLES_PROCESSER_H

// #include <kfr/all.hpp>
#include <QDebug>
#include <QObject>
#include <QVector>
#include <complex>
#include <cassert>
#include <liquid/liquid.h>

// #include <kfr/dsp/window.hpp>
// #include <kfr/base/univector.hpp>
// #include <kfr/dsp/biquad.hpp>
// #include <kfr/dsp/fir.hpp>
// #include <kfr/dsp/biquad.hpp>
// #include <kfr/dsp/fir_design.hpp>
// #include <kfr/dsp/iir_design.hpp>


class SamplesProcesser : public QObject 
{
    Q_OBJECT

public:
    SamplesProcesser(float sampleRate, float cutoff, size_t tapsCount, float stopbandAttenuation, float tau, QObject* parent = nullptr);
    ~SamplesProcesser();

private:
    void removeDC(QVector<std::complex<float>>& samples);
    firfilt_crcf createLPF(float sampleRate, float cutoffFrequency, size_t tapsCount, float stopbandAttenuation);

    template <typename U> QVector<U> decimate(const QVector<U>& samples, double& sampleRate, size_t factor);

    QVector<float> demodulate(const QVector<std::complex<float>>& samples);
    void applyLPF(QVector<std::complex<float>>& samples);
    void deemphase(QVector<float> &samples, double sampleRate);
    QVector<int16_t> normalize(const QVector<float>& samples, double sampleRate);

private:
    // kfr::filter_fir<kfr::f32, kfr::complex<kfr::f32>> m_lpf;
    firfilt_crcf m_lpf;
//
// signals:
//     void playoutSamples(QVector<int16_t> samples);

public slots:
    // QVector<int16_t> processSamples(kfr::univector<kfr::complex<kfr::f32>> samples, double sampleRate);
};

template<typename U>
inline QVector<U>
SamplesProcesser::decimate(const QVector<U> &samples, double& sampleRate, size_t factor)
{
    assert(!samples.empty());
    sampleRate = std::round(sampleRate / factor);
    QVector<U> decimatedSamples(samples.size() / factor);

    for (size_t i = 0; i != decimatedSamples.size(); ++i) {
        decimatedSamples[i] = samples[i * 6];
    }

    return decimatedSamples;
}

#endif // SAMPLES_PROCESSER_H
