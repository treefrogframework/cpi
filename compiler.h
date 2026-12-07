#pragma once
#include <QByteArray>
#include <QObject>
#include <QString>
#include <memory>

class PtyProcess;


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
    static bool isMsvcCompiler(const QString &cc);

    static QString searchPath(const QString &command);

private:
#ifdef Q_OS_WIN
    static QString setupMsvcCompiler();
#endif
    static std::unique_ptr<QObject> forwardStdInput(PtyProcess &exe);
    bool compile(const QString &cc, const QStringList &options, const QByteArray &code);
    int executeOnPty();
    int executeWithoutPty();

    QByteArray _sourceCode;
    QString _compileError;
    int _exitCode {0};
};
