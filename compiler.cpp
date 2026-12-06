#include "compiler.h"
#include "global.h"
#include "print.h"
#include <QtCore/QtCore>
#include <cstdlib>
#include <iostream>
#ifdef Q_OS_WIN
#include <QWinEventNotifier>
#include <windows.h>
#include "ptyprocess_win.h"
#else
#include "ptyprocess.h"
#endif
using namespace cpi;


const QList<QPair<QString, QStringList>> requiredOptions = {
    {"gcc", {"-xc"}},
    {"g++", {"-xc++"}},
    {"clang++", {"-xc++"}},
    {"clang", {"-xc"}},
#ifdef Q_OS_WIN
    {"cl.exe", {"-nologo", "-EHsc"}},
    {"cl", {"-nologo", "-EHsc"}},
#endif
};


static QString searchPath(const QString &command)
{
    QString path;
    QProcess which;

#if defined(Q_OS_WIN)
    which.start("where.exe", QStringList(command));
#else
    which.start("which", QStringList(command));
#endif
    which.waitForFinished();
    if (which.exitCode() == 0) {
        path = QString::fromLocal8Bit(which.readAll()).split("\n", SkipEmptyParts).value(0).trimmed();
    }
    return path;
};


// Splits options at spaces like a shell command line: a quoted part, such
// as "-IC:/Program Files/include", stays one option (quotes removed).
static QStringList splitOptions(const QString &options)
{
#if QT_VERSION >= 0x050F00
    return QProcess::splitCommand(options);
#else
    return options.split(" ", SkipEmptyParts);
#endif
}


QString Compiler::cxx()
{
    QString compiler = conf->value("CXX").toString().trimmed();

    if (compiler.isEmpty()) {
#if defined(Q_OS_DARWIN)
        compiler = searchPath("clang++");
#elif defined(Q_CC_MSVC)
        compiler = searchPath("cl.exe");
#else
        compiler = searchPath("g++");
        if (compiler.isEmpty()) {
            compiler = searchPath("clang++");
        }
#endif
    } else {
#ifdef Q_OS_WIN
        QFileInfo fi(compiler);
        if (!fi.isAbsolute()) {
            compiler = searchPath(compiler);
        }
#else
        // check path
        compiler = searchPath(compiler);
#endif
    }

    if (compiler.isEmpty()) {
        qCritical() << "Compiler not found." << conf->value("CXX").toString().trimmed();
#ifdef Q_OS_WIN
        qCritical() << "Remember to call vcvarsall.bat to complete environment setup.";
#endif
        throw std::runtime_error("Compiler not found");
    }

    return compiler;
}


QString Compiler::cxxflags()
{
    return conf->value("CXXFLAGS").toString().trimmed();
}


QString Compiler::ldflags()
{
    return conf->value("LDFLAGS").toString().trimmed();
}


Compiler::Compiler()
{
}


Compiler::~Compiler()
{
}


bool Compiler::compile(const QString &cc, const QStringList &options, const QString &code)
{
    _compileError.clear();
    _sourceCode = code.trimmed();
    auto ccOptions = options;

#ifdef Q_CC_MSVC
    QFile objtemp(QDir::tempPath() + QDir::separator() + "cpisource" + QString::number(QCoreApplication::applicationPid()) + ".obj");
    QFile temp(QDir::tempPath() + QDir::separator() + "cpisource" + QString::number(QCoreApplication::applicationPid()) + ".cpp");
    if (temp.open(QIODevice::ReadWrite | QIODevice::Truncate)) {
        temp.write(qPrintable(_sourceCode));
        temp.close();
    }
    ccOptions << "-Fo" + objtemp.fileName();
    ccOptions << temp.fileName();
#endif

    if (isSetDebugOption()) {
        QFile file("dummy.cpp");
        if (file.open(QIODevice::ReadWrite | QIODevice::Truncate)) {
            file.write(qPrintable(_sourceCode));
            file.close();
        }
    }

    // qDebug() << cc << ccOptions;
    // qDebug() << code;
    QProcess compileProc;
    compileProc.start(cc, ccOptions);

#ifdef Q_CC_MSVC
    compileProc.waitForFinished();
    _compileError = QString::fromLocal8Bit(compileProc.readAllStandardOutput());
    objtemp.remove();
    temp.remove();
#else
    compileProc.write(_sourceCode.toLocal8Bit());
    compileProc.waitForBytesWritten();
    compileProc.closeWriteChannel();
    compileProc.waitForFinished();
    _compileError = QString::fromLocal8Bit(compileProc.readAllStandardError());
#endif

    // qDebug() << "#" << _compileError << "#";
    return (compileProc.exitStatus() == QProcess::NormalExit && compileProc.exitCode() == 0);
}


