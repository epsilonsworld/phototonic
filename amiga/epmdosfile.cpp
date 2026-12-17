// EPM: read-only file read with AmigaDOS directly (see epmdosfile.h)

#include "epmdosfile.h"
#include "epmpath.h"

#include <QImageReader>
#include <QMutex>
#include <QElapsedTimer>
#include <cstring>

#include <proto/exec.h>
#include <proto/dos.h>

namespace {
const int Piece = 64 * 1024;

// EPM (test 25): making one preview read the same file up to five times (Exif, two checks
// for HEIC, the size, the picture). Each read starts with a look-up of the name, and on a
// FAT drive that searches the whole drawer. While a RecentScope is alive (one preview), the
// last two files read whole are kept here, so the other reads of the same file come from
// memory. Nothing is kept outside a scope, so a file changed later is always read again.
struct Recent { QString path; QByteArray data; qint64 when = 0; };
QMutex gs_recentLock;
Recent gs_recent[2];
int gs_recentNext = 0;
int gs_scopes = 0;
QElapsedTimer gs_clock;
const qint64 KeepMs = 5000;
const qint64 KeepMax = 16 * 1024 * 1024;

bool recentData(const QString &path, QByteArray *out)
{
    QMutexLocker lock(&gs_recentLock);
    if (!gs_scopes || !gs_clock.isValid())
        return false;
    const qint64 now = gs_clock.elapsed();
    for (const Recent &r : gs_recent) {
        if (r.path == path && !r.path.isEmpty() && now - r.when < KeepMs) {
            *out = r.data;
            return true;
        }
    }
    return false;
}

void keepData(const QString &path, const QByteArray &data)
{
    if (data.size() > KeepMax)
        return;
    QMutexLocker lock(&gs_recentLock);
    if (!gs_scopes)
        return;
    if (!gs_clock.isValid())
        gs_clock.start();
    for (Recent &r : gs_recent) {
        if (r.path == path) {
            r.data = data;
            r.when = gs_clock.elapsed();
            return;
        }
    }
    Recent &r = gs_recent[gs_recentNext];
    gs_recentNext = (gs_recentNext + 1) % 2;
    r.path = path;
    r.data = data;
    r.when = gs_clock.elapsed();
}
}

EpmDosFile::RecentScope::RecentScope()
{
    QMutexLocker lock(&gs_recentLock);
    ++gs_scopes;
}

EpmDosFile::RecentScope::~RecentScope()
{
    bool last;
    {
        QMutexLocker lock(&gs_recentLock);
        last = --gs_scopes == 0;
    }
    if (last)
        forgetRecent();
}

void EpmDosFile::forgetRecent(const QString &unixPath)
{
    QMutexLocker lock(&gs_recentLock);
    for (Recent &r : gs_recent) {
        if (unixPath.isEmpty() || r.path == unixPath) {
            r.path.clear();
            r.data.clear();
        }
    }
}

EpmDosFile::EpmDosFile(const QString &unixPath, QObject *parent)
    : QIODevice(parent), m_path(unixPath)
{
    setProperty("epmFileName", unixPath);   // for the datatypes plugin, which needs the name
}

EpmDosFile::~EpmDosFile()
{
    close();
}

bool EpmDosFile::open(OpenMode mode)
{
    if ((mode & WriteOnly) || m_fh)
        return false;
    const QByteArray name = EpmPath::toAmiga(m_path).toLocal8Bit();
    BPTR fh = IDOS->Open(name.constData(), MODE_OLDFILE);
    if (!fh)
        return false;
    int64 sz = IDOS->GetFileSize(fh);
    if (sz < 0) {
        IDOS->Close(fh);
        return false;
    }
    m_cache = static_cast<char *>(IExec->AllocVecTags(Piece, AVT_Type, MEMF_SHARED, TAG_DONE));
    if (!m_cache) {
        IDOS->Close(fh);
        return false;
    }
    m_cacheStart = m_cacheLen = 0;
    m_fh = long(fh);
    m_size = sz;
    m_dosPos = 0;
    m_fetched = 0;
    return QIODevice::open(ReadOnly | Unbuffered);
}

void EpmDosFile::close()
{
    if (m_fh) {
        IDOS->Close(BPTR(m_fh));
        m_fh = 0;
    }
    if (m_cache) {
        IExec->FreeVec(m_cache);
        m_cache = nullptr;
    }
    m_cacheLen = 0;
    if (isOpen())
        QIODevice::close();
}

bool EpmDosFile::seek(qint64 pos)
{
    if (!m_fh || pos < 0 || pos > m_size)
        return false;
    return QIODevice::seek(pos);
}

bool EpmDosFile::fill(qint64 at)
{
    if (at != m_dosPos) {
        if (!IDOS->ChangeFilePosition(BPTR(m_fh), at, OFFSET_BEGINNING))
            return false;
        m_dosPos = at;
    }
    const int32 n = IDOS->Read(BPTR(m_fh), m_cache, int32(qMin<qint64>(Piece, m_size - at)));
    if (n <= 0) {
        m_cacheLen = 0;
        return false;
    }
    m_cacheStart = at;
    m_cacheLen = n;
    m_dosPos += n;
    m_fetched += n;
    return true;
}

qint64 EpmDosFile::readData(char *data, qint64 maxSize)
{
    if (!m_fh)
        return -1;
    qint64 at = pos();
    const qint64 want = qMin(maxSize, m_size - at);
    if (want <= 0)
        return 0;
    // 64 KB pieces through the MEMF_SHARED window (see epmdosfile.h)
    qint64 done = 0;
    while (done < want) {
        if (at < m_cacheStart || at >= m_cacheStart + m_cacheLen) {
            if (!fill(at))
                break;
        }
        const qint64 n = qMin(want - done, m_cacheStart + m_cacheLen - at);
        std::memcpy(data + done, m_cache + (at - m_cacheStart), size_t(n));
        done += n;
        at += n;
    }
    return done > 0 ? done : -1;
}

QByteArray EpmDosFile::readAll(const QString &unixPath, qint64 maxSize)
{
    QByteArray data;
    if (recentData(unixPath, &data))
        return data.size() <= maxSize ? data : QByteArray();
    EpmDosFile f(unixPath);
    if (!f.open(ReadOnly) || f.size() <= 0 || f.size() > maxSize)
        return QByteArray();
    data = QByteArray(int(f.size()), Qt::Uninitialized);
    if (f.read(data.data(), f.size()) != f.size())
        return QByteArray();
    keepData(unixPath, data);
    return data;
}

QByteArray EpmDosFile::readHead(const QString &unixPath, int bytes)
{
    QByteArray data;
    if (recentData(unixPath, &data))
        return data.left(bytes);
    EpmDosFile f(unixPath);
    if (!f.open(ReadOnly))
        return QByteArray();
    return f.read(bytes);
}

void epmAttachReader(QImageReader &reader, EpmDosFile &file, const QString &unixPath)
{
    if (file.open(QIODevice::ReadOnly)) {
        reader.setDevice(&file);
        if (reader.canRead())
            return;
        reader.setDevice(nullptr);
        file.close();
    }
    reader.setFileName(unixPath);
}
