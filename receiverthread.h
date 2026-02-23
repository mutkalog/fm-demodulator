#ifndef RECEIVER_THREAD_H
#define RECEIVER_THREAD_H

#include <QDebug>
#include <QObject>
#include <kfr/base/univector.hpp>

#include "receiver.h"


class SamplesPasser : public QObject 
{
    Q_OBJECT

public:
    SamplesPasser(double sampleRate, double centerFrequency,
                  double bandwidth, QObject* parent = nullptr) 
        : QObject(parent)
        , m_receiver(sampleRate, centerFrequency, bandwidth) 
    {}

private:
    Receiver<kfr::f32, 2048> m_receiver;

signals:
    void samplesReady(kfr::univector<kfr::complex<kfr::f32>> samples);

public slots:
    void getSamplesReady();
};


inline void 
SamplesPasser::getSamplesReady() 
{
    auto samples = m_receiver.Read();

    if (!samples.empty()) {
        emit samplesReady(samples);
    }
}

#endif // RECEIVER_THREAD_H