// Whether stdin / stdout is a terminal (a console on Windows), not a pipe,
// a file or NUL.
static bool stdinIsTerminal()
{
#ifdef Q_OS_WIN
    DWORD mode;
    return GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode);
#else
    return isatty(STDIN_FILENO);
#endif
}


static bool stdoutIsTerminal()
{
#ifdef Q_OS_WIN
    DWORD mode;
    return GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode);
#else
    return isatty(STDOUT_FILENO);
#endif
}


int Compiler::compileAndExecute(const QString &cc, const QStringList &options, const QString &src)
{
    QStringList ccOpts;
    QStringList linkOpts;

    for (auto &op : options) {
#ifndef Q_CC_MSVC
        if (op.startsWith("-L", Qt::CaseInsensitive) || op.startsWith("-Wl,")) {
            linkOpts << op;
            continue;
        }
#endif
        if (op != "-c") {
            ccOpts << op;
            continue;
        }
    }

    QStringList ccopt;
    QString fname = QFileInfo(cc).fileName();
    for (const auto &it : requiredOptions) {
        if (fname.startsWith(it.first)) {
            ccOpts << it.second;
            break;
        }
    }

#ifdef Q_CC_MSVC
    ccOpts << "-Fe:" + aoutName();
#else
    ccOpts << "-o";
    ccOpts << aoutName();
    ccOpts << "-";  // standard input
#endif
    ccOpts << linkOpts;

    bool cpl = compile(cc, ccOpts, src);
    if (cpl) {
        // Executes the binary
        if (!stdinIsTerminal() || !stdoutIsTerminal()) {
            _exitCode = executeWithoutPty();
        } else {
            _exitCode = executeOnPty();
        }
    }

    QFile::remove(aoutName());
    return cpl ? 0 : 1;
}


// Runs the program on a pseudo terminal, passing stdin on to it and its
// output to stdout. Returns its exit code.
int Compiler::executeOnPty()
{
    PtyProcess exe;
    int exitCode = -1;
    QObject::connect(&exe, &PtyProcess::finished, [&](int code) { exitCode = code; });
    exe.start(aoutName(), cppsArgs);

#ifdef Q_OS_WIN
    setTerminalMode(false);
    HANDLE stdinHandle = GetStdHandle(STD_INPUT_HANDLE);
    QWinEventNotifier notifier(stdinHandle);
    QObject::connect(&notifier, &QWinEventNotifier::activated, [&]() {
        notifier.setEnabled(false);
        auto input = readStdInput();
        if (!input.isEmpty()) {
            exe.write(input);
        }
        notifier.setEnabled(true);
    });
#else
    setTerminalMode(false);
    QSocketNotifier notifier(STDIN_FILENO, QSocketNotifier::Read);
    bool atLineStart = true;  // last byte passed on was '\n' (or none yet)
    QObject::connect(&notifier, &QSocketNotifier::activated, [&]() {
        notifier.setEnabled(false);
        auto input = readStdInput();
        if (!input.isEmpty()) {
            exe.write(input);
            atLineStart = input.endsWith('\n');
        }
        if (isStdInputAtEnd()) {
            // Pass EOF on to the program: on the PTY that is the EOF
            // character (Ctrl-D). After a line without '\n' the first one
            // only sends that line, so a second one is needed.
            exe.write(atLineStart ? "\x04" : "\x04\x04");
            return;  // stdin stays readable at EOF: keep the notifier off
        }
        notifier.setEnabled(true);
    });
#endif

    while (!exe.waitForFinished(50)) {
        auto exeout = exe.readAll();
        if (!exeout.isEmpty()) {
            // stdout raw data
            std::cout.write(exeout.constData(), exeout.size());
            std::cout.flush();
        }

        if (exe.state() != QProcess::Running) {
            break;
        }

#ifdef Q_OS_WIN
        if (gQuitRequested) {
            exe.kill();
            break;
        }
#endif

        qApp->processEvents();
    }

    // stdout raw data
    QByteArray rest = exe.readAll();
    if (!rest.isEmpty()) {
        std::cout.write(rest.constData(), rest.size());
        std::cout.flush();
    }
    return exitCode;
}


