// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The lists QML reads element by element (gui/include/listcache.h): a getter's list is built once
// while it cannot have changed, anew after its owner's change signal and after the event loop turned,
// and each time on another thread. Without it the start page froze for many seconds in 1.3.0 to 1.3.4
// (on Windows for good: "not responding").
//
//   build/gui/listcache-test

#include "listcache.h"

#include <QCoreApplication>
#include <QThread>
#include <QVariantList>

#include <cstdio>

static int checks = 0;
static int failed = 0;

static void Check(const char *what, bool good)
{
	checks++;
	if(good)
		return;
	failed++;
	std::printf("FAILED: %s\n", what);
}

// As LiveSkins and the others: a list behind a getter, a change signal that clears it first
class Owner : public QObject
{
	Q_OBJECT

	public:
		Owner()
		{
			connect(this, &Owner::changed, this, [this] { cache.Clear(); });
		}

		QVariantList items() const
		{
			return cache.Get(this, [this] {
				builds++;
				return list;
			});
		}

		void Set(const QVariantList &l)
		{
			list = l;
			emit changed();
		}

		mutable int builds = 0;

	signals:
		void changed();

	private:
		QVariantList list { 1, 2, 3 };
		ListCache<QVariantList> cache;
};

int main(int argc, char **argv)
{
	QCoreApplication app(argc, argv);

	{
		Owner o;
		// A .find over 3 elements reads the property 4 times (length, then each element): built once
		for(int i = 0; i < 4; i++)
			o.items();
		Check("built once while nothing changed", o.builds == 1);
		Check("the list itself", o.items() == QVariantList({ 1, 2, 3 }));

		// The change signal: those who hear it after the cache read the new list, built once more
		QVariantList heard;
		QObject::connect(&o, &Owner::changed, &o, [&] { heard = o.items(); });
		o.Set({ 4, 5 });
		Check("a receiver of the change reads the new list", heard == QVariantList({ 4, 5 }));
		Check("built again for the change, once", o.builds == 2);
		o.items();
		Check("still kept after the change", o.builds == 2);

		// The next turn of the event loop: built anew (a change without the signal is never missed for longer)
		QCoreApplication::sendPostedEvents();
		o.items();
		Check("built anew after the event loop turned", o.builds == 3);
		o.items();
		Check("and kept again within that turn", o.builds == 3);

		// On another thread: built each time, the owner's cache untouched
		const int before = o.builds;
		QThread *t = QThread::create([&] {
			o.items();
			o.items();
		});
		t->start();
		t->wait();
		delete t;
		Check("built each time on another thread", o.builds == before + 2);
		o.items();
		Check("the owner's own still kept", o.builds == before + 2);
	}

	// An owner gone before its drop came: the queued drop goes with it
	{
		Owner *o = new Owner;
		o->items();
		delete o;
		QCoreApplication::sendPostedEvents();
		Check("an owner deleted with a drop pending", true);
	}

	std::printf("listcache: %d checks, %d failed\n", checks, failed);
	return failed ? 1 : 0;
}

#include "listcache.moc"
