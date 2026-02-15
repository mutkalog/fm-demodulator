#include "receiver.h"

// #include <SoapySDR/Types.hpp>
// #include <SoapySDR/Formats.hpp>
//
// namespace {
// constexpr size_t kSamplesChunkSize = 1024;
// }
//
//
// Receiver::Receiver(double sample_rate, double center_frequency)
//     : sample_rate_(sample_rate)
//     , center_frequency_(center_frequency) {
//     SoapySDR::KwargsList results = SoapySDR::Device::enumerate();
//
//     if (results.size() == 0) {
//         throw std::system_error(std::error_code(errno, std::system_category()),
//                                 "Cannot find any SDR device");
//     }
//
//     SoapySDR::Kwargs args = results[0];
//     dev_ = SoapySDR::Device::make(args);
//
//     if (dev_ == nullptr)
//         throw std::runtime_error("Unable to capture device");
//
//     dev_->setSampleRate(SOAPY_SDR_RX, 0, sample_rate_);
//     dev_->setFrequency(SOAPY_SDR_RX, 0, center_frequency_);
//
//     rx_stream_ = dev_->setupStream(SOAPY_SDR_RX, SOAPY_SDR_CS8);
//
//     if (rx_stream_ == nullptr)
//         throw std::runtime_error("Cannot setup stream");
//
//     if (dev_->activateStream(rx_stream_, 0, 0, 0) != 0)
//         throw std::runtime_error("Cannot activate stream");
// }
//
//
//
//
// // std::vector<std::complex<float>> Receiver::Receive() {
// std::vector<std::complex<int32_t> > Receiver::Receive() {
//     std::vector<std::complex<int32_t>> inCF32(kSamplesChunkSize);
//     std::vector<std::pair<int8_t, int8_t>> in(kSamplesChunkSize);
//
//     void*     buffs[] = {in.data()};
//     int       flags   = 0;
//     long long time_ns;
//
//     int samples_read = dev_->readStream(rx_stream_, buffs, kSamplesChunkSize, flags, time_ns);
//
//     // if constexpr (g_enableDebugPrint)
//         printf("ret = %d, flags = %d, timeNs = %lld\n", samples_read, flags, time_ns);
//
//     for (size_t i = 0; i != in.size(); ++i) {
//         // inCF32[i] = {((int8_t)in[i].first) / 127.0f, ((int8_t)in[i].second) / 127.0f};
//         inCF32[i] = {((int32_t)in[i].first) *, ((int32_t)in[i].second)};
//     }
//
//     return inCF32;
// }