// Runs the program on cpi's own stdin, stdout and stderr, for when they are
// not a terminal (pipes, files). Unlike on a pseudo terminal (PTY, or the
// pseudo console on Windows) the input is not echoed, "\n" stays "\n",
// lines have no length limit, EOF reaches the program and no escape
// sequences are added. Returns its exit code (on Unix 128 + signal number
// if killed).
int Compiler::executeWithoutPty()
{
    // the program writes to the same stdout: write out what cpi has buffered
    print().flush();
    std::cout.flush();
    std::fflush(stdout);

    QProcess exe;
    exe.setProcessChannelMode(QProcess::ForwardedChannels);
    exe.setInputChannelMode(QProcess::ForwardedInputChannel);
    exe.start(aoutName(), cppsArgs);
    if (!exe.waitForStarted(-1)) {
        print() << "Failed to execute " << aoutName() << endl;
        return 127;
    }
    exe.waitForFinished(-1);

#ifndef Q_OS_WIN
    if (exe.exitStatus() == QProcess::CrashExit) {
        return 128 + exe.exitCode();  // Qt gives the signal number here
    }
#endif
    return exe.exitCode();  // on Windows also the exception code of a crash
}


int Compiler::compileAndExecute(const QString &src)
{
    auto opts = splitOptions(cxxflags());
    opts << splitOptions(ldflags());
    return compileAndExecute(cxx(), opts, src);
}


int Compiler::compileFileAndExecute(const QString &path)
{
    QFile srcFile(path);
    if (!srcFile.open(QIODevice::ReadOnly)) {
        print() << "File open error, " << path << endl;
        return 1;
    }

    QTextStream ts(&srcFile);
#if QT_VERSION >= 0x060000
    ts.setEncoding(QStringConverter::System);
#endif
    QString src = ts.readLine().trimmed();  // read first line

    if (src.startsWith("#!")) {  // check shebang
        src = ts.readAll();
    } else {
        src += "\n";
        src += ts.readAll();
    }

    auto opts = splitOptions(cxxflags());
    const QRegularExpression re("//\\s*CompileOptions\\s*:([^\n]*)", QRegularExpression::CaseInsensitiveOption);
    auto match = re.match(src);

    if (match.hasMatch()) {
        // Command substitution
        QString options = match.captured(1);
        QStringList subsList { "`([^`]+)`", "\\$\\(([^\\)]+)\\)" };

        for (const auto &subs : subsList) {
            QRegularExpression recs(subs);
            auto matchcs = recs.match(options);
            while (matchcs.hasMatch()) {
                int pos = matchcs.capturedStart(0);
                int len = matchcs.capturedLength(0);
                options = options.remove(pos, len);

                auto cmd = splitOptions(matchcs.captured(1));  // Matched text
                if (!cmd.isEmpty()) {
                    QProcess shproc;
                    auto cmdpath = searchPath(cmd[0]);
                    if (cmdpath.isEmpty()) {
                        cmdpath = cmd[0];
                    }

                    shproc.start(cmdpath, cmd.mid(1));
                    shproc.waitForFinished();

                    if (shproc.exitCode() == 0) {
                        QByteArray out = shproc.readAllStandardOutput().trimmed();
                        options.insert(pos, QString::fromLocal8Bit(out));
                    }
                }

                // Retry matching
                matchcs = recs.match(options);
            }
        }
        //qDebug() << "CompileOptions: " << options;
        opts << splitOptions(options);  // compile options
    }

    const QRegularExpression reCxx("//\\s*CXX\\s*:([^\n]*)");
    auto cxxMatch = reCxx.match(src);
    QString cxxCmd;  // compile command
    if (cxxMatch.hasMatch()) {
        cxxCmd = cxxMatch.captured(1).trimmed();
    }

    if (cxxCmd.isEmpty()) {
        cxxCmd = cxx();  // cxx command
    }

    return compileAndExecute(cxxCmd, opts, src);
}


bool Compiler::isSetDebugOption()
{
    return cpiArgs.contains("-debug");
}


bool Compiler::isSetQtOption()
{
    return cpiArgs.contains("-qt");
}


void Compiler::printLastCompilationError() const
{
    print() << ">>> Compilation error\n";
    print() << _compileError << flush;
}


void Compiler::printContextCompilationError() const
{
    static auto printMessage = [](const QString &msg) {
        // output after the first colon
        int idx = msg.indexOf(": ");
        if (idx > 0) {
            auto s = msg.mid(idx + 1);
            print() << s << endl;
        } else {
            print() << msg << endl;
        }
    };

    if (_sourceCode.endsWith(';') || _sourceCode.endsWith('}')) {
        // print error
#ifdef Q_CC_MSVC
        printMessage(_compileError);
#else
        auto errs = _compileError.split("\n");
        if (!errs.value(0).contains("int main()")) {
            printMessage(errs.value(0) + errs.value(1));
        } else {
            printMessage(errs.value(1) + errs.value(2));
        }
#endif
    }
}
