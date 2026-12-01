#pragma once

#include <QDialog>
#include <map>

#include "application/CrewCommands.h"

class QLineEdit;

namespace vc::ui {

/** Form of a briefing (takeoff or approach), built from the fields given by the active aircraft module */
class BriefingDialog final : public QDialog {
    Q_OBJECT
public:
    BriefingDialog(domain::BriefingKind kind, app::CrewCommands& commands, const app::CrewQueries& queries,
                   QWidget* parent = nullptr);

private slots:
    void perform();

private:
    domain::BriefingKind kind_;
    app::CrewCommands& commands_;
    /** Field key → editor */
    std::map<std::string, QLineEdit*> editors_;
};

}  // namespace vc::ui
