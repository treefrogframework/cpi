#include "compiler.h"
#include "global.h"
#include "print.h"
#include <QtCore/QtCore>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#ifdef Q_OS_WIN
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


QString Compiler::searchPath(const QString &command)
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


// Whether cc is MSVC's compiler or a compatible one (cl.exe, clang-cl.exe).
bool Compiler::isMsvcCompiler(const QString &cc)
{
    const QString name = QFileInfo(cc).completeBaseName().toLower();
    return name == "cl" || name == "clang-cl";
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

#ifdef Q_OS_WIN
    if (compiler.isEmpty()) {
        compiler = setupMsvcCompiler();  // cl.exe not in PATH
    }
#endif

    if (compiler.isEmpty()) {
        qCritical() << "Compiler not found." << conf->value("CXX").toString().trimmed();
#ifdef Q_OS_WIN
        qCritical() << "Install Visual Studio with the C++ tools, or run vcvarsall.bat to set up the environment.";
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


// The source code is passed to the compiler as bytes, as is: no conversion
// between character encodings, which could break characters that the
// local 8-bit code page (on Windows the ANSI code page) does not have.
bool Compiler::compile(const QString &cc, const QStringList &options, const QByteArray &code)
{
    _compileError.clear();
    _sourceCode = code.trimmed();
    auto ccOptions = options;

#ifdef Q_CC_MSVC
    QFile objtemp(QDir::tempPath() + QDir::separator() + "cpisource" + QString::number(QCoreApplication::applicationPid()) + ".obj");
    QFile temp(QDir::tempPath() + QDir::separator() + "cpisource" + QString::number(QCoreApplication::applicationPid()) + ".cpp");
    if (temp.open(QIODevice::ReadWrite | QIODevice::Truncate)) {
        temp.write(_sourceCode);
        temp.close();
    }
    ccOptions << "-Fo" + objtemp.fileName();
    ccOptions << temp.fileName();
#endif

    if (isSetDebugOption()) {
        QFile file("dummy.cpp");
        if (file.open(QIODevice::ReadWrite | QIODevice::Truncate)) {
            file.write(_sourceCode);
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
    compileProc.write(_sourceCode);
    compileProc.waitForBytesWritten();
    compileProc.closeWriteChannel();
    compileProc.waitForFinished();
    _compileError = QString::fromLocal8Bit(compileProc.readAllStandardError());
#endif

    // qDebug() << "#" << _compileError << "#";
    return (compileProc.exitStatus() == QProcess::NormalExit && compileProc.exitCode() == 0);
}


int Compiler::compileAndExecute(const QString &cc, const QStringList &options, const QByteArray &src)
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


#ifndef Q_OS_WIN
// Passes what is typed on stdin on to the program on the pseudo terminal
// while the returned notifier lives. (Windows: compiler_win.cpp)
std::unique_ptr<QObject> Compiler::forwardStdInput(PtyProcess &exe)
{
    auto notifier = std::make_unique<QSocketNotifier>(STDIN_FILENO, QSocketNotifier::Read);
    auto *n = notifier.get();
    bool atLineStart = true;  // last byte passed on was '\n' (or none yet)
    QObject::connect(n, &QSocketNotifier::activated, [n, &exe, atLineStart]() mutable {
        n->setEnabled(false);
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
        n->setEnabled(true);
    });
    return notifier;
}
#endif


// Runs the program on a pseudo terminal, passing stdin on to it and its
// output to stdout. Returns its exit code.
int Compiler::executeOnPty()
{
    PtyProcess exe;
    int exitCode = -1;
    QObject::connect(&exe, &PtyProcess::finished, [&](int code) { exitCode = code; });
    exe.start(aoutName(), cppsArgs);

    setTerminalMode(false);
    auto notifier = forwardStdInput(exe);

    while (!exe.waitForFinished(50)) {
        auto exeout = exe.readAll();
        if (!exeout.isEmpty()) {
            print().writeRaw(exeout);  // stdout raw data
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
        print().writeRaw(rest);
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
    print().writeRaw(QByteArray());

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


// Decodes bytes as UTF-8, or in the local 8-bit encoding if they are not
// valid UTF-8 (e.g. a Shift_JIS file on Japanese Windows).
static QString decodeText(const QByteArray &bytes)
{
    QStringDecoder utf8(QStringDecoder::Utf8);
    QString text = utf8.decode(bytes);

    if (!utf8.hasError()) {
        return text;
    }

    return QString::fromLocal8Bit(bytes);
}


// Compiles code entered in interactive mode, which is read as UTF-8, and
// runs it. The code is passed on in UTF-8.
int Compiler::compileAndExecute(const QString &src)
{
    const QString cc = cxx();
    auto opts = QProcess::splitCommand(cxxflags());
    opts << QProcess::splitCommand(ldflags());

    if (isMsvcCompiler(cc)) {
        // MSVC reads a source file without BOM in the ANSI code page: tell it
        // the code is UTF-8, unless the settings already give the encoding.
        static const QRegularExpression charsetOpt("^[/-](utf-8|source-charset:|execution-charset:)",
            QRegularExpression::CaseInsensitiveOption);
        bool hasCharset = std::any_of(opts.cbegin(), opts.cend(), [](const QString &op) {
            return charsetOpt.match(op).hasMatch();
        });
        if (!hasCharset) {
            opts << "/utf-8";
        }
    }
    return compileAndExecute(cc, opts, src.toUtf8());
}


// Compiles source code given as bytes (from a file or a pipe) and runs it.
// The bytes reach the compiler as they are, in whatever encoding they are.
int Compiler::compileAndExecute(const QByteArray &src)
{
    auto opts = QProcess::splitCommand(cxxflags());
    opts << QProcess::splitCommand(ldflags());
    return compileAndExecute(cxx(), opts, src);
}


// Replaces each `command` and $(command) in options with the output of the
// command (nothing if it fails).
static QString substituteCommands(QString options)
{
    const QStringList subsList { "`([^`]+)`", "\\$\\(([^\\)]+)\\)" };

    for (const auto &subs : subsList) {
        QRegularExpression recs(subs);
        auto matchcs = recs.match(options);
        while (matchcs.hasMatch()) {
            int pos = matchcs.capturedStart(0);
            int len = matchcs.capturedLength(0);
            options = options.remove(pos, len);

            auto cmd = QProcess::splitCommand(matchcs.captured(1));  // Matched text
            if (!cmd.isEmpty()) {
                QProcess shproc;
                auto cmdpath = Compiler::searchPath(cmd[0]);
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
    return options;
}


// Whether the compiler cc is one of names, a comma-separated list such as
// "g++, clang++" or "cl". The file name of cc is compared, without ".exe"
// and a version: "-" followed by a number ("g++-15" is g++, "clang++-21.1"
// is clang++, but "clang-cl" is not clang).
static bool isCompilerNamed(const QString &cc, const QString &names)
{
    static const QRegularExpression exeRe("\\.exe$");
    static const QRegularExpression versionRe("-\\d[\\d.]*$");

    const QString ccName = QFileInfo(cc).fileName().toLower().remove(exeRe).remove(versionRe);

    for (QString name : names.split(',', SkipEmptyParts)) {
        name = name.trimmed().toLower().remove(exeRe);
        if (!name.isEmpty() && ccName == name) {
            return true;
        }
    }
    return false;
}


int Compiler::compileFileAndExecute(const QString &path)
{
    QFile srcFile(path);
    if (!srcFile.open(QIODevice::ReadOnly)) {
        print() << "File open error, " << path << endl;
        return 1;
    }

    // Kept as bytes: see compile()
    QByteArray bytes = srcFile.readAll();
    if (bytes.startsWith("#!")) {  // check shebang
        int eol = bytes.indexOf('\n');
        bytes = (eol < 0) ? QByteArray() : bytes.mid(eol + 1);
    }

    // Text only to find the options in the comments below
    const QString src = decodeText(bytes);

    const QRegularExpression reCxx("//\\s*CXX\\s*:([^\n]*)");
    auto cxxMatch = reCxx.match(src);
    QString cxxCmd;  // compile command
    if (cxxMatch.hasMatch()) {
        cxxCmd = cxxMatch.captured(1).trimmed();
    }

    if (cxxCmd.isEmpty()) {
        cxxCmd = cxx();  // cxx command
    }

    // "// CompileOptions: ..." lines, all in order. One with compiler names,
    // "// CompileOptions[g++, clang++]: ...", is used only with those
    // compilers.
    auto opts = QProcess::splitCommand(cxxflags());
    const QRegularExpression re("//\\s*CompileOptions\\s*(?:\\[([^\\]\n]*)\\])?\\s*:([^\n]*)",
        QRegularExpression::CaseInsensitiveOption);

    for (auto it = re.globalMatch(src); it.hasNext();) {
        const auto match = it.next();
        const QString names = match.captured(1);
        if (match.capturedStart(1) >= 0 && !isCompilerNamed(cxxCmd, names)) {
            continue;  // for another compiler
        }
        opts << QProcess::splitCommand(substituteCommands(match.captured(2)));
    }

    return compileAndExecute(cxxCmd, opts, bytes);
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
