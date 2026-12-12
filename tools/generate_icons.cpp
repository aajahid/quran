// Generates the transport glyphs in src/icons/ as 256x256 antialiased
// PNGs (white on transparent; QML colorizes them per theme). Glyphs are
// designed on a 24x24 grid. Rebuild with:
//   g++ -std=c++17 -fPIC tools/generate_icons.cpp -o /tmp/gen_icons \
//       -I/usr/include/qt6 -I/usr/include/qt6/QtGui -I/usr/include/qt6/QtCore \
//       -lQt6Gui -lQt6Core
//   /tmp/gen_icons src/icons
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPolygonF>
#include <QDir>
#include <iostream>
#include <memory>

namespace {
const double kSize = 256.0;
const double kScale = kSize / 24.0;

QImage canvas() {
    QImage image(int(kSize), int(kSize), QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    return image;
}

std::unique_ptr<QPainter> painterFor(QImage &image) {
    auto p = std::make_unique<QPainter>(&image);
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    p->scale(kScale, kScale);
    p->setPen(Qt::NoPen);
    p->setBrush(Qt::white);
    return p;
}

void save(QImage &image, const QString &path) {
    if (!image.save(path))
        std::cerr << "failed: " << path.toStdString() << "\n";
}

void polygon(QPainter &p, std::initializer_list<QPointF> points) {
    QPolygonF poly;
    for (const QPointF &pt : points)
        poly << pt;
    p.drawPolygon(poly);
}
} // namespace

int main(int argc, char **argv) {
    QGuiApplication app(argc, argv);
    const QString outDir = argc > 1 ? argv[1] : QStringLiteral("src/icons");
    QDir().mkpath(outDir);

    {   // play
        QImage img = canvas();
        auto p = painterFor(img);
        polygon(*p, {{9, 6}, {19, 12}, {9, 18}});
        p->end();
        save(img, outDir + "/play.png");
    }
    {   // pause
        QImage img = canvas();
        auto p = painterFor(img);
        p->drawRect(QRectF(7, 6, 3.5, 12));
        p->drawRect(QRectF(13.5, 6, 3.5, 12));
        p->end();
        save(img, outDir + "/pause.png");
    }
    {   // previous
        QImage img = canvas();
        auto p = painterFor(img);
        p->drawRect(QRectF(4, 6, 3, 12));
        polygon(*p, {{18, 6}, {9, 12}, {18, 18}});
        p->end();
        save(img, outDir + "/previous.png");
    }
    {   // next
        QImage img = canvas();
        auto p = painterFor(img);
        polygon(*p, {{6, 6}, {15, 12}, {6, 18}});
        p->drawRect(QRectF(17, 6, 3, 12));
        p->end();
        save(img, outDir + "/next.png");
    }
    {   // restart: near-full arc, arrowhead at the top
        QImage img = canvas();
        auto p = painterFor(img);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(Qt::white, 2.0));
        p->drawArc(QRectF(5, 5, 14, 14), -30 * 16, 320 * 16);
        p->setPen(Qt::NoPen);
        p->setBrush(Qt::white);
        polygon(*p, {{17.4, 6.5}, {14.5, 2.7}, {12.7, 7.5}});
        p->end();
        save(img, outDir + "/restart.png");
    }
    {   // repeat: two opposing arcs with arrowheads (all repeat modes
        // share this glyph; QML overlays the mode badge)
        QImage img = canvas();
        auto p = painterFor(img);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(Qt::white, 2.5));
        p->drawArc(QRectF(5, 5, 14, 14), 195 * 16, 150 * 16);
        p->drawArc(QRectF(5, 5, 14, 14), 15 * 16, 150 * 16);
        p->setPen(Qt::NoPen);
        p->setBrush(Qt::white);
        polygon(*p, {{19.5, 13.1}, {21.1, 8.9}, {16.1, 10.3}});
        polygon(*p, {{4.5, 10.9}, {2.9, 15.1}, {7.9, 13.7}});
        p->end();
        save(img, outDir + "/repeat.png");
    }
    {   // settings: gear with eight teeth and a clear center hole
        QImage img = canvas();
        auto p = painterFor(img);
        for (int i = 0; i < 8; ++i) {
            p->save();
            p->translate(12, 12);
            p->rotate(i * 45.0);
            p->drawRect(QRectF(-1.3, -8.2, 2.6, 3.4));
            p->restore();
        }
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(Qt::white, 3.4));
        p->drawEllipse(QPointF(12, 12), 4.3, 4.3);
        p->end();
        save(img, outDir + "/settings.png");
    }
    {   // minimize: a window outline with the minimize dash inside it
        QImage img = canvas();
        auto p = painterFor(img);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(Qt::white, 2.0));
        p->drawRoundedRect(QRectF(4.5, 5.5, 15, 13), 2.0, 2.0);
        p->setPen(Qt::NoPen);
        p->setBrush(Qt::white);
        p->drawRect(QRectF(9, 14.5, 6, 2.2));
        p->end();
        save(img, outDir + "/minimize.png");
    }
    return 0;
}
