// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Stands in for Qt WebEngine's header of this name, which appshot does without (its web pages are drawings,
// qml/QtWebEngine): there is no engine, so gui/src/websources.cpp has nothing to say about how old it is.

#ifndef APPSHOT_QTWEBENGINECOREGLOBAL_H
#define APPSHOT_QTWEBENGINECOREGLOBAL_H

inline const char *qWebEngineChromiumSecurityPatchVersion()
{
	return "";
}

#endif // APPSHOT_QTWEBENGINECOREGLOBAL_H
