// Windows only parts of the compiler handling
#include "compiler.h"
#include "global.h"
#include "ptyprocess_win.h"
#include <QWinEventNotifier>
#include <QtCore/QtCore>
#include <cstdlib>
#include <windows.h>
using namespace cpi;


// Finds vcvarsall.bat with vswhere.exe, as cpi.bat does: the one of the
// newest Visual Studio in VSVERSIONS.
static QString findVcvarsall()
{
    static const QStringList VSVERSIONS {"18", "2022", "2019", "2017"};

    const QString vswhere = qEnvironmentVariable("ProgramFiles(x86)")
        + "\\Microsoft Visual Studio\\Installer\\vswhere.exe";
    if (!QFileInfo::exists(vswhere)) {
        return QString();
    }

    QProcess proc;
    proc.start(vswhere, {"-utf8", "-find", "**\\vcvarsall.bat"});
    proc.waitForFinished(-1);
    const QStringList paths = QString::fromUtf8(proc.readAllStandardOutput()).split(QRegularExpression("\\R"), SkipEmptyParts);

    for (const auto &ver : VSVERSIONS) {
        for (const auto &path : paths) {
            if (path.contains(ver)) {
                return path.trimmed();
            }
        }
    }
    return QString();
}


// Sets up the environment for MSVC in this process, as running
// vcvarsall.bat does in a command prompt: the compiler run later and the
// programs it builds inherit it. Returns false if vcvarsall.bat is not found
// or fails.
static bool setupMsvcEnvironment()
{
    const QString vcvarsall = findVcvarsall();
    if (vcvarsall.isEmpty()) {
        return false;
    }

#ifdef Q_PROCESSOR_ARM_64
    const QString arch = "arm64";
#else
    const QString arch = "amd64";
#endif

    // Prints the environment after vcvarsall.bat, in UTF-16 (/u)
    QProcess proc;
    proc.setProgram("cmd.exe");
    proc.setWorkingDirectory(qEnvironmentVariable("SystemRoot"));  // cmd.exe can't start in a UNC folder (e.g. WSL)
    proc.setNativeArguments(QString("/d /u /s /c \"\"%1\" %2 >nul 2>&1 && set\"")
        .arg(QDir::toNativeSeparators(vcvarsall), arch));
    proc.start();
    proc.waitForFinished(-1);
    const QByteArray out = proc.readAllStandardOutput();
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0 || out.isEmpty()) {
        return false;
    }

    const QString env(reinterpret_cast<const QChar *>(out.constData()), out.size() / 2);
    for (const auto &line : env.split(QRegularExpression("\\R"), SkipEmptyParts)) {
        int idx = line.indexOf('=');
        if (idx <= 0) {
            continue;  // such as "=C:=C:\\..." (current folder of a drive)
        }
        const auto name = line.left(idx).toStdWString();
        const auto value = line.mid(idx + 1).toStdWString();
        _wputenv_s(name.c_str(), value.c_str());  // also for the Win32 API
    }
    return true;
}


// Called when the compiler is not in PATH. If it is cl.exe (or clang-cl),
// sets up the environment for it once, as cpi.bat does, and looks again.
// Returns its path, or empty if not found.
QString Compiler::setupMsvcCompiler()
{
    static bool tried = false;
    QString name = conf->value("CXX").toString().trimmed();

#ifdef Q_CC_MSVC
    if (name.isEmpty()) {
        name = "cl.exe";
    }
#endif

    if (tried || !isMsvcCompiler(name) || QFileInfo(name).isAbsolute()) {
        return QString();
    }

    tried = true;
    return setupMsvcEnvironment() ? searchPath(name) : QString();
}


// Passes what is typed on the console on to the program on the pseudo
// console while the returned notifier lives.
std::unique_ptr<QObject> Compiler::forwardStdInput(PtyProcess &exe)
{
    auto notifier = std::make_unique<QWinEventNotifier>(GetStdHandle(STD_INPUT_HANDLE));
    auto *n = notifier.get();
    QObject::connect(n, &QWinEventNotifier::activated, [n, &exe]() {
        n->setEnabled(false);
        auto input = readStdInput();
        if (!input.isEmpty()) {
            exe.write(input);
        }
        n->setEnabled(true);
    });
    return notifier;
}
