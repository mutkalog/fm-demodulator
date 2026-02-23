#ifndef INPUT_H
#define INPUT_H

#include <kfr/base/univector.hpp>

template <typename T>
class Input {
public:
    virtual kfr::univector<kfr::complex<T>> Read() = 0;
};



#endif // INPUT_H
