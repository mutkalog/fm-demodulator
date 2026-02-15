#ifndef INPUT_H
#define INPUT_H

#include <vector>
#include <complex>


template <typename T>
class Input {
public:
    virtual std::vector<std::complex<T>> Read() = 0;
};



#endif // INPUT_H
