#ifndef RECEIVER_H
#define RECEIVER_H

#include <SoapySDR/Device.hpp>
#include <SoapySDR/Types.hpp>
#include <SoapySDR/Formats.hpp>

#include <QDebug>

#include "input.h"


template <typename T, size_t kSamplesChunkSize>
class Receiver : public Input<T>
{
public:
    Receiver(double sample_rate, double center_frequency, double bandwidth, const std::string& sample_type = SOAPY_SDR_CS8) {
        SoapySDR::KwargsList results = SoapySDR::Device::enumerate();

        if (results.size() == 0) {
            throw std::system_error(std::error_code(errno, std::system_category()),
                                    "Cannot find any SDR device");
        }

        SoapySDR::Kwargs args = results[0];
        dev_ = SoapySDR::Device::make(args);

        if (dev_ == nullptr)
            throw std::runtime_error("Unable to capture device");

        SetSampleRate(sample_rate);
        SetCenterFrequency(center_frequency);
        SetBandwith(bandwidth);
        // qDebug() << dev_->getBandwidth(SOAPY_SDR_RX, 0) << bandwidth_;
        qDebug() << dev_->getSampleRate(SOAPY_SDR_RX, 0) << sample_rate_;
        // for (const auto& r : dev_->getBandwidthRange(SOAPY_SDR_RX, 0)) {
        //     qDebug() << r.minimum() << r.maximum() << r.step();
        // }

        
        dev_->setGain(SOAPY_SDR_RX, 0, "LNA", 32); // IF 
        dev_->setGain(SOAPY_SDR_RX, 0, "VGA", 50); // BB
        dev_->setGain(SOAPY_SDR_RX, 0, "AMP", 0);  // RF

        qDebug() << dev_->getGain(SOAPY_SDR_RX, 0) << bandwidth_;
        for (const auto& r : dev_->listGains(SOAPY_SDR_RX, 0)) {
            qDebug() << r << dev_->getGain(SOAPY_SDR_RX, 0, r);
            auto range = dev_->getGainRange(SOAPY_SDR_RX, 0, r);
            qDebug() << range.minimum() << range.maximum() << range.step();
        }


        rx_stream_ = dev_->setupStream(SOAPY_SDR_RX, sample_type);
        

        if (rx_stream_ == nullptr)
            throw std::runtime_error("Cannot setup stream");

        if (dev_->activateStream(rx_stream_, 0, 0, 0) != 0)
            throw std::runtime_error("Cannot activate stream");
    }
    
    void SetSampleRate(double sr_hz);
    void SetCenterFrequency(double cf_hz);
    void SetBandwith(double bw_hz);

    kfr::univector<kfr::complex<T>> Read() override;

private:
    SoapySDR::Device* dev_;
    SoapySDR::Stream* rx_stream_;

    double sample_rate_;
    double center_frequency_;
    double bandwidth_;

    static constexpr float lsb_ = 1 / 127.0f; 
};

template <typename T, size_t kSamplesChunkSize>
inline void 
Receiver<T, kSamplesChunkSize>::SetSampleRate(double sr_hz) {
    sample_rate_ = sr_hz;
    dev_->setSampleRate(SOAPY_SDR_RX, 0, sample_rate_);
}

template <typename T, size_t kSamplesChunkSize>
inline void 
Receiver<T, kSamplesChunkSize>::SetCenterFrequency(double cf_hz) {
    center_frequency_ = cf_hz;
    dev_->setFrequency(SOAPY_SDR_RX, 0, center_frequency_);
}

template <typename T, size_t kSamplesChunkSize>
inline void 
Receiver<T, kSamplesChunkSize>::SetBandwith(double bw_hz) {
    bandwidth_ = bw_hz;
    dev_->setBandwidth(SOAPY_SDR_RX, 0, bw_hz);
}

template <typename T, size_t kSamplesChunkSize>
inline kfr::univector<kfr::complex<T>> 
Receiver<T, kSamplesChunkSize>::Read() {
    kfr::univector<kfr::complex<T>> parsedSamples(kSamplesChunkSize);
    /// @todo make different raw samples types 
    kfr::univector<std::pair<int8_t, int8_t>> in(kSamplesChunkSize);

    void*     buffs[] = {in.data()};
    int       flags   = 0;
    long long time_ns;

    int samples_read = dev_->readStream(rx_stream_, buffs, kSamplesChunkSize, flags, time_ns);

    // if constexpr (g_enableDebugPrint)
        // printf("ret = %d, flags = %d, timeNs = %lld\n", samples_read, flags, time_ns);

    for (size_t i = 0; i != in.size(); ++i) {
        parsedSamples[i] = {static_cast<float>(in[i].first) * lsb_, static_cast<float>(in[i].second) * lsb_};
    }

    return parsedSamples;
} 


#endif // RECEIVER_H
