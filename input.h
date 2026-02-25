#ifndef INPUT_H
#define INPUT_H

#include <QVector>
#include <complex>


class Input 
{
public:
    virtual QVector<std::complex<float>> read() = 0;
};



#endif // INPUT_H
