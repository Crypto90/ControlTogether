// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_LISTCACHE_H
#define CHIAKI_LISTCACHE_H

#include <QMetaObject>
#include <QObject>
#include <QThread>

/**
 * A list that a Q_PROPERTY getter builds, kept while it cannot have changed.
 *
 * QML reads a list property again for every element it looks at: a .find, .filter or loop over
 * Chiaki.skins.skins is one call of the getter per element. A getter that builds its list anew each
 * time costs n builds per look, and many bindings look at the lists of the shop's pieces at once;
 * with the lists of 1.3 that kept the window from answering for many seconds at start (worst on
 * Windows, where every settings read is a registry read). Kept until its owner says it changed
 * (Clear(), from its notify signals, connected before anyone else's) and never past the current
 * turn of the event loop, so that a change elsewhere is never missed for longer than that.
 */
template<typename T>
class ListCache
{
	public:
		template<typename Build>
		T Get(const QObject *owner, Build build) const
		{
			// On the owner's thread only (the window's); elsewhere built each time, as before
			if(QThread::currentThread() != owner->thread())
				return build();
			if(!valid)
			{
				value = build();
				valid = true;
				if(!drop_due)
				{
					drop_due = true;
					// Dropped with the owner if it goes first (a queued call to a deleted object never comes)
					QMetaObject::invokeMethod(const_cast<QObject *>(owner), [this] {
						drop_due = false;
						Clear();
					}, Qt::QueuedConnection);
				}
			}
			return value;
		}

		void Clear() const
		{
			valid = false;
			value = T();
		}

	private:
		mutable T value;
		mutable bool valid = false;
		mutable bool drop_due = false;
};

#endif // CHIAKI_LISTCACHE_H
