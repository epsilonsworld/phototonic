// EPM: starting other Amiga programs and setting the Workbench backdrop (see epmsystem.h)

#include "epmsystem.h"

#include <QByteArray>
#include <QFile>
#include <QList>

#include <proto/dos.h>

bool EpmSystem::runAsync(const QString &commandLine)
{
    BPTR in = IDOS->Open("NIL:", MODE_OLDFILE);
    BPTR out = IDOS->Open("NIL:", MODE_NEWFILE);
    if (!in || !out) {
        if (in) IDOS->Close(in);
        if (out) IDOS->Close(out);
        return false;
    }
    // With SYS_Asynch the new process closes in/out itself
    const LONG r = IDOS->SystemTags(commandLine.toLatin1().constData(),
                                    SYS_Input, in, SYS_Output, out,
                                    SYS_Asynch, TRUE, SYS_UserShell, TRUE,
                                    NP_StackSize, 100000,
                                    TAG_END);
    if (r == -1) {
        IDOS->Close(in);
        IDOS->Close(out);
        return false;
    }
    return true;
}

namespace {

inline quint32 be32(const char *p) { return quint32(uchar(p[0])) << 24 | quint32(uchar(p[1])) << 16 | quint32(uchar(p[2])) << 8 | uchar(p[3]); }
inline quint16 be16(const char *p) { return quint16(uchar(p[0]) << 8 | uchar(p[1])); }
void put32(QByteArray &a, quint32 v) { a.append(char(v >> 24)); a.append(char(v >> 16)); a.append(char(v >> 8)); a.append(char(v)); }
void put16(QByteArray &a, quint16 v) { a.append(char(v >> 8)); a.append(char(v)); }

const int kPtrnHeader = 24;   // struct WBPatternPrefs (prefs/wbpattern.h, packed to 2)
const quint16 kWhichRoot = 0; // WBP_ROOT
const quint16 kFlagPattern = 0x0001, kFlagKeepAspect = 0x0002, kPlacementScaleGood = 0x3000,
              kDitherBest = 0x0300;

struct Chunk { QByteArray id; QByteArray data; };

QList<Chunk> readPrefs(const QString &file, QByteArray *formType)
{
    QList<Chunk> chunks;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return chunks;
    const QByteArray all = f.readAll();
    if (all.size() < 12 || all.left(4) != "FORM")
        return chunks;
    *formType = all.mid(8, 4);
    int pos = 12;
    while (pos + 8 <= all.size()) {
        Chunk c;
        c.id = all.mid(pos, 4);
        const int len = int(be32(all.constData() + pos + 4));
        if (len < 0 || pos + 8 + len > all.size())
            break;
        c.data = all.mid(pos + 8, len);
        chunks << c;
        pos += 8 + len + (len & 1);
    }
    return chunks;
}

QByteArray writePrefs(const QList<Chunk> &chunks)
{
    QByteArray body("PREF");
    for (const Chunk &c : chunks) {
        body += c.id;
        put32(body, quint32(c.data.size()));
        body += c.data;
        if (c.data.size() & 1)
            body.append('\0');
    }
    QByteArray out("FORM");
    put32(out, quint32(body.size()));
    return out + body;
}

} // namespace

bool EpmSystem::setBackdrop(const QString &amigaPath, bool save, QString *why)
{
    QByteArray type;
    QList<Chunk> chunks = readPrefs(QStringLiteral("/ENV/Sys/WBPattern.prefs"), &type);
    if (chunks.isEmpty() || type != "PREF") {
        chunks.clear();
        Chunk prhd{ "PRHD", QByteArray(6, '\0') };
        chunks << prhd;
    }

    const QByteArray name = amigaPath.toLatin1() + '\0';
    int rootIndex = -1;
    for (int i = 0; i < chunks.size(); i++)
        if (chunks[i].id == "PTRN" && chunks[i].data.size() >= kPtrnHeader
            && be16(chunks[i].data.constData() + 16) == kWhichRoot)
            rootIndex = i;

    QByteArray ptrn;
    if (rootIndex >= 0) {
        // keep reserved fields, background colour and the user's flags; just a picture now
        ptrn = chunks[rootIndex].data.left(20);
        quint16 flags = be16(chunks[rootIndex].data.constData() + 18) & ~kFlagPattern;
        ptrn.truncate(18);
        put16(ptrn, flags);
        ptrn.append(char(0));                                       // revision
        ptrn.append(chunks[rootIndex].data.at(21));                 // depth (unused for pictures)
    } else {
        ptrn = QByteArray(16, '\0');
        put16(ptrn, kWhichRoot);
        put16(ptrn, kFlagKeepAspect | kPlacementScaleGood | kDitherBest);
        ptrn.append(char(0));
        ptrn.append(char(0));
    }
    put16(ptrn, quint16(name.size()));
    ptrn += name;
    if (rootIndex >= 0)
        chunks[rootIndex].data = ptrn;
    else
        chunks << Chunk{ "PTRN", ptrn };

    const QString tmp = QStringLiteral("/T/EPM-WBPattern.prefs");
    QFile f(tmp);
    if (!f.open(QIODevice::WriteOnly) || f.write(writePrefs(chunks)) <= 0) {
        if (why) *why = QStringLiteral("could not write T:EPM-WBPattern.prefs");
        return false;
    }
    f.close();

    // The WBPattern prefs editor applies the file and tells Workbench (FROM ... USE / SAVE)
    const QString cmd = QStringLiteral("SYS:Prefs/WBPattern FROM T:EPM-WBPattern.prefs %1")
                            .arg(save ? QStringLiteral("SAVE") : QStringLiteral("USE"));
    const LONG r = IDOS->SystemTags(cmd.toLatin1().constData(), SYS_UserShell, TRUE, TAG_END);
    if (r != 0) {
        if (why) *why = QStringLiteral("SYS:Prefs/WBPattern returned %1").arg(r);
        return false;
    }
    return true;
}

QStringList EpmSystem::runCapture(const QString &commandLine)
{
    QStringList lines;
    const char *tmp = "T:EPM-command-output.txt";
    BPTR out = IDOS->Open(tmp, MODE_NEWFILE);
    if (!out)
        return lines;
    IDOS->SystemTags(commandLine.toLatin1().constData(), SYS_Output, out, SYS_UserShell, TRUE,
                     NP_StackSize, 100000, TAG_END);
    IDOS->Close(out);
    QFile f(QStringLiteral("/T/EPM-command-output.txt"));
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        for (const QByteArray &l : f.readAll().split('\n')) {
            const QString s = QString::fromLatin1(l).trimmed();
            if (!s.isEmpty())
                lines << s;
        }
        f.close();
    }
    IDOS->Delete(tmp);
    return lines;
}

// ---- EPM_TRACE
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <QElapsedTimer>

static FILE *epmTraceFile()
{
    static FILE *f = nullptr;
    static bool done = false;
    if (!done) {
        done = true;
        const char *v = getenv("EPM_TRACE");
        if (v && *v) {
            if (strchr(v, ':')) {
                f = fopen(v, "a");
                if (!f) f = stderr;
            } else {
                f = stderr;
            }
        }
    }
    return f;
}

bool EpmSystem::traceOn() { return epmTraceFile() != nullptr; }

void EpmSystem::trace(const char *fmt, ...)
{
    FILE *f = epmTraceFile();
    if (!f) return;
    static QElapsedTimer t;
    if (!t.isValid()) t.start();
    fprintf(f, "EPM %7lld ", (long long)t.elapsed());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fflush(f);
}
