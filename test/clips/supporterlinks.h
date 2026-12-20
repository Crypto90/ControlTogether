// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// For test/clips.cpp: "member" is a valid key.
#pragma once
#include <QString>
namespace supporter { inline bool Valid(const QString &key) { return key == QLatin1String("member"); } }
