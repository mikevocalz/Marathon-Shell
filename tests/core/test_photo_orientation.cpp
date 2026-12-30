#include <QImage>
#include <QTest>

#include "PhotoOrientation.h"

class TestPhotoOrientation : public QObject {
    Q_OBJECT

  private slots:
    void photosMatchTheViewfinder_data() {
        QTest::addColumn<int>("rotation");
        QTest::addColumn<bool>("mirrored");
        QTest::addColumn<QString>("pixels");
        QTest::newRow("rear-0") << 0 << false << QStringLiteral("abcdef");
        QTest::newRow("front-0") << 0 << true << QStringLiteral("cbafed");
        QTest::newRow("rear-90") << 90 << false << QStringLiteral("daebfc");
        QTest::newRow("front-90") << 90 << true << QStringLiteral("adbecf");
        QTest::newRow("rear-180") << 180 << false << QStringLiteral("fedcba");
        QTest::newRow("front-180") << 180 << true << QStringLiteral("defabc");
        QTest::newRow("rear-270") << 270 << false << QStringLiteral("cfbead");
        QTest::newRow("front-270") << 270 << true << QStringLiteral("fcebda");
    }

    void photosMatchTheViewfinder() {
        QFETCH(int, rotation);
        QFETCH(bool, mirrored);
        QFETCH(QString, pixels);
        QImage image(3, 2, QImage::Format_RGB32);
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                image.setPixel(x, y, qRgb('a' + y * 3 + x, 0, 0));

        const QImage result = orientPhoto(image, rotation, mirrored);
        QCOMPARE(result.size(), rotation % 180 ? QSize(2, 3) : QSize(3, 2));
        QString actual;
        for (int y = 0; y < result.height(); ++y)
            for (int x = 0; x < result.width(); ++x)
                actual.append(QChar(qRed(result.pixel(x, y))));
        QCOMPARE(actual, pixels);
    }
};

QTEST_GUILESS_MAIN(TestPhotoOrientation)
#include "test_photo_orientation.moc"
