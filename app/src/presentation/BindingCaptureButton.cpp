#include "presentation/BindingCaptureButton.h"

#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <utility>

namespace vc::ui {

namespace {

/** Readable text of a controller value "<device>/<button>[|<label>]": "<label or device> / <button>" */
QString joystickDisplay(const QString& value) {
    const int bar = value.indexOf('|');
    const QString head = value.left(bar);
    const int slash = head.lastIndexOf('/');
    if (slash <= 0) {
        return value;
    }
    const QString label = bar >= 0 ? value.mid(bar + 1).trimmed() : QString();
    return (label.isEmpty() ? head.left(slash) : label) + " / " + head.mid(slash + 1);
}

bool isModifierKey(int key) {
    switch (key) {
        case Qt::Key_Control:
        case Qt::Key_Shift:
        case Qt::Key_Alt:
        case Qt::Key_AltGr:
        case Qt::Key_Meta:
        case Qt::Key_Super_L:
        case Qt::Key_Super_R:
        case Qt::Key_Hyper_L:
        case Qt::Key_Hyper_R:
        case Qt::Key_CapsLock:
        case Qt::Key_NumLock:
        case Qt::Key_ScrollLock:
        case Qt::Key_unknown: return true;
        default: return false;
    }
}

}  // namespace

BindingCaptureButton::BindingCaptureButton(app::ControllerCapture* controllers, QWidget* parent)
    : QPushButton(parent), controllers_(controllers) {
    setAutoDefault(false);
    setFocusPolicy(Qt::StrongFocus);
    pollTimer_.setInterval(kPollMs);
    timeout_.setInterval(kTimeoutMs);
    timeout_.setSingleShot(true);
    connect(&pollTimer_, &QTimer::timeout, this, &BindingCaptureButton::pollController);
    connect(&timeout_, &QTimer::timeout, this, &BindingCaptureButton::stopListening);
    connect(this, &QPushButton::clicked, this, [this] {
        if (listening_) {
            stopListening();
        } else {
            startListening();
        }
    });
    refreshText();
}

BindingCaptureButton::~BindingCaptureButton() {
    if (listening_) {
        stopListening();
    }
}

void BindingCaptureButton::setKind(Kind kind) {
    stopListening();
    kind_ = kind;
    refreshText();
}

void BindingCaptureButton::setValue(const QString& value) {
    value_ = value;
    refreshText();
}

void BindingCaptureButton::refreshText() {
    if (listening_) {
        setText(kind_ == Kind::Keyboard ? tr("Press a key combination...") : tr("Press a controller button..."));
    } else if (kind_ == Kind::Joystick && controllers_ == nullptr) {
        setText(tr("No controller support"));
    } else {
        setText(value_.isEmpty() ? tr("Click to set") : (kind_ == Kind::Joystick ? joystickDisplay(value_) : value_));
    }
    setEnabled(!(kind_ == Kind::Joystick && controllers_ == nullptr));
}

void BindingCaptureButton::startListening() {
    if (listening_) {
        return;
    }
    if (kind_ == Kind::Joystick) {
        if (controllers_ == nullptr) {
            return;
        }
        controllers_->start();
        pollTimer_.start();
    } else {
        setFocus();
        grabKeyboard();
    }
    timeout_.start();
    listening_ = true;
    pendingModifier_ = 0;
    refreshText();
}

void BindingCaptureButton::stopListening() {
    const bool wasListening = listening_;
    listening_ = false;
    pollTimer_.stop();
    timeout_.stop();
    if (wasListening) {
        if (kind_ == Kind::Joystick && controllers_ != nullptr) {
            controllers_->stop();
        } else {
            releaseKeyboard();
        }
    }
    refreshText();
}

void BindingCaptureButton::finish(const QString& value) {
    value_ = value;
    stopListening();
}

void BindingCaptureButton::pollController() {
    if (controllers_ == nullptr) {
        return;
    }
    if (const auto pressed = controllers_->takePressed()) {
        finish(QString::fromStdString(*pressed));
    }
}

bool BindingCaptureButton::handleKey(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        stopListening();
        return true;
    }
    if (kind_ != Kind::Keyboard) {
        return true;  // listening to a controller: the keyboard is ignored
    }
    if (isModifierKey(event->key())) {
        const int key = event->key();
        const bool standalone = key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt || key == Qt::Key_Meta;
        pendingModifier_ = allowModifierKeys_ && standalone ? key : 0;
        return true;
    }
    pendingModifier_ = 0;
    const Qt::KeyboardModifiers modifiers =
        event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier);
    finish(QKeySequence(QKeyCombination(modifiers, static_cast<Qt::Key>(event->key())))
               .toString(QKeySequence::PortableText));
    return true;
}

bool BindingCaptureButton::event(QEvent* event) {
    if (listening_) {
        switch (event->type()) {
            case QEvent::ShortcutOverride:
                event->accept();  // the keys belong to the capture, not to the shortcuts of the window
                return true;
            case QEvent::KeyPress: return handleKey(static_cast<QKeyEvent*>(event));
            case QEvent::KeyRelease: {
                const auto* key = static_cast<QKeyEvent*>(event);
                if (!key->isAutoRepeat() && pendingModifier_ != 0 && key->key() == pendingModifier_) {
                    const int modifier = std::exchange(pendingModifier_, 0);
                    finish(modifier == Qt::Key_Control ? QStringLiteral("Ctrl")
                           : modifier == Qt::Key_Shift ? QStringLiteral("Shift")
                           : modifier == Qt::Key_Alt   ? QStringLiteral("Alt")
                                                       : QStringLiteral("Meta"));
                }
                return true;
            }
            default: break;
        }
    }
    return QPushButton::event(event);
}

void BindingCaptureButton::focusOutEvent(QFocusEvent* event) {
    if (listening_ && kind_ == Kind::Keyboard) {
        stopListening();
    }
    QPushButton::focusOutEvent(event);
}

}  // namespace vc::ui
