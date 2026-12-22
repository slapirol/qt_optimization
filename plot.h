#pragma once
#include "optimization.h"
#include <QtWidgets>

inline QString fmt(double v, int digits = 10) { return QString::number(v, 'g', digits); }
inline QString pointText(const std::vector<double>& x, int digits = 10) {
    QStringList parts;
    for (double v : x) parts << fmt(v, digits);
    return "(" + parts.join("; ") + ")";
}

class Plot : public QWidget {
    QImage map;
    int a = 0, b = 1;
    double low = 0, high = 0;
    static QColor color(double t) {
        static const QColor colors[] = { "#202554","#225d91","#138f97","#66c6ab","#d1e7ad","#ffe9a1" };
        t = std::clamp(t, 0., 1.) * 5;
        int i = std::min(4, int(t));
        double u = t - i;
        auto mix = [u](int l, int r) { return qRound(l + (r - l) * u); };
        return QColor(mix(colors[i].red(), colors[i + 1].red()),
                      mix(colors[i].green(), colors[i + 1].green()),
                      mix(colors[i].blue(), colors[i + 1].blue()));
    }
public:
    Box box;
    Trace trace;
    int index = 0, fid = 1;
    Plot() { setMinimumSize(410, 330); }
    void slice(int i, int j) {
        a = i; b = j;
        auto f = makeFunction(fid); // отдельный счётчик для отрисовки
        auto x = trace.steps.back().x;
        constexpr int n = 481;
        map = QImage(n, n, QImage::Format_RGB32);
        std::vector<double> z(n * n);
        for (int y = 0; y < n; ++y) {
            x[b] = box.hi[b] - (box.hi[b] - box.lo[b]) * y / (n - 1);
            for (int col = 0; col < n; ++col) {
                x[a] = box.lo[a] + (box.hi[a] - box.lo[a]) * col / (n - 1);
                z[y * n + col] = f->value(x);
            }
        }
        auto bounds = std::minmax_element(z.begin(), z.end());
        low = *bounds.first; high = *bounds.second;
        // Логарифмическая шкала выделяет долины около минимума.
        for (double& v : z)
            v = high > low ? std::log1p(500 * ((v - low) / (high - low))) / std::log(501.) : 0;
        for (int k = 0; k < n * n; ++k) {
            int level = int(z[k] * 16);
            bool edge = (k % n && int(z[k - 1] * 16) != level) || (k >= n && int(z[k - n] * 16) != level);
            QColor c = color(z[k]);
            map.setPixel(k % n, k / n, (edge ? c.darker(125) : c).rgb());
        }
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        if (map.isNull()) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        int side = std::min(width() - 125, height() - 97);
        QRectF r((width() - side) / 2. + 16, 20, side, side);
        p.drawImage(r, map);
        p.setPen(QColor("#31435b"));
        for (int i = 0; i <= 4; ++i) {
            double t = i / 4.;
            auto tick = [&](int axis) {return fmt(box.lo[axis] + t * (box.hi[axis] - box.lo[axis]), 5); };
            p.drawText(QRectF(r.left() + t * side - 42, r.bottom() + 4, 84, 20), Qt::AlignCenter, tick(a));
            p.drawText(QRectF(r.left() - 78, r.bottom() - t * side - 10, 72, 20), Qt::AlignRight | Qt::AlignVCenter, tick(b));
        }
        p.drawText(QPointF(r.right() + 12, r.bottom() - 3), "x" + QString::number(a + 1));
        p.drawText(QPointF(r.left(), r.top() - 5), "x" + QString::number(b + 1));
        QLinearGradient scale(r.left(), 0, r.right(), 0);
        for (int i = 0; i <= 5; ++i) scale.setColorAt(i / 5., color(i / 5.));
        p.fillRect(QRectF(r.left(), r.bottom() + 33, side, 8), scale);
        QRectF labels(r.left(), r.bottom() + 45, side, 22);
        p.drawText(labels, Qt::AlignLeft, fmt(low, 5));
        p.drawText(labels, Qt::AlignHCenter, "f(x) · лог. шкала");
        p.drawText(labels, Qt::AlignRight, fmt(high, 5));
        QPolygonF path;
        for (int i = 0; i <= index; ++i) {
            const auto& x = trace.steps[i].x;
            auto norm = [&](int d) {return (x[d] - box.lo[d]) / (box.hi[d] - box.lo[d]); };
            path << QPointF(r.left() + side * norm(a), r.bottom() - side * norm(b));
        }
        p.setPen(QPen(Qt::white, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(path);
        p.setPen(QPen(QColor("#d43446"), 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(path);
        p.setPen(QPen(Qt::white, 2));
        p.setBrush(QColor("#172942"));
        p.drawRect(QRectF(path.first() - QPointF(7, 7), QSizeF(14, 14)));
        p.setBrush(QColor("#d43446"));
        p.drawEllipse(path.last(), 5.5, 5.5);
    }
};
