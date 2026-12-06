#include "print.h"
#include <cstdio>


Print &Print::globalInstance()
{
    static Print global;
    return global;
}


Print::Print() :
    QTextStream(stdout)
{
    setEncoding(QStringConverter::Utf8);
}


void Print::writeRaw(const QByteArray &bytes)
{
    flush();  // the text before it
    std::fwrite(bytes.constData(), 1, bytes.size(), stdout);
    std::fflush(stdout);
}
