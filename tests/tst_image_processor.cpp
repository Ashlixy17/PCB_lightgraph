#include <QtTest>
#include <array>
#include <limits>

#include "imageprocessor.h"

namespace {
constexpr quint32 regionId = 7;
enum Layer { Copper, Mask, Silk, Bottom, Composite, LayerCount };
using Images = std::array<QImage, LayerCount>;

QImage sampleImage() {
    QImage source(4, 2, QImage::Format_RGB32);
    source.fill(qRgb(160, 160, 160));
    return source;
}

Regions::RenderContext sampleRegions(quint32 id = regionId) {
    Regions::RenderContext context;
    context.owners = {id, id, id, 0, 0, id, id, id};
    context.parameters.insert(0, Regions::Parameters());
    Regions::Parameters local = context.parameters.value(0);
    local[Regions::Trans] = 210;
    context.parameters.insert(id, local);
    context.revision = 1;
    return context;
}

Images classify(ImageProcessor& processor, const QImage& source, const Regions::RenderContext& regions) {
    const Regions::Parameters globals = regions.parameters.value(0);
    Images images;
    processor.processImage(source, globals[Regions::Gold], globals[Regions::Silk],
        globals[Regions::Trans], globals[Regions::Copper], 150,
        QStringLiteral("\u84dd\u8272"), QStringLiteral("OSP"), false, false, true,
        globals[Regions::BareMin], globals[Regions::BareMax], globals[Regions::BareSimilarity],
        images[Copper], images[Mask], images[Silk], images[Bottom], images[Composite], {}, false, &regions);
    return images;
}
}

class ImageProcessorTests : public QObject {
    Q_OBJECT

private slots:
    void reusesBaseLayersWhenOnlyEdgesChange();
    void recomputesOnLocalClassificationChange();
    void recomputesOnGeometryRevisionChange();
    void usesMaximumRegionIdAtStartOfRow();
};

void ImageProcessorTests::reusesBaseLayersWhenOnlyEdgesChange() {
    const QImage source = sampleImage();
    Regions::RenderContext regions = sampleRegions();
    ImageProcessor processor;
    const Images before = classify(processor, source, regions);
    regions.parameters[0][Regions::EdgeMin] = 85;
    regions.parameters[regionId][Regions::EdgeMax] = 140;
    const Images after = classify(processor, source, regions);

    for (int layer = 0; layer < LayerCount; ++layer) {
        QVERIFY(!before[layer].isNull());
        QCOMPARE(after[layer].cacheKey(), before[layer].cacheKey());
        QCOMPARE(after[layer], before[layer]);
    }
}

void ImageProcessorTests::recomputesOnLocalClassificationChange() {
    const QImage source = sampleImage();
    Regions::RenderContext regions = sampleRegions();
    ImageProcessor processor;
    const Images before = classify(processor, source, regions);
    regions.parameters[regionId][Regions::Trans] = 100;
    const Images after = classify(processor, source, regions);

    QCOMPARE(before[Bottom].pixel(0, 0), qRgb(0, 0, 0));
    QCOMPARE(after[Bottom].pixel(0, 0), qRgb(255, 255, 255));
    QVERIFY(after[Bottom].cacheKey() != before[Bottom].cacheKey());
    ImageProcessor cold;
    const Images expected = classify(cold, source, regions);
    for (int layer = 0; layer < LayerCount; ++layer)
        QCOMPARE(after[layer], expected[layer]);
}

void ImageProcessorTests::recomputesOnGeometryRevisionChange() {
    const QImage source = sampleImage();
    Regions::RenderContext regions = sampleRegions();
    ImageProcessor processor;
    const Images before = classify(processor, source, regions);
    regions.owners[0] = 0;
    regions.owners[3] = regionId;
    ++regions.revision;
    const Images after = classify(processor, source, regions);

    QCOMPARE(before[Bottom].pixel(0, 0), qRgb(0, 0, 0));
    QCOMPARE(before[Bottom].pixel(3, 0), qRgb(255, 255, 255));
    QCOMPARE(after[Bottom].pixel(0, 0), qRgb(255, 255, 255));
    QCOMPARE(after[Bottom].pixel(3, 0), qRgb(0, 0, 0));
    QVERIFY(after[Bottom].cacheKey() != before[Bottom].cacheKey());
    ImageProcessor cold;
    const Images expected = classify(cold, source, regions);
    for (int layer = 0; layer < LayerCount; ++layer)
        QCOMPARE(after[layer], expected[layer]);
}

void ImageProcessorTests::usesMaximumRegionIdAtStartOfRow() {
    const QImage source = sampleImage();
    const auto maximumId = std::numeric_limits<quint32>::max();
    const Regions::RenderContext regions = sampleRegions(maximumId);
    ImageProcessor processor;
    const Images layers = classify(processor, source, regions);

    for (int y = 0; y < source.height(); ++y) {
        for (int x = 0; x < source.width(); ++x) {
            const bool local = regions.owners.at(y * source.width() + x) == maximumId;
            const QRgb expected = local ? qRgb(0, 0, 0) : qRgb(255, 255, 255);
            QCOMPARE(layers[Bottom].pixel(x, y), expected);
        }
    }
}

QTEST_APPLESS_MAIN(ImageProcessorTests)
#include "tst_image_processor.moc"
