// SPDX-License-Identifier: GPL-3.0-or-later
// Offline regression: fake Edge CLI, real FFmpeg/ffprobe, long Unicode text and a transient failure.
#include "TtsService.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QDebug>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty()
        || QStandardPaths::findExecutable("ffprobe").isEmpty())
        return 77;
    QTemporaryDir temp(QDir::tempPath() + QStringLiteral("/luvarek tts-XXXXXX"));
    if (!temp.isValid()) return 1;
    const QString base = temp.path();
    qputenv("XDG_CACHE_HOME", (base + "/cache").toUtf8());
    qputenv("LUVAREK_TEST_DIR", base.toUtf8());
    QProcess ffmpeg;
    ffmpeg.start("ffmpeg", {"-v", "error", "-y", "-f", "lavfi", "-i",
                            "sine=frequency=500:sample_rate=24000", "-t", "0.25",
                            "-ac", "1", "-b:a", "48k", base + "/sample.mp3"});
    if (!ffmpeg.waitForFinished(10000) || ffmpeg.exitStatus() != QProcess::NormalExit
        || ffmpeg.exitCode() != 0) return 2;
    QFile fake(base + "/edge-tts");
    if (!fake.open(QIODevice::WriteOnly)) return 3;
    fake.write(R"SH(#!/bin/sh
set -eu
while [ "$#" -gt 0 ]; do
  case "$1" in
    --file) input=$2; shift 2;;
    --write-media) output=$2; shift 2;;
    --voice) shift 2;;
    --rate=*) shift;;
    *) exit 5;;
  esac
done
[ "$(wc -c < "$input")" -le 1400 ] || exit 8
# Force a transient failure on the second block. Verify that only this block retries.
if [ "${output##*/}" = part-1.mp3 ] && [ ! -e "$LUVAREK_TEST_DIR/retried" ]; then
  touch "$LUVAREK_TEST_DIR/retried"
  exit 9
fi
cat "$input" >> "$LUVAREK_TEST_DIR/received"
printf '\n' >> "$LUVAREK_TEST_DIR/received"
cp "$LUVAREK_TEST_DIR/sample.mp3" "$output"
)SH");
    fake.close();
    if (!fake.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner)) return 4;
    qputenv("PATH", base.toUtf8() + ':' + qgetenv("PATH"));
    TtsService service;
    TtsSettings settings;
    settings.voice = QStringLiteral("en-US-GuyNeural");
    settings.rate = 0.95;
    const QString phrase = QStringLiteral("A long narration about Qt. Español, 日本語, العربية, 😀. ");
    const QString text = phrase.repeated(140).trimmed();
    QEventLoop loop;
    int failures = -1, ready = 0, blockCount = 0, retried = 0;
    QObject::connect(&service, &TtsService::clipReady, &loop, [&](const QString &, qint64) { ++ready; });
    QObject::connect(&service, &TtsService::chunkProgress, &loop, [&](int, int total, int attempt) {
        blockCount = total;
        if (attempt == 2) ++retried;
    });
    QObject::connect(&service, &TtsService::queueFinished, &loop, [&](int n, const QString &error) {
        failures = n;
        if (n) qWarning() << error;
        loop.quit();
    });
    QTimer::singleShot(30000, &loop, &QEventLoop::quit);
    const QString key = service.enqueue(settings, text);
    if (service.enqueue(settings, text) != key) return 5;
    loop.exec();
    if (service.isBusy()) { service.cancelAll(); return 6; }
    if (failures != 0 || ready != 1 || blockCount < 2 || retried != 1) return 7;
    const qint64 ms = TtsService::cachedDurationMs(settings, text);
    if (ms < blockCount * 200 || ms > blockCount * 500) return 8;
    QFile received(base + "/received");
    if (!received.open(QIODevice::ReadOnly)
        || QString::fromUtf8(received.readAll()).simplified() != text.simplified()) return 9;
    if (!QFileInfo::exists(TtsService::clipPath(settings, text))) return 10;
    if (!QDir(TtsService::cacheDir()).entryList({"edge-*"}, QDir::Dirs | QDir::NoDotAndDotDot).isEmpty()) return 11;
    qInfo() << "Edge block regression passed:" << blockCount << "blocks," << ms << "ms";
    return 0;
}
