#ifndef RECEIVER_H
#define RECEIVER_H

#include <SoapySDR/Device.hpp>
#include <SoapySDR/Types.hpp>
#include <SoapySDR/Formats.hpp>
#include "input.h"


template <typename T, size_t kSamplesChunkSize>
class Receiver : public Input<T>
{
public:
    Receiver(double sample_rate, double center_frequency, const std::string& sample_type = SOAPY_SDR_CS8)
        : sample_rate_(sample_rate)
        , center_frequency_(center_frequency) {
        SoapySDR::KwargsList results = SoapySDR::Device::enumerate();

        if (results.size() == 0) {
            throw std::system_error(std::error_code(errno, std::system_category()),
                                    "Cannot find any SDR device");
        }

        SoapySDR::Kwargs args = results[0];
        dev_ = SoapySDR::Device::make(args);

        if (dev_ == nullptr)
            throw std::runtime_error("Unable to capture device");

        dev_->setSampleRate(SOAPY_SDR_RX, 0, sample_rate_);
        dev_->setFrequency(SOAPY_SDR_RX, 0, center_frequency_);

        rx_stream_ = dev_->setupStream(SOAPY_SDR_RX, sample_type);

        if (rx_stream_ == nullptr)
            throw std::runtime_error("Cannot setup stream");

        if (dev_->activateStream(rx_stream_, 0, 0, 0) != 0)
            throw std::runtime_error("Cannot activate stream");
    }

    // std::vector<std::complex<float>> Receive();
    // std::vector<std::complex<int32_t>> Receive();
    std::vector<std::complex<T>> Read() override;

private:
    SoapySDR::Device* dev_;
    SoapySDR::Stream* rx_stream_;

    double sample_rate_;
    double center_frequency_;
    static constexpr float lsb_ = 1 / 127.0f; 
};

template <typename T, size_t kSamplesChunkSize>
inline std::vector<std::complex<T>> 
Receiver<T, kSamplesChunkSize>::Read() {
    std::vector<std::complex<T>> parsedSamples(kSamplesChunkSize);
    /// @todo make different raw samples types 
    std::vector<std::pair<int8_t, int8_t>> in(kSamplesChunkSize);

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
