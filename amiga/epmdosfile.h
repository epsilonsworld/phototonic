// EPM: a read-only file read with AmigaDOS directly, not through clib4.
// On a FAT (CrossDOS) USB stick, clib4's reads and seeks returned wrong data in QEMU, and a
// single large AmigaDOS Read() did too; reading in 64 KB pieces into MEMF_SHARED memory was
// right. This also keeps clib4's file bookkeeping out of the preview threads.
#ifndef EPMDOSFILE_H
#define EPMDOSFILE_H

#include <QIODevice>
#include <QString>
#include <QByteArray>

class EpmDosFile : public QIODevice
{
public:
    explicit EpmDosFile(const QString &unixPath, QObject *parent = nullptr);
    ~EpmDosFile() override;
    bool open(OpenMode mode) override;          // ReadOnly only
    void close() override;
    bool isSequential() const override { return false; }
    qint64 size() const override { return m_size; }
    bool seek(qint64 pos) override;
    QString fileName() const { return m_path; }
    qint64 bytesFetched() const { return m_fetched; }   // for traces

    // The whole file (empty if it can't be read or is bigger than maxSize)
    static QByteArray readAll(const QString &unixPath, qint64 maxSize);
    // The first bytes of a file (for recognising its format)
    static QByteArray readHead(const QString &unixPath, int bytes);
    // Forget the recently read copy of a file (all files if the path is empty); call this
    // after writing to a file, so the next read sees the new contents.
    static void forgetRecent(const QString &unixPath = QString());
    // While one of these is alive, files read whole with readAll() are kept (the last two),
    // and readAll()/readHead() of the same file use that copy. Use it around one preview.
    struct RecentScope { RecentScope(); ~RecentScope(); };

protected:
    qint64 readData(char *data, qint64 maxSize) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    QString m_path;
    long m_fh = 0;          // BPTR
    qint64 m_size = 0;
    qint64 m_dosPos = 0;    // where AmigaDOS is
    qint64 m_fetched = 0;
    // read-ahead: libheif reads its index a few bytes at a time; each of those as its own
    // AmigaDOS Read() was very slow, so reads are served from a 64 KB window of the file
    char *m_cache = nullptr;    // MEMF_SHARED
    qint64 m_cacheStart = 0;
    qint64 m_cacheLen = 0;
    bool fill(qint64 at);
};

// Points reader at file (opened here) when a picture reader can read it from there;
// otherwise at the file name as before
class QImageReader;
void epmAttachReader(QImageReader &reader, EpmDosFile &file, const QString &unixPath);

#endif
