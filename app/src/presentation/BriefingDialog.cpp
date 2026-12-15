#include "presentation/BriefingDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QVBoxLayout>

namespace vc::ui {

BriefingDialog::BriefingDialog(domain::BriefingKind kind, app::CrewCommands& commands,
                               const app::CrewQueries& queries, QWidget* parent)
    : QDialog(parent), kind_(kind), commands_(commands) {
    const bool takeoff = kind == domain::BriefingKind::Takeoff;
    setWindowTitle(takeoff ? tr("Takeoff briefing") : tr("Approach briefing"));
    setMinimumWidth(340);

    auto* layout = new QVBoxLayout(this);
    const auto fields = queries.briefingFields(kind);
    if (fields.empty()) {
        auto* note = new QLabel(tr("No briefing data for this aircraft yet"), this);
        note->setProperty("role", "muted");
        note->setWordWrap(true);
        layout->addWidget(note);
    } else {
        auto* form = new QFormLayout();
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        for (const auto& field : fields) {
            const QString value = QString::fromStdString(field.defaultValue);
            if (field.typed) {
                touched_.insert(field.key);  // typed before: stays a draft when the window is opened again
            }
            if (field.type == app::BriefingField::Type::Choice) {
                auto* combo = new QComboBox(this);
                for (const auto& choice : field.choices) {
                    combo->addItem(QString::fromStdString(choice));
                }
                combo->setCurrentText(value);
                connect(combo, &QComboBox::textActivated, this, [this, key = field.key](const QString&) {
                    touched_.insert(key);
                    sendDraft();
                });
                form->addRow(QString::fromStdString(field.label), combo);
                readers_[field.key] = [combo] { return combo->currentText(); };
                continue;
            }
            auto* edit = new QLineEdit(value, this);
            if (field.type == app::BriefingField::Type::Number) {
                const QString pattern = field.allowNegative ? QStringLiteral("^-?\\d*$") : QStringLiteral("^\\d*$");
                edit->setValidator(new QRegularExpressionValidator(QRegularExpression(pattern), edit));
            } else {
                edit->setText(value.toUpper());
                connect(edit, &QLineEdit::textEdited, edit, [edit](const QString& text) {
                    const int cursor = edit->cursorPosition();
                    edit->setText(text.toUpper());
                    edit->setCursorPosition(cursor);
                });
            }
            connect(edit, &QLineEdit::textEdited, this, [this, key = field.key](const QString&) {
                touched_.insert(key);
                sendDraft();
            });
            form->addRow(QString::fromStdString(field.label), edit);
            readers_[field.key] = [edit] { return edit->text(); };
        }
        layout->addLayout(form);
    }

    auto* buttons = new QDialogButtonBox(this);
    auto* perform = buttons->addButton(tr("Perform briefing"), QDialogButtonBox::AcceptRole);
    perform->setDefault(true);
    buttons->addButton(QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &BriefingDialog::perform);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void BriefingDialog::sendDraft() {
    domain::BriefingValues typed;
    for (const auto& key : touched_) {
        if (const auto reader = readers_.find(key); reader != readers_.end()) {
            if (const auto value = reader->second().trimmed(); !value.isEmpty()) {
                typed[key] = value.toStdString();
            }
        }
    }
    commands_.setBriefingDraft(kind_, std::move(typed));
}

void BriefingDialog::perform() {
    domain::BriefingValues values;
    for (const auto& [key, read] : readers_) {
        values[key] = read().trimmed().toStdString();
    }
    commands_.performBriefing(kind_, std::move(values));
    accept();
}

}  // namespace vc::ui
