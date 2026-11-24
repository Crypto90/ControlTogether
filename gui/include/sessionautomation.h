// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_SESSIONAUTOMATION_H
#define CHIAKI_SESSIONAUTOMATION_H

#include "automation.h"

#include <QPointer>

class StreamSession;

/**
 * The automation interface's view of the session that runs (automation.h): its status as
 * JSON and the actions of docs/automation.md, done with what the stream menu does.
 */
class SessionAutomation : public AutomationTarget
{
	public:
		/** The session that runs now, or null. */
		void SetSession(StreamSession *session) { this->session = session; }
		QJsonObject Status() override;
		QString Act(const QString &action, const QJsonObject &args, QJsonObject &result) override;

	private:
		QJsonObject Invites() const;
		QPointer<StreamSession> session;
};

#endif // CHIAKI_SESSIONAUTOMATION_H
