#pragma once

#include <QDialog>
#include <functional>
#include <map>

#include "application/CrewCommands.h"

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
    /** Field key → reader of the current value (line edit or combo box) */
    std::map<std::string, std::function<QString()>> readers_;
};

}  // namespace vc::ui
