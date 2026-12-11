#include <QtTest>
#include <QJsonArray>
#include <QJsonDocument>
#include <limits>

#include "regionmodel.h"

using namespace Regions;

namespace {
constexpr int width = 4;
constexpr int height = 2;
constexpr int maskCount = 1 << (width * height);

QVector<Span> spansFromMask(int mask, bool splitAdjacent = false) {
    QVector<Span> spans;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!(mask & (1 << (y * width + x)))) continue;
            if (!splitAdjacent && !spans.isEmpty() && spans.last().y == y && spans.last().end == x)
                ++spans.last().end;
            else
                spans.append(Span(y, x, x + 1));
        }
    }
    return spans;
}

int maskFromSpans(const QVector<Span>& spans) {
    int mask = 0;
    Span previous(-1, 0, 0);
    for (const Span& span : spans) {
        if (span.y < 0 || span.y >= height || span.begin < 0 || span.end > width || span.begin >= span.end)
            return -1;
        if (span.y < previous.y || (span.y == previous.y && span.begin < previous.end))
            return -1;
        for (int x = span.begin; x < span.end; ++x)
            mask |= 1 << (span.y * width + x);
        previous = span;
    }
    return mask;
}

Model sampleModel() {
    Model model;
    model.size = QSize(width, height);
    Region first;
    first.id = 7;
    first.name = QStringLiteral("First");
    first.spans = {Span(0, 0, 1), Span(0, 1, 2), Span(1, 1, 2)};
    first.offsets[Gold] = -359;
    Region last;
    last.id = std::numeric_limits<quint32>::max();
    last.name = QStringLiteral("Second");
    last.spans = {Span(0, 2, 3), Span(1, 3, 4)};
    last.offsets[BareMax] = 100;
    model.items = {first, last};
    model.selected = first.id;
    return model;
}
}

class RegionModelTests : public QObject {
    Q_OBJECT

private slots:
    void spanOperationsMatchPixelSets();
    void effectiveParametersStayInRange();
    void previewOwnershipSamplesPixelCenters();
    void regionJsonRoundTrip();
    void rejectsInvalidRegionJson_data();
    void rejectsInvalidRegionJson();
    void undoRedoRestoresIndependentSnapshots();
    void undoHistoryRemembersLatestFiftyChanges();
};

void RegionModelTests::spanOperationsMatchPixelSets() {
    QVector<QVector<Span>> canonicalSpans, splitSpans;
    for (int mask = 0; mask < maskCount; ++mask) {
        canonicalSpans.append(spansFromMask(mask));
        splitSpans.append(spansFromMask(mask, true));
    }

    for (int left = 0; left < maskCount; ++left) {
        for (int right = 0; right < maskCount; ++right) {
            // Older area data may contain touching spans. Union coalesces them and difference may retain them.
            const QVector<Span> joined = unite(canonicalSpans.at(left), splitSpans.at(right));
            QCOMPARE(maskFromSpans(joined), left | right);
            QVERIFY(joined == canonicalSpans.at(left | right));

            const QVector<Span> difference = subtract(canonicalSpans.at(left), splitSpans.at(right));
            QCOMPARE(maskFromSpans(difference), left & ~right);
            QCOMPARE(maskFromSpans(subtract(splitSpans.at(left), canonicalSpans.at(right))), left & ~right);
        }
    }
}

void RegionModelTests::effectiveParametersStayInRange() {
    const int limits[ParameterCount] = {359, 255, 255, 255, 100, 100, 100, 255, 255};
    Parameters globals;
    Region region;
    for (int parameter = 0; parameter < ParameterCount; ++parameter) {
        const int limit = limits[parameter];
        QCOMPARE(maximum(parameter), limit);
        globals[parameter] = limit / 2;
        region.offsets[parameter] = -limit;
        QCOMPARE(effective(globals, region)[parameter], 0);
        region.offsets[parameter] = limit;
        QCOMPARE(effective(globals, region)[parameter], limit);
        region.offsets[parameter] = 1;
        QCOMPARE(effective(globals, region)[parameter], globals[parameter] + 1);
    }
}

void RegionModelTests::previewOwnershipSamplesPixelCenters() {
    Model model = sampleModel();
    const quint32 first = model.items.first().id;
    const quint32 last = model.items.last().id;
    const QVector<quint32> original = {first, first, last, 0, 0, first, 0, last};
    QCOMPARE(model.owners(model.size), original);

    for (int h = 1; h <= height; ++h) {
        for (int w = 1; w <= width; ++w) {
            QVector<quint32> expected;
            for (int y = 0; y < h; ++y) {
                const int sourceRow = (2 * y + 1) * height / (2 * h);
                for (int x = 0; x < w; ++x) {
                    const int sourceColumn = (2 * x + 1) * width / (2 * w);
                    expected.append(original.at(sourceRow * width + sourceColumn));
                }
            }
            QCOMPARE(model.owners(QSize(w, h)), expected);
        }
    }

    const Snapshot before = model.snapshot(Parameters());
    model.current()->spans = {Span(0, 0, 1)};
    QVERIFY(model.record(before, Parameters(), true));
    QCOMPARE(model.owners(QSize(2, 2)), QVector<quint32>({0, 0, 0, last}));
    QCOMPARE(model.owners(model.size), QVector<quint32>({first, 0, last, 0, 0, 0, 0, last}));
}

