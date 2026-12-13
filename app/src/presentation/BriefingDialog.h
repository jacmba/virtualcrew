#pragma once

#include <QDialog>
#include <functional>
#include <map>
#include <set>
#include <string>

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

protected:
    /** The form closes (performed or cancelled): the draft of what was typed goes away */
    void done(int result) override;

private:
    /** Sends what the captain typed or chose to the session (see CrewCommands::setBriefingDraft) */
    void sendDraft();

    domain::BriefingKind kind_;
    /** Fields the captain touched; the others still hold the default of the aircraft */
    std::set<std::string> touched_;
    app::CrewCommands& commands_;
    /** Field key → reader of the current value (line edit or combo box) */
    std::map<std::string, std::function<QString()>> readers_;
};

}  // namespace vc::ui
