#include "fileinput.h"
#include "receiver.h"
#include <algorithm>
#include <iostream>
#include <kfr/io.hpp>
#include <kfr/audio.hpp>


int sample_rate = 250e3;
int target_rate = 44.1e3;
int center_freq = 99.5e6;

int main() {
    FileInput<std::complex<float>> file_input("../../fm_rds_250k_1Msamples.iq");
    auto buf = file_input.Read();

    std::vector<float> demodulated_samples(buf.size() - 1);
    for (size_t i = 1; i != buf.size(); ++i) {
        /// @todo check what would be if we multiply by conj buf[i - 1]
        // demodulated_samples[i - 1] = std::arg(buf[i] * std::conj(buf[i - 1]));
        demodulated_samples[i - 1] = std::arg(buf[i - 1] * std::conj(buf[i]));
    }

    sample_rate /= 6;
    std::vector<float> decimated_samples(demodulated_samples.size() / 6);

    for (size_t i = 0; i != decimated_samples.size(); ++i) {
        decimated_samples[i] = demodulated_samples[i * 6];
    }
    
    auto norm_denominator = *std::max_element(decimated_samples.begin(), decimated_samples.end(),
            [](const auto& lhs, const auto& rhs) {
                return std::abs(lhs) < std::abs(rhs);
            });

    std::cout << norm_denominator << std::endl;


    auto factor = static_cast<int16_t>((1 << 16) - 1);
    std::transform(decimated_samples.begin(), decimated_samples.end(), decimated_samples.begin(),
            [norm_denominator](auto s){ return s / norm_denominator; });

    
    kfr::audio_data_interleaved data(1, decimated_samples.size());  

    auto encoder = kfr::create_wave_encoder();
    kfr::audiofile_format format;
    format.container = kfr::audiofile_container::wave;
    format.codec = kfr::audiofile_codec::lpcm;
    format.bit_depth = 16;  // 16-bit PCM
    format.sample_rate = 44100;
    format.channels = 1;
}