void RegionModelTests::regionJsonRoundTrip() {
    const Model original = sampleModel();
    const QJsonDocument encoded(original.toJson());
    const QJsonObject decoded = QJsonDocument::fromJson(encoded.toJson()).object();
    QVector<Region> parsed;
    QVERIFY(Model::fromJson(decoded, original.size, parsed));
    QVERIFY(parsed == original.items);

    Model restored;
    restored.size = original.size;
    restored.items = parsed;
    QCOMPARE(restored.toJson(), encoded.object());

    // A missing regions key in an older project means the image has no regions.
    const QJsonObject legacyProject;
    QVERIFY(Model::fromJson(legacyProject.value("regions"), original.size, parsed));
    QVERIFY(parsed.isEmpty());
}

void RegionModelTests::rejectsInvalidRegionJson_data() {
    QTest::addColumn<QJsonObject>("input");

    const QJsonObject valid = sampleModel().toJson();
    auto projectWith = [&valid](const char* key, const QJsonValue& value) {
        QJsonObject project = valid;
        project[key] = value;
        return project;
    };
    auto secondRegionWith = [&valid, &projectWith](const char* key, const QJsonValue& value) {
        QJsonArray items = valid.value("items").toArray();
        QJsonObject second = items.at(1).toObject();
        second[key] = value;
        items.replace(1, second);
        return projectWith("items", items);
    };

    QTest::newRow("unknown-schema") << projectWith("schemaVersion", 2);
    QTest::newRow("mismatched-size") << projectWith("width", width + 1);
    QTest::newRow("duplicate-id") << secondRegionWith("id", 7);
    QTest::newRow("overlap-across-regions") << secondRegionWith("spans", QJsonArray{QJsonArray{0, 1, 3}});
    QTest::newRow("overlap-within-region") << secondRegionWith("spans", QJsonArray{QJsonArray{1, 0, 1}, QJsonArray{1, 0, 2}});
    QTest::newRow("row-order") << secondRegionWith("spans", QJsonArray{QJsonArray{1, 0, 1}, QJsonArray{0, 3, 4}});
    QTest::newRow("zero-width-span") << secondRegionWith("spans", QJsonArray{QJsonArray{1, 1, 1}});
    QTest::newRow("out-of-bounds-span") << secondRegionWith("spans", QJsonArray{QJsonArray{0, 2, width + 1}});
    QTest::newRow("out-of-range-offset") << secondRegionWith("offsets", QJsonObject{{"bareGrayMax", 101}});
    QTest::newRow("fractional-offset") << secondRegionWith("offsets", QJsonObject{{"goldThresh", 1.5}});
    QTest::newRow("unknown-offset") << secondRegionWith("offsets", QJsonObject{{"unknown", 1}});
}

void RegionModelTests::rejectsInvalidRegionJson() {
    QFETCH(QJsonObject, input);
    Model existing = sampleModel();
    existing.current()->name = QStringLiteral("Current project");
    const QVector<Region> previous = existing.items;
    QString error;
    QVERIFY(!Model::fromJson(input, existing.size, existing.items, &error));
    QVERIFY(existing.items == previous);
    QVERIFY(!error.isEmpty());
}

void RegionModelTests::undoRedoRestoresIndependentSnapshots() {
    Model model = sampleModel();
    Parameters globals;
    const Snapshot initial = model.snapshot(globals);
    const QVector<quint32> initialOwners = model.owners(model.size);
    const quint64 initialMaskRevision = model.maskRevision;

    QVERIFY(!model.record(initial, globals));
    QCOMPARE(model.undoCount(), 0);
    model.current()->offsets[Gold] = 35;
    globals[Gold] = 64;
    QVERIFY(model.record(initial, globals));
    QCOMPARE(model.maskRevision, initialMaskRevision);
    const Snapshot parameterEdit = model.snapshot(globals);

    model.current()->spans = {Span(0, 0, 1)};
    model.selected = model.items.last().id;
    QVERIFY(model.record(parameterEdit, globals, true));
    const Snapshot geometryEdit = model.snapshot(globals);
    const QVector<quint32> updatedOwners = model.owners(model.size);
    QVERIFY(updatedOwners != initialOwners);
    QVERIFY(model.maskRevision > initialMaskRevision);

    QVERIFY(model.restoreHistory(false, globals));
    QVERIFY(model.snapshot(globals) == parameterEdit);
    QCOMPARE(model.owners(model.size), initialOwners);
    QVERIFY(model.restoreHistory(false, globals));
    QVERIFY(model.snapshot(globals) == initial);
    QVERIFY(model.restoreHistory(true, globals));
    QVERIFY(model.snapshot(globals) == parameterEdit);
    QVERIFY(model.restoreHistory(true, globals));
    QVERIFY(model.snapshot(globals) == geometryEdit);
    QCOMPARE(model.owners(model.size), updatedOwners);

    QVERIFY(model.restoreHistory(false, globals));
    const Snapshot beforeNewEdit = model.snapshot(globals);
    globals[Gold] = 80;
    QVERIFY(model.record(beforeNewEdit, globals));
    QCOMPARE(model.redoCount(), 0);
    QVERIFY(!model.restoreHistory(true, globals));
}

void RegionModelTests::undoHistoryRemembersLatestFiftyChanges() {
    Model model = sampleModel();
    Parameters globals;
    const int originalGold = globals[Gold];
    for (int edit = 0; edit < 55; ++edit) {
        const Snapshot before = model.snapshot(globals);
        ++globals[Gold];
        QVERIFY(model.record(before, globals));
    }
    QCOMPARE(model.undoCount(), 50);
    for (int undo = 0; undo < 50; ++undo)
        QVERIFY(model.restoreHistory(false, globals));
    QCOMPARE(globals[Gold], originalGold + 5);
    QVERIFY(!model.restoreHistory(false, globals));
}

QTEST_APPLESS_MAIN(RegionModelTests)
#include "tst_region_model.moc"
