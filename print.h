#pragma once
#include <QByteArray>
#include <QTextStream>


// cpi's own output to stdout, in UTF-8 (on Windows cpi sets the console
// to UTF-8). All of cpi's output goes through here, so it comes out in order.
class Print : public QTextStream {
public:
    static Print &globalInstance();

    // Writes bytes as they are (the program's output, echoed input), after
    // the text written before them.
    void writeRaw(const QByteArray &bytes);

private:
    Print();
};


inline Print &print()
{
    return Print::globalInstance();
}
