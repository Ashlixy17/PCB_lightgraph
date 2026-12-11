#include <QSet>
#include <QtTest>

#include "edgesharpener.h"

namespace {
using Mode = EdgeSharpener::OperationMode;
using Thresholds = QMap<quint32, QPair<int, int>>;

QImage patternedImage(int width, int height) {
    QImage image(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const int gray = (x * 37 + y * 51 + (x / 7) * 40) % 256;
            line[x] = qRgb(gray, gray, gray);
        }
    }
    return image;
}

// 逐阈值组构建全图掩码，再合入该组所属的像素。
QImage perGroupMask(
    EdgeSharpener& sharpener, const QImage& image, Mode mode,
    const QVector<quint32>& owners, const Thresholds& thresholds,
    bool prefilter, int kernel = 5, double sigma = 1.1) {
    QImage result(image.size(), QImage::Format_Grayscale8);
    result.fill(0);
    QMap<QPair<int, int>, QSet<quint32>> groups;
    for (auto it = thresholds.constBegin(); it != thresholds.constEnd(); ++it)
        groups[it.value()].insert(it.key());
    for (auto group = groups.constBegin(); group != groups.constEnd(); ++group) {
        const QImage mask = sharpener.buildEdgeMaskForImage(
            image, mode, group.key().first, group.key().second, prefilter, kernel, sigma);
        for (int y = 0; y < image.height(); ++y) {
            const uchar* input = mask.constScanLine(y);
            uchar* output = result.scanLine(y);
            for (int x = 0; x < image.width(); ++x) {
                if (input[x] && group.value().contains(owners.at(y * image.width() + x)))
                    output[x] = input[x];
            }
        }
    }
    return result;
}
}

class EdgeMaskTests : public QObject {
    Q_OBJECT
private slots:
    void regionalMatchesPerGroup_data();
    void regionalMatchesPerGroup();
    void cannyConnectsAcrossRegions();
    void cannyCacheInvalidatesOnImageOrPrefilterChange();
    void regionalHandlesTinyImagesAndInvalidOwnerCount();
    void benchmarkLaplacian_data();
    void benchmarkLaplacian();
};

void EdgeMaskTests::regionalMatchesPerGroup_data() {
    QTest::addColumn<bool>("canny");
    QTest::addColumn<bool>("prefilter");
    QTest::newRow("laplacian") << false << false;
    QTest::newRow("laplacian-prefiltered") << false << true;
    QTest::newRow("canny") << true << false;
    QTest::newRow("canny-prefiltered") << true << true;
}

void EdgeMaskTests::regionalMatchesPerGroup() {
    QFETCH(bool, canny);
    QFETCH(bool, prefilter);
    const QImage image = patternedImage(41, 27);
    QVector<quint32> owners(image.width() * image.height());
    const quint32 ids[] = {0, 7, 19, 33, 0xffffffffu, 51};
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            owners[y * image.width() + x] = ids[(x / 4 + y / 7) % 6];
    }
    // 覆盖反序端点、相同阈值、未知归属和缩放后没有像素的选区。
    const Thresholds thresholds{
        {0, qMakePair(60, 210)}, {7, qMakePair(210, 60)},
        {19, qMakePair(60, 210)}, {33, qMakePair(0, 0)},
        {0xffffffffu, qMakePair(-10, 5110)}, {70, qMakePair(12, 42)}
    };
    const Mode mode = canny ? Mode::StrokeCanny : Mode::EdgeEnhance;
    EdgeSharpener sharpener;
    EdgeSharpener reference;
    const QImage expected = perGroupMask(reference, image, mode, owners, thresholds, prefilter);
    QCOMPARE(sharpener.buildRegionalEdgeMask(image, mode, owners, thresholds, prefilter), expected);
    QCOMPARE(sharpener.buildRegionalEdgeMask(image, mode, owners, thresholds, prefilter), expected);
}

