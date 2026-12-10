// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "persistence/project_bundle.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <private/qzipreader_p.h>
#include <private/qzipwriter_p.h>

namespace pbt::persistence {
namespace {

constexpr qint64 maxArchiveBytes = 128LL * 1024 * 1024;
constexpr qint64 maxJsonBytes = 256LL * 1024 * 1024;
constexpr qint64 maxBundleBytes = 1024LL * 1024 * 1024;
constexpr auto metadataEntry = "project.json";

// QZipWriter closes its device when it writes the central directory.
class ZipOutput final : public QIODevice {
public:
    explicit ZipOutput(QSaveFile& file) : file_(file) { open(QIODevice::WriteOnly); }
    qint64 pos() const override { return file_.pos(); }
    bool failed() const { return failed_; }

protected:
    qint64 readData(char*, qint64) override { return -1; }
    qint64 writeData(const char* data, qint64 size) override
    {
        const auto written = file_.write(data, size);
        failed_ |= written != size;
        return written;
    }

private:
    QSaveFile& file_;
    bool failed_{};
};

bool validHash(const QString& hash)
{
    static const QRegularExpression pattern(QStringLiteral("\\A[0-9a-f]{64}\\z"));
    return pattern.match(hash).hasMatch();
}

QString archiveEntry(const QString& hash)
{
    return "odb/" + hash + ".zip";
}

QSet<QString> requiredArchives(const domain::Project& project)
{
    QSet<QString> hashes;
    for (const auto& [id, block] : project.blocks)
        if (block.board) hashes.insert(QString::fromStdString(block.board->sourceSha256));
    return hashes;
}

bool fail(QString* error, const QString& message)
{
    if (error) *error = message;
    return false;
}

} // namespace

QString ProjectArchives::path(const QString& sha256) const
{
    if (!directory_.isValid() || !validHash(sha256)) return {};
    const auto file = directory_.filePath(sha256 + ".zip");
    return QFileInfo::exists(file) ? file : QString{};
}

bool ProjectArchives::store(const QString& sha256, const QByteArray& bytes, QString* error)
{
    if (!validHash(sha256) || bytes.isEmpty() || bytes.size() > maxArchiveBytes
        || QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex() != sha256.toLatin1())
        return fail(error, "Archive ODB++ invalide ou empreinte SHA-256 incorrecte.");
    if (!directory_.isValid())
        return fail(error, "Impossible de créer le dossier de travail des archives ODB++.");
    if (!path(sha256).isEmpty()) return true;
    QSaveFile file(directory_.filePath(sha256 + ".zip"));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return fail(error, file.errorString());
    return true;
}

bool ProjectBundle::save(const domain::Project& project, const ProjectArchives& archives,
                         const QString& path, QString* error,
                         const std::function<bool(QSaveFile&)>& commit)
{
    const auto json = JsonProjectStore::encode(project);
    if (json.size() > maxJsonBytes) return fail(error, "Les données du projet sont trop volumineuses.");
    auto hashes = requiredArchives(project).values();
    hashes.sort();
    if (hashes.size() >= 65535)
        return fail(error, "Le projet contient trop d’archives pour un conteneur ZIP.");
    qint64 total = json.size();
    for (const auto& hash : hashes) {
        const QFileInfo archive(archives.path(hash));
        if (!archive.isFile() || archive.size() <= 0 || archive.size() > maxArchiveBytes)
            return fail(error, "Une archive ODB++ requise est indisponible.");
        if (archive.size() > maxBundleBytes - total)
            return fail(error, "Le projet et ses archives dépassent la limite de 1 Gio.");
        total += archive.size();
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return fail(error, file.errorString());
    ZipOutput output(file);
    QZipWriter writer(&output);
    writer.setCompressionPolicy(QZipWriter::AlwaysCompress);
    writer.addFile(metadataEntry, json);
    writer.setCompressionPolicy(QZipWriter::NeverCompress);
    for (const auto& hash : hashes) {
        if (writer.status() != QZipWriter::NoError) break;
        QFile archive(archives.path(hash));
        if (!archive.open(QIODevice::ReadOnly)) return fail(error, archive.errorString());
        const auto bytes = archive.read(maxArchiveBytes + 1);
        if (bytes.size() != archive.size() || bytes.size() > maxArchiveBytes)
            return fail(error, "Lecture incomplète d’une archive ODB++.");
        writer.addFile(archiveEntry(hash), bytes);
    }
    writer.close();
    if (writer.status() != QZipWriter::NoError || output.failed())
        return fail(error, "Impossible d’écrire le conteneur du projet.");
    if (file.pos() > maxBundleBytes + 1024 * 1024)
        return fail(error, "Le fichier projet est trop volumineux.");
    if (!(commit ? commit(file) : file.commit())) return fail(error, file.errorString());
    return true;
}

LoadResult ProjectBundle::load(const QString& path, ProjectArchives& archives)
{
    const QFileInfo container(path);
    if (!container.isFile() || container.size() > maxBundleBytes + 1024 * 1024)
        return {{}, "Fichier projet introuvable ou trop volumineux."};
    QZipReader reader(path);
    const auto files = reader.fileInfoList();
    if (reader.status() != QZipReader::NoError || files.isEmpty())
        return {{}, "Le fichier ne contient pas un projet PowerBudgetTool .pbt valide."};
    QMap<QString, qint64> entries;
    qint64 total = 0;
    for (const auto& entry : files) {
        const auto name = entry.filePath;
        const bool metadata = name == metadataEntry;
        const bool archive = name.startsWith("odb/") && name.endsWith(".zip")
            && validHash(name.mid(4, name.size() - 8));
        if (!entry.isFile || entry.isSymLink || entries.contains(name) || (!metadata && !archive)
            || entry.size <= 0 || entry.size > (metadata ? maxJsonBytes : maxArchiveBytes)
            || entry.size > maxBundleBytes - total)
            return {{}, "Le conteneur du projet contient une entrée invalide."};
        entries.insert(name, entry.size);
        total += entry.size;
    }
    const auto json = reader.fileData(metadataEntry);
    if (json.size() != entries.value(metadataEntry, -1))
        return {{}, "Les données du projet sont absentes ou illisibles."};
    auto result = JsonProjectStore::decode(json);
    if (!result.project) return result;
    const auto hashes = requiredArchives(*result.project);
    if (entries.size() != hashes.size() + 1)
        return {{}, "Le contenu ODB++ du projet est incomplet ou inattendu."};
    for (const auto& hash : hashes) {
        const auto name = archiveEntry(hash);
        if (!validHash(hash) || !entries.contains(name))
            return {{}, "Une archive ODB++ requise est absente du projet."};
        const auto bytes = reader.fileData(name);
        QString error;
        if (bytes.size() != entries.value(name))
            return {{}, "Une archive ODB++ du projet est illisible."};
        if (!archives.store(hash, bytes, &error)) return {{}, error};
    }
    return result;
}

QString ProjectBundle::autosavePath(const QString& path)
{
    return path + ".autosave.pbt";
}

bool ProjectBundle::hasAutosave(const QString& path)
{
    return QFileInfo::exists(autosavePath(path));
}

bool ProjectBundle::discardAutosave(const QString& path)
{
    return !hasAutosave(path) || QFile::remove(autosavePath(path));
}

} // namespace pbt::persistence
