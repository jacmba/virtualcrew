#include "presentation/Theme.h"

#include <QFont>
#include <QPainter>
#include <QPixmap>
#include <QtMath>

namespace vc::ui {

QString cockpitStyleSheet() {
    return QStringLiteral(R"(
QWidget { background: #12171d; color: #e6edf3; font-family: "Segoe UI", sans-serif; font-size: 10pt; }
QDialog, QMainWindow { background: #12171d; }
QLabel { background: transparent; }
QLabel[role="muted"] { color: #8b98a5; }
QLabel[role="section"] { color: #8b98a5; font-size: 8pt; font-weight: 600; letter-spacing: 1px; }
QLabel[role="phase"] { font-size: 24pt; font-weight: 700; color: #ffffff; }
QLabel[role="countdown"] { font-family: Consolas, "Cascadia Mono", monospace; font-size: 26pt; font-weight: 700; color: #ffffff; }
QLabel[role="title"] { font-weight: 600; }
QLabel[role="item"] { font-size: 12pt; font-weight: 600; }
QLabel[state="ok"] { color: #3fb950; }
QLabel[state="warn"] { color: #f0b429; }
QLabel[state="error"] { color: #f85149; }
QLabel[state="info"] { color: #58a6ff; }
QFrame[card="true"] { background: #1b232c; border: 1px solid #2a3541; border-radius: 8px; }
QFrame[card="true"] QLabel { background: transparent; }
QPushButton { background: #263340; border: 1px solid #34424f; border-radius: 6px; padding: 7px 12px; }
QPushButton:hover { background: #2f3f4f; }
QPushButton:pressed { background: #1f2a35; }
QPushButton:disabled { color: #5d6a77; background: #1a222b; border-color: #232d37; }
QPushButton[role="primary"] { background: #1f7a4d; border-color: #2a9d65; font-size: 14pt; font-weight: 700;
    border-radius: 10px; min-height: 64px; }
QPushButton[role="primary"]:hover { background: #249459; }
QPushButton[role="primary"]:pressed { background: #19653f; }
QPushButton[role="primary"]:disabled { background: #1a222b; border-color: #232d37; color: #5d6a77; }
QLabel[role="primaryText"] { font-size: 14pt; font-weight: 700; color: #ffffff; }
QLabel[role="primaryText"]:disabled { color: #5d6a77; }
QPushButton[role="phaseStep"] { background: #b71c1c; border-color: #e53935; color: #ffffff; min-height: 0; min-width: 0; padding: 2px 6px; font-weight: 700; }
QPushButton[role="phaseStep"]:hover { background: #c62828; }
QPushButton[role="phaseStep"]:pressed { background: #7f0000; }
QPushButton[role="phaseStep"]:disabled { background: #3a2323; border-color: #5a3a3a; color: #7a6a6a; }
QPushButton[role="secondary"] { background: #2c3340; border-color: #4a5668; font-weight: 600; min-height: 36px; }
QPushButton[role="done"] { border-color: #2a9d65; color: #3fb950; }
QPushButton[role="danger"] { color: #f85149; }
QPushButton:checked { background: #1f6feb; border-color: #58a6ff; color: #ffffff; }
QProgressBar { background: #0d1217; border: 1px solid #2a3541; border-radius: 4px; }
QProgressBar::chunk { background: #58a6ff; border-radius: 3px; }
QToolButton { background: transparent; border: none; border-radius: 6px; padding: 4px; }
QToolButton:hover { background: #263340; }
QListWidget { background: #0d1217; border: 1px solid #2a3541; border-radius: 8px; padding: 4px; outline: 0; }
QListWidget::item { padding: 2px 4px; }
QLineEdit, QComboBox { background: #0d1217; border: 1px solid #34424f; border-radius: 5px; padding: 4px 6px; }
QLineEdit:focus, QComboBox:focus { border-color: #58a6ff; }
QComboBox QAbstractItemView { background: #1b232c; selection-background-color: #2f3f4f; }
QGroupBox { border: 1px solid #2a3541; border-radius: 8px; margin-top: 12px; padding: 10px 8px 8px 8px; }
QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; color: #8b98a5; }
QSlider::groove:horizontal { height: 4px; background: #34424f; border-radius: 2px; }
QSlider::handle:horizontal { width: 16px; margin: -6px 0; border-radius: 8px; background: #58a6ff; }
QSlider::sub-page:horizontal { background: #58a6ff; border-radius: 2px; }
QScrollArea { border: none; }
QScrollBar:vertical { background: transparent; width: 10px; }
QScrollBar::handle:vertical { background: #34424f; border-radius: 5px; min-height: 24px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QToolTip { background: #1b232c; color: #e6edf3; border: 1px solid #34424f; }
QMessageBox { background: #12171d; }
)");
}

QIcon gearIcon() {
    constexpr int size = 64;
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(size / 2.0, size / 2.0);
    const QColor color("#c9d4df");
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    // Teeth
    for (int i = 0; i < 8; ++i) {
        painter.save();
        painter.rotate(i * 45.0);
        painter.drawRoundedRect(QRectF(-6, -29, 12, 14), 2, 2);
        painter.restore();
    }
    // Body with a hole
    painter.drawEllipse(QPointF(0, 0), 21, 21);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.drawEllipse(QPointF(0, 0), 9, 9);
    painter.end();
    return QIcon(pixmap);
}

QIcon microphoneIcon(bool muted) {
    constexpr int size = 64;
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor color(muted ? "#f0883e" : "#3fb950");
    QPen pen(color, 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawRoundedRect(QRectF(23, 6, 18, 33), 9, 9);  // capsule
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawArc(QRectF(15, 17, 34, 30), 180 * 16, 180 * 16);  // holder
    painter.drawLine(QPointF(32, 47), QPointF(32, 56));
    painter.drawLine(QPointF(22, 56), QPointF(42, 56));
    if (muted) {
        // crossed out: a slash with a dark edge so that it shows over the microphone
        painter.setPen(QPen(QColor("#12171d"), 11, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(10, 8), QPointF(54, 58));
        painter.setPen(QPen(color, 6, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(10, 8), QPointF(54, 58));
    }
    painter.end();
    return QIcon(pixmap);
}

QIcon appIcon() {
    QIcon icon;
    for (const int size : {256, 64, 32, 16}) {
        icon.addFile(QStringLiteral(":/brand/virtualcrew-%1.png").arg(size));
    }
    return icon;
}

}  // namespace vc::ui
