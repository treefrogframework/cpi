#pragma once
#include <QByteArray>
#include <QString>


class Compiler {
public:
    Compiler();
    ~Compiler();

    int compileAndExecute(const QString &cc, const QStringList &options, const QByteArray &src);
    int compileAndExecute(const QString &src);
    int compileAndExecute(const QByteArray &src);
    int compileFileAndExecute(const QString &path);
    void printLastCompilationError() const;
    void printContextCompilationError() const;
    int exitCode() const { return _exitCode; }  // of the program last run

    static bool isSetDebugOption();
    static bool isSetQtOption();
    static QString cxx();
    static QString cxxflags();
    static QString ldflags();

private:
    bool compile(const QString &cc, const QStringList &options, const QByteArray &code);
    int executeOnPty();
    int executeWithoutPty();

    QByteArray _sourceCode;
    QString _compileError;
    int _exitCode {0};
};
