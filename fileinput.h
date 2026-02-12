#ifndef FILEINPUT_H
#define FILEINPUT_H

#include "input.h"
#include <iostream>
#include <string>
#include <fstream>


template <typename T>
class FileInput : public Input<T> {
public:
    FileInput(std::string filename) : filename_(filename) {
        iq_stream_ = std::ifstream(filename, std::ios_base::in | std::ios_base::binary); 
        if (!iq_stream_.is_open())
            throw std::runtime_error(std::string("Cannot open input file ") + filename);
    }

    std::vector<T> Read() override {
        auto raw_size = iq_stream_
                            .seekg(0, std::ios_base::end)
                            .tellg();
        iq_stream_.seekg(0);

        std::vector<T> samples(raw_size / sizeof(T));

        auto read_bytes = iq_stream_.readsome(reinterpret_cast<char*>(samples.data()), raw_size);

        if (read_bytes != raw_size) 
            throw std::runtime_error("Cannot read full file");

        return samples;
    }

private:
    std::string filename_;
    std::ifstream iq_stream_;
};

#endif // FILEINPUT_H
