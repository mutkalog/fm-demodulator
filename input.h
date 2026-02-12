#ifndef INPUT_H
#define INPUT_H

#include <vector>


template <typename T>
class Input {
public:
    virtual std::vector<T> Read() = 0;
};



#endif // INPUT_H
