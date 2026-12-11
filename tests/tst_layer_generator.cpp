#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

#include "layergenerator.h"

class LayerGeneratorTests : public QObject {
    Q_OBJECT

private slots:
    void tinyProductionLayers_data();
    void tinyProductionLayers();
    void exportAllLayers_data();
    void exportAllLayers();
};

void LayerGeneratorTests::tinyProductionLayers_data() {
    QTest::addColumn<QSize>("size");
    QTest::addColumn<QByteArray>("expectedIndices");

    QTest::newRow("single-pixel") << QSize(1, 1) << QByteArray("1");
    QTest::newRow("single-column") << QSize(1, 5) << QByteArray("10111");
    QTest::newRow("single-row") << QSize(5, 1) << QByteArray("10111");
    QTest::newRow("overlapping-anchors") << QSize(2, 2) << QByteArray("1001");
}

void LayerGeneratorTests::tinyProductionLayers() {
    QFETCH(QSize, size);
    QFETCH(QByteArray, expectedIndices);

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    QTest::failOnWarning();
#endif
    QTemporaryDir output;
    QVERIFY(output.isValid());
    QImage layer(size, QImage::Format_Mono);
    layer.setColorTable({qRgb(0, 0, 0), qRgb(255, 255, 255)});
    layer.fill(1);

    LayerGenerator generator;
    QVERIFY(generator.exportLayersToFiles({{QStringLiteral("Top_Copper"), layer}},
                                          output.path(), QStringLiteral("ENIG"), {}));
    const QImage exported(output.filePath(QStringLiteral("Top_Copper_ENIG_Inverted.png")));
    QCOMPARE(exported.size(), size);
    QCOMPARE(exported.depth(), 1);
    for (int y = 0; y < size.height(); ++y) {
        for (int x = 0; x < size.width(); ++x) {
            QCOMPARE(exported.pixelIndex(x, y), expectedIndices.at(y * size.width() + x) - '0');
        }
    }
}

void LayerGeneratorTests::exportAllLayers_data() {
    QTest::addColumn<QString>("finish");
    QTest::newRow("ENIG") << QStringLiteral("ENIG");
    QTest::newRow("HASL") << QStringLiteral("HASL");
    QTest::newRow("OSP") << QStringLiteral("OSP");
}

void LayerGeneratorTests::exportAllLayers() {
    QFETCH(QString, finish);

    QTemporaryDir output;
    QVERIFY(output.isValid());
    const QSize size(240, 20);
    const QStringList keys{QStringLiteral("Top_Copper"), QStringLiteral("Top_Mask"),
                           QStringLiteral("Top_Silk"), QStringLiteral("Bottom_Mask")};
    QVector<QImage> sources;
    for (int index = 0; index < keys.size(); ++index) {
        QImage source(size, QImage::Format_RGB32);
        source.fill(Qt::white);
        source.setPixel(3 + index, 3, qRgb(0, 0, 0));
        sources.append(source);
    }

    LayerGenerator generator;
    QMap<QString, QImage> layers;
    generator.generateLayers(sources[0], sources[1], sources[2], sources[3], layers);
    const LEDStrip led{QPoint(20, 10), QPoint(80, 10), 5, QColor(255, 0, 255, 191)};
    QVERIFY(generator.exportLayersToFiles(layers, output.path(), finish, {led}));

    const QString ledName = QStringLiteral("LED_Placement_Reference.png");
    QStringList expectedFiles{ledName};
    for (int index = 0; index < keys.size(); ++index) {
        const QString name = keys[index] + QLatin1Char('_') + finish + QStringLiteral("_Inverted.png");
        expectedFiles.append(name);
        const QImage exported(output.filePath(name));
        QCOMPARE(exported.size(), size);
        QCOMPARE(exported.depth(), 1);
        for (int y = 0; y < size.height(); ++y) {
            for (int x = 0; x < size.width(); ++x) {
                const int fromBottomRightX = size.width() - 1 - x;
                const int fromBottomRightY = size.height() - 1 - y;
                if (x + y == 0 || fromBottomRightX + fromBottomRightY == 0) {
                    QCOMPARE(exported.pixelIndex(x, y), 1);
                } else if (x + y == 1 || fromBottomRightX + fromBottomRightY == 1) {
                    QCOMPARE(exported.pixelIndex(x, y), 0);
                } else {
                    const bool white = x == 3 + index && y == 3;
                    QCOMPARE(exported.pixel(x, y), white ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
                }
            }
        }
    }
    expectedFiles.sort();
    QStringList files = QDir(output.path()).entryList(QDir::Files);
    files.sort();
    QCOMPARE(files, expectedFiles);

    const QImage ledReference(output.filePath(ledName));
    QCOMPARE(ledReference.size(), size);
    QVERIFY(ledReference.hasAlphaChannel());
    QCOMPARE(qAlpha(ledReference.pixel(0, 0)), 0);
    QCOMPARE(ledReference.pixelColor(50, 10), led.color);
}

QTEST_GUILESS_MAIN(LayerGeneratorTests)
#include "tst_layer_generator.moc"
