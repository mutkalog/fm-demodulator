#ifndef FILEINPUT_H
#define FILEINPUT_H

#include "input.h"
#include <iostream>
#include <string>
#include <fstream>


class FileInput : public Input 
{
public:
    FileInput(std::string filename) 
        : m_filename(filename) 
    {
        m_iqStream = std::ifstream(filename, std::ios_base::in | std::ios_base::binary); 
        if (!m_iqStream.is_open())
            throw std::runtime_error(std::string("Cannot open input file ") + filename);
    }

    QVector<std::complex<float>> read() override 
    {
        auto raw_size = m_iqStream
                            .seekg(0, std::ios_base::end)
                            .tellg();
        m_iqStream.seekg(0);

        QVector<std::complex<float>> samples(raw_size / (2 * sizeof(float)));

        auto read_bytes = m_iqStream.readsome(reinterpret_cast<char*>(samples.data()), raw_size);

        if (read_bytes != raw_size) 
            throw std::runtime_error("Cannot read full file");

        return samples;
    }

private:
    std::string m_filename;
    std::ifstream m_iqStream;
};

#endif // FILEINPUT_H
