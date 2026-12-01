#include "presentation/BriefingDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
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
            auto* edit = new QLineEdit(QString::fromStdString(field.defaultValue), this);
            form->addRow(QString::fromStdString(field.label), edit);
            editors_[field.key] = edit;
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

void BriefingDialog::perform() {
    domain::BriefingValues values;
    for (const auto& [key, edit] : editors_) {
        values[key] = edit->text().trimmed().toStdString();
    }
    commands_.performBriefing(kind_, std::move(values));
    accept();
}

}  // namespace vc::ui
