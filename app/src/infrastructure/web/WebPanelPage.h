#pragma once

#include <QByteArray>

namespace vc::infra {

/**
 * HTML of the panel (CSS and JS inline, no external assets). It runs in Coherent GT, an old Chromium-like engine: ES5,
 * XMLHttpRequest, polling, simple flexbox.
 */
QByteArray panelPageHtml();

}  // namespace vc::infra
