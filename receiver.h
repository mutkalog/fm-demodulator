#ifndef RECEIVER_H
#define RECEIVER_H

#include <SoapySDR/Device.hpp>


class Receiver
{
public:
    Receiver(double sample_rate, double center_frequency);

    // std::vector<std::complex<float>> Receive();
    std::vector<std::complex<int32_t>> Receive();

private:
    SoapySDR::Device* dev_;
    SoapySDR::Stream* rx_stream_;

    double sample_rate_;
    double center_frequency_;
};

#endif // RECEIVER_H