void EdgeMaskTests::cannyConnectsAcrossRegions() {
    QImage image(23, 25, QImage::Format_RGB32);
    image.fill(Qt::black);
    QVector<quint32> owners(image.width() * image.height(), 0);
    for (int y = 0; y < image.height(); ++y) {
        const int gray = qBound(24, 104 - y * 8, 80);
        for (int x = 0; x < image.width(); ++x) {
            if (x >= 11) image.setPixel(x, y, qRgb(gray, gray, gray));
            if (y >= 15) owners[y * image.width() + x] = 1;
        }
    }
    const Thresholds thresholds{{0, qMakePair(200, 200)}, {1, qMakePair(45, 200)}};
    EdgeSharpener sharpener;
    const QImage regional = sharpener.buildRegionalEdgeMask(
        image, Mode::StrokeCanny, owners, thresholds, false);
    const QImage strongOnly = sharpener.buildEdgeMaskForImage(
        image, Mode::StrokeCanny, 200, 200, false);
    const int weakRow = 18;
    QCOMPARE(strongOnly.constScanLine(weakRow)[10], uchar(0));
    QCOMPARE(regional.constScanLine(weakRow)[10], uchar(255));
}

void EdgeMaskTests::cannyCacheInvalidatesOnImageOrPrefilterChange() {
    const QImage image = patternedImage(41, 27);
    EdgeSharpener sharpener;
    const QImage first = sharpener.buildEdgeMaskForImage(image, Mode::StrokeCanny, 50, 190, false);
    const QImage filtered = sharpener.buildEdgeMaskForImage(image, Mode::StrokeCanny, 50, 190, true, 7, 2.1);
    QVERIFY(filtered != first);
    EdgeSharpener reference;
    QCOMPARE(filtered, reference.buildEdgeMaskForImage(image, Mode::StrokeCanny, 50, 190, true, 7, 2.1));

    QImage changed = image;
    changed.fill(Qt::white);
    const QImage changedMask = sharpener.buildEdgeMaskForImage(changed, Mode::StrokeCanny, 50, 190, true, 7, 2.1);
    QImage empty(image.size(), QImage::Format_Grayscale8);
    empty.fill(0);
    QCOMPARE(changedMask, empty);
    QCOMPARE(sharpener.buildEdgeMaskForImage(image, Mode::StrokeCanny, 190, 50, false), first);
}

void EdgeMaskTests::regionalHandlesTinyImagesAndInvalidOwnerCount() {
    EdgeSharpener sharpener;
    const Thresholds thresholds{{0, qMakePair(0, 0)}};
    for (const QSize& size : {QSize(1, 1), QSize(7, 1), QSize(2, 7)}) {
        QImage image(size, QImage::Format_RGB32);
        image.fill(Qt::white);
        QImage empty(size, QImage::Format_Grayscale8);
        empty.fill(0);
        const QVector<quint32> owners(size.width() * size.height(), 0);
        QCOMPARE(sharpener.buildRegionalEdgeMask(image, Mode::StrokeCanny, owners, thresholds), empty);
        QCOMPARE(sharpener.buildRegionalEdgeMask(image, Mode::EdgeEnhance, owners, thresholds), empty);
        QVERIFY(sharpener.buildRegionalEdgeMask(image, Mode::StrokeCanny, {}, thresholds).isNull());
    }
}

void EdgeMaskTests::benchmarkLaplacian_data() {
    QTest::addColumn<bool>("regional");
    QTest::newRow("per-group") << false;
    QTest::newRow("regional") << true;
}

void EdgeMaskTests::benchmarkLaplacian() {
    if (!qEnvironmentVariableIsSet("PCB_LIGHTGRAPH_BENCHMARK"))
        QSKIP("Set PCB_LIGHTGRAPH_BENCHMARK to run the edge mask benchmark.");
    QFETCH(bool, regional);
    const QImage image = patternedImage(640, 320);
    QVector<quint32> owners(image.width() * image.height());
    Thresholds thresholds;
    for (quint32 id = 0; id < 16; ++id)
        thresholds.insert(id, qMakePair(5 + int(id) * 4, 200 + int(id) * 3));
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            owners[y * image.width() + x] = quint32((y / 80) * 4 + x / 160);
    }
    EdgeSharpener sharpener;
    const QImage expected = perGroupMask(sharpener, image, Mode::EdgeEnhance, owners, thresholds, false);
    QImage result;
    QBENCHMARK {
        result = regional
            ? sharpener.buildRegionalEdgeMask(image, Mode::EdgeEnhance, owners, thresholds, false)
            : perGroupMask(sharpener, image, Mode::EdgeEnhance, owners, thresholds, false);
    }
    QCOMPARE(result, expected);
}

QTEST_APPLESS_MAIN(EdgeMaskTests)
#include "tst_edge_masks.moc"
