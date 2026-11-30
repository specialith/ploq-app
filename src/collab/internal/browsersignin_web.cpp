/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Ploq — sign-in for the web editor (Ploq in the browser).
 *
 * The editor is a page on the website itself, so it is signed in exactly when the website is: the
 * browser sends the site's session cookie with every request and with the room's WebSocket. There
 * is no code to receive and no local socket (browsersignin.cpp is the desktop version). "Signing
 * in" means going to the website's sign-in page, which comes back to this score afterwards.
 */

// The desktop header keeps a QLocalServer member; Qt for WebAssembly has no local sockets, and this
// version never creates one. An empty class completes the type for the member's destructor.
class QLocalServer
{
};

#include "browsersignin.h"

#include <emscripten/val.h>

#include <QUrl>

#include "log.h"

using namespace mu::collab;

BrowserSignIn::BrowserSignIn() = default;
BrowserSignIn::~BrowserSignIn() = default;

QString BrowserSignIn::pipeName(const QString&)
{
    return QString();
}

QString BrowserSignIn::codeFromLink(const QString&, const QString&)
{
    return QString();
}

bool BrowserSignIn::isActive() const
{
    return false;
}

void BrowserSignIn::cancel()
{
}

bool BrowserSignIn::start(const QString&, CodeReceived, Expired)
{
    // Same origin as the site: its sign-in page, then back to this page (a path on this site only).
    emscripten::val location = emscripten::val::global("location");
    const QString back = QString::fromStdString(location["pathname"].as<std::string>());
    const QString to = "/signin?return=" + QString::fromLatin1(QUrl::toPercentEncoding(back));
    LOGI() << "collab: not signed in on the website; going to its sign-in page";
    location.call<void>("assign", emscripten::val(to.toStdString()));
    return true;
}

void BrowserSignIn::onConnection()
{
}

void BrowserSignIn::finish()
{
}
