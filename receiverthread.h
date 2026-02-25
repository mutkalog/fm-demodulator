#ifndef RECEIVER_THREAD_H
#define RECEIVER_THREAD_H

#include <QDebug>
#include <QObject>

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
    Receiver m_receiver;

signals:
    void samplesReady(QVector<std::complex<float>> samples);

public slots:
    void getSamplesReady();
};


inline void 
SamplesPasser::getSamplesReady() 
{
    auto samples = m_receiver.read();

    if (!samples.empty()) {
        emit samplesReady(samples);
    }
}

#endif // RECEIVER_THREAD_H
