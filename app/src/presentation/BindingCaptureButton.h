#pragma once

#include <QPushButton>
#include <QString>
#include <QTimer>

#include "application/Settings.h"
#include "application/ports/ControllerCapture.h"

namespace vc::ui {

/**
 * A button showing a keyboard shortcut or a game controller button. Clicking it listens to the next key combination
 * (keyboard) or controller button (joystick) that becomes the value; Esc or the timeout cancels and keeps the previous
 * value.
 */
class BindingCaptureButton final : public QPushButton {
    Q_OBJECT
public:
    using Kind = app::ButtonBinding::Kind;

    static constexpr int kTimeoutMs = 10000;
    static constexpr int kPollMs = 30;

    /** `controllers` may be null: the controller capture is then not available */
    explicit BindingCaptureButton(app::ControllerCapture* controllers, QWidget* parent = nullptr);
    ~BindingCaptureButton() override;

    /** Kind Keyboard or Joystick; cancels a capture in progress */
    void setKind(Kind kind);
    void setValue(const QString& value);
    [[nodiscard]] QString value() const { return value_; }
    [[nodiscard]] bool isListening() const { return listening_; }

protected:
    bool event(QEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    void startListening();
    void stopListening();
    void finish(const QString& value);
    void pollController();
    void refreshText();
    bool handleKey(QKeyEvent* event);

    app::ControllerCapture* controllers_;
    Kind kind_ = Kind::Keyboard;
    QString value_;
    bool listening_ = false;
    QTimer pollTimer_;
    QTimer timeout_;
};

}  // namespace vc::ui
