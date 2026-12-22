// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "webpageview.h"

#include <QCoreApplication>
#include <QDir>
#include <QImage>
#include <QLoggingCategory>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include <windows.h>
#include <objbase.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <roapi.h>
#include <winstring.h>
#include <dispatcherqueue.h>
#include <windows.foundation.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.directx.direct3d11.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <windows.ui.composition.h>
#include <wrl/client.h>

#include <WebView2.h>

using Microsoft::WRL::ComPtr;
namespace Foundation = ABI::Windows::Foundation;
namespace Capture = ABI::Windows::Graphics::Capture;
namespace Composition = ABI::Windows::UI::Composition;
namespace Direct3D = ABI::Windows::Graphics::DirectX::Direct3D11;
// mingw-w64 leaves this one outside of ABI
using DxgiInterfaceAccess = ::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess;
constexpr auto kPixels = ABI::Windows::Graphics::DirectX::DirectXPixelFormat_B8G8R8A8UIntNormalized;

Q_LOGGING_CATEGORY(chiakiWebPages, "chiaki.gui.webpages", QtInfoMsg)

namespace
{
/** How often a page's picture is looked for: as often as a stream at 60 pictures a second can show one. */
constexpr auto kPace = std::chrono::milliseconds(16);
/** Pictures of a page that wait to be fetched, at most: enough for a screen with 180 a second. */
constexpr int kWaiting = 3;

QString Code(HRESULT hr)
{
	return QStringLiteral("0x%1").arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
}

/** Text that WebView2 hands over to keep. */
struct Text
{
	LPWSTR text = nullptr;
	~Text() { CoTaskMemFree(text); }
	LPWSTR *operator&() { return &text; }
	QString get() const { return text ? QString::fromWCharArray(text) : QString(); }
};

/** Something of WebView2 seen as a newer kind of it: null where this computer's WebView2 is older. */
template<class To, class From>
ComPtr<To> As(const ComPtr<From> &from, REFIID iid)
{
	ComPtr<To> to;
	if(from)
		from->QueryInterface(iid, reinterpret_cast<void **>(to.GetAddressOf()));
	return to;
}

/** One of WebView2's many callbacks: an object with a single Invoke(). */
template<class Interface, class Method>
class Callback;

template<class Interface, class... Args>
class Callback<Interface, HRESULT (STDMETHODCALLTYPE Interface::*)(Args...)> final : public Interface
{
	public:
		using Function = std::function<void(Args...)>;
		Callback(REFIID iid, Function function) : iid(iid), function(std::move(function)) {}

		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID wanted, void **out) override
		{
			if(!out)
				return E_POINTER;
			if(!IsEqualIID(wanted, iid) && !IsEqualIID(wanted, IID_IUnknown))
			{
				*out = nullptr;
				return E_NOINTERFACE;
			}
			*out = static_cast<Interface *>(this);
			AddRef();
			return S_OK;
		}
		ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
		ULONG STDMETHODCALLTYPE Release() override
		{
			const ULONG left = --references;
			if(!left)
				delete this;
			return left;
		}
		HRESULT STDMETHODCALLTYPE Invoke(Args... args) override
		{
			function(args...);
			return S_OK;
		}

	private:
		const IID iid;
		const Function function;
		std::atomic<ULONG> references { 1 };
};

template<class Interface, class Function>
ComPtr<Interface> When(REFIID iid, Function &&function)
{
	ComPtr<Interface> made;
	made.Attach(new Callback<Interface, decltype(&Interface::Invoke)>(iid, std::forward<Function>(function)));
	return made;
}
#define WHEN(kind, ...) When<kind>(IID_##kind, __VA_ARGS__).Get()

/** What the browser is started with. */
class Options final : public ICoreWebView2EnvironmentOptions
{
	public:
		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID wanted, void **out) override
		{
			if(!out)
				return E_POINTER;
			if(!IsEqualIID(wanted, IID_ICoreWebView2EnvironmentOptions) && !IsEqualIID(wanted, IID_IUnknown))
			{
				*out = nullptr;
				return E_NOINTERFACE;
			}
			*out = static_cast<ICoreWebView2EnvironmentOptions *>(this);
			AddRef();
			return S_OK;
		}
		ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
		ULONG STDMETHODCALLTYPE Release() override
		{
			const ULONG left = --references;
			if(!left)
				delete this;
			return left;
		}
		// Sound starts without a click, nothing slows down because no window shows it, no scroll bars in a stream
		HRESULT STDMETHODCALLTYPE get_AdditionalBrowserArguments(LPWSTR *value) override
		{
			return Copy(L"--autoplay-policy=no-user-gesture-required --disable-background-timer-throttling"
				L" --disable-backgrounding-occluded-windows --disable-renderer-backgrounding --hide-scrollbars", value);
		}
		HRESULT STDMETHODCALLTYPE put_AdditionalBrowserArguments(LPCWSTR) override { return E_NOTIMPL; }
		HRESULT STDMETHODCALLTYPE get_Language(LPWSTR *value) override
		{
			*value = nullptr;
			return S_OK;
		}
		HRESULT STDMETHODCALLTYPE put_Language(LPCWSTR) override { return E_NOTIMPL; }
		// The oldest WebView2 that will do (spring 2022): what is newer is asked for piece by piece
		HRESULT STDMETHODCALLTYPE get_TargetCompatibleBrowserVersion(LPWSTR *value) override { return Copy(L"100.0.1185.36", value); }
		HRESULT STDMETHODCALLTYPE put_TargetCompatibleBrowserVersion(LPCWSTR) override { return E_NOTIMPL; }
		HRESULT STDMETHODCALLTYPE get_AllowSingleSignOnUsingOSPrimaryAccount(BOOL *value) override
		{
			*value = FALSE;
			return S_OK;
		}
		HRESULT STDMETHODCALLTYPE put_AllowSingleSignOnUsingOSPrimaryAccount(BOOL) override { return E_NOTIMPL; }

	private:
		std::atomic<ULONG> references { 1 };

		static HRESULT Copy(const wchar_t *text, LPWSTR *value)
		{
			const size_t size = (std::wcslen(text) + 1) * sizeof(wchar_t);
			*value = static_cast<LPWSTR>(CoTaskMemAlloc(size));
			if(!*value)
				return E_OUTOFMEMORY;
			std::memcpy(*value, text, size);
			return S_OK;
		}
};

/** One of Windows' own classes by its name. */
struct Name
{
	HSTRING name = nullptr;
	explicit Name(const wchar_t *text) { WindowsCreateString(text, static_cast<UINT32>(std::wcslen(text)), &name); }
	~Name() { WindowsDeleteString(name); }
};

template<class Interface>
HRESULT Factory(const wchar_t *of, ComPtr<Interface> &factory)
{
	const Name name(of);
	return RoGetActivationFactory(name.name, __uuidof(Interface), reinterpret_cast<void **>(factory.ReleaseAndGetAddressOf()));
}

/** The pictures of one page: Windows captures them, Fetcher's thread fetches them, the item shows the last one. */
struct Pictures
{
	std::mutex mutex;
	ComPtr<Capture::IDirect3D11CaptureFramePool> pool;
	ComPtr<Capture::IGraphicsCaptureSession> session;
	ComPtr<ID3D11Texture2D> readable;
	QSize size;
	QImage last, spare;
	bool fresh = false;
	bool broken = false;
	/** Called with every new picture, and once when the graphics card is gone; on Fetcher's thread. */
	std::function<void()> came;
};

/** What all pages share: the graphics card they are captured on and the thread that fetches their pictures. */
class Fetcher
{
	public:
		~Fetcher() { Stop(); }

		HRESULT Open()
		{
			if(device)
				return S_OK;
			HRESULT hr = E_FAIL;
			for(const D3D_DRIVER_TYPE type : { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP })
			{
				hr = D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
					device.ReleaseAndGetAddressOf(), nullptr, context.ReleaseAndGetAddressOf());
				if(SUCCEEDED(hr))
					break;
			}
			if(FAILED(hr))
				return hr;
			// The captures use it from threads of their own
			ComPtr<ID3D11Multithread> threads;
			if(SUCCEEDED(context->QueryInterface(IID_ID3D11Multithread, reinterpret_cast<void **>(threads.GetAddressOf()))))
				threads->SetMultithreadProtected(TRUE);
			ComPtr<IDXGIDevice> dxgi;
			hr = device->QueryInterface(IID_IDXGIDevice, reinterpret_cast<void **>(dxgi.GetAddressOf()));
			ComPtr<IInspectable> wrapped;
			if(SUCCEEDED(hr))
				hr = CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), wrapped.GetAddressOf());
			if(SUCCEEDED(hr))
				hr = wrapped->QueryInterface(__uuidof(Direct3D::IDirect3DDevice), reinterpret_cast<void **>(for_capture.ReleaseAndGetAddressOf()));
			if(FAILED(hr))
				Close();
			return hr;
		}

		/** The graphics card went away (a new driver, another card): the next Open() takes what is there then. */
		void Close()
		{
			for_capture.Reset();
			context.Reset();
			device.Reset();
		}

		Direct3D::IDirect3DDevice *Device() const { return for_capture.Get(); }

		void Add(const std::shared_ptr<Pictures> &pictures)
		{
			std::lock_guard<std::mutex> lock(mutex);
			all.push_back(pictures);
			if(!thread.joinable())
			{
				stopping = false;
				thread = std::thread([this] { Run(); });
			}
		}

		void Remove(const std::shared_ptr<Pictures> &pictures)
		{
			bool none;
			{
				std::lock_guard<std::mutex> lock(mutex);
				all.erase(std::remove(all.begin(), all.end(), pictures), all.end());
				none = all.empty();
			}
			if(none)
				Stop();
		}

	private:
		ComPtr<ID3D11Device> device;
		ComPtr<ID3D11DeviceContext> context;
		ComPtr<Direct3D::IDirect3DDevice> for_capture;
		std::mutex mutex;
		std::condition_variable woken;
		std::vector<std::shared_ptr<Pictures>> all;
		std::thread thread;
		bool stopping = false;

		void Stop()
		{
			{
				std::lock_guard<std::mutex> lock(mutex);
				stopping = true;
			}
			woken.notify_all();
			if(thread.joinable())
				thread.join();
		}

		void Run()
		{
			RoInitialize(RO_INIT_MULTITHREADED);
			// While its screens sleep Windows draws a few pictures a second at most, of pages too: they stay on for as
			// long as this thread runs, which is while there are pages
			SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
			auto next = std::chrono::steady_clock::now();
			std::unique_lock<std::mutex> lock(mutex);
			while(!stopping)
			{
				const std::vector<std::shared_ptr<Pictures>> now = all;
				lock.unlock();
				for(const auto &pictures : now)
					Fetch(*pictures);
				lock.lock();
				next = std::max(next + kPace, std::chrono::steady_clock::now());
				woken.wait_until(lock, next, [this] { return stopping; });
			}
			lock.unlock();
			SetThreadExecutionState(ES_CONTINUOUS);
			RoUninitialize();
		}

		static void Fetch(Pictures &p)
		{
			std::function<void()> came;
			{
				std::lock_guard<std::mutex> lock(p.mutex);
				if(!p.pool || p.broken)
					return;
				ComPtr<Capture::IDirect3D11CaptureFrame> frame;
				for(;;)
				{
					ComPtr<Capture::IDirect3D11CaptureFrame> one;
					if(FAILED(p.pool->TryGetNextFrame(one.GetAddressOf())) || !one)
						break;
					End(frame);
					frame = one;
				}
				if(!frame)
					return;
				const HRESULT hr = Take(p, frame.Get());
				End(frame);
				if(FAILED(hr))
				{
					qCWarning(chiakiWebPages) << "a page's picture was lost:" << Code(hr);
					p.broken = true;
				}
				came = p.came;
			}
			if(came)
				came();
		}

		static void End(const ComPtr<Capture::IDirect3D11CaptureFrame> &frame)
		{
			ComPtr<Foundation::IClosable> closable;
			if(frame && SUCCEEDED(frame->QueryInterface(__uuidof(Foundation::IClosable), reinterpret_cast<void **>(closable.GetAddressOf()))))
				closable->Close();
		}

		/** From the graphics card into a QImage. */
		static HRESULT Take(Pictures &p, Capture::IDirect3D11CaptureFrame *frame)
		{
			ComPtr<Direct3D::IDirect3DSurface> surface;
			HRESULT hr = frame->get_Surface(surface.GetAddressOf());
			ComPtr<DxgiInterfaceAccess> access;
			if(SUCCEEDED(hr))
				hr = surface->QueryInterface(__uuidof(DxgiInterfaceAccess), reinterpret_cast<void **>(access.GetAddressOf()));
			ComPtr<ID3D11Texture2D> texture;
			if(SUCCEEDED(hr))
				hr = access->GetInterface(IID_ID3D11Texture2D, reinterpret_cast<void **>(texture.GetAddressOf()));
			if(FAILED(hr))
				return hr;
			D3D11_TEXTURE2D_DESC is;
			texture->GetDesc(&is);
			// One that was captured before the page got another size
			if(QSize(static_cast<int>(is.Width), static_cast<int>(is.Height)) != p.size)
				return S_OK;
			ComPtr<ID3D11Device> device;
			texture->GetDevice(device.GetAddressOf());
			ComPtr<ID3D11DeviceContext> context;
			device->GetImmediateContext(context.GetAddressOf());
			if(!p.readable)
			{
				D3D11_TEXTURE2D_DESC desc = {};
				desc.Width = is.Width;
				desc.Height = is.Height;
				desc.MipLevels = desc.ArraySize = 1;
				desc.Format = is.Format;
				desc.SampleDesc.Count = 1;
				desc.Usage = D3D11_USAGE_STAGING;
				desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
				hr = device->CreateTexture2D(&desc, nullptr, p.readable.GetAddressOf());
				if(FAILED(hr))
					return hr;
			}
			context->CopyResource(p.readable.Get(), texture.Get());
			D3D11_MAPPED_SUBRESOURCE map;
			hr = context->Map(p.readable.Get(), 0, D3D11_MAP_READ, 0, &map);
			if(FAILED(hr))
				return hr;
			// The one before the last, unless it is still being uploaded
			if(p.spare.size() != p.size || !p.spare.isDetached())
				p.spare = QImage(p.size, QImage::Format_ARGB32_Premultiplied);
			if(!p.spare.isNull())
			{
				const size_t line = static_cast<size_t>(p.size.width()) * 4;
				for(int y = 0; y < p.size.height(); y++)
					std::memcpy(p.spare.scanLine(y), static_cast<const uint8_t *>(map.pData) + static_cast<size_t>(map.RowPitch) * y, line);
				std::swap(p.last, p.spare);
				p.fresh = true;
			}
			context->Unmap(p.readable.Get(), 0);
			return S_OK;
		}
};

/** The browser behind all pages. Lives on the GUI thread, from the first page until the app ends. */
class Browser
{
	public:
		using Ready = std::function<void(const QString &problem)>;

		static Browser &Get()
		{
			static Browser *browser = [] {
				auto *made = new Browser;
				QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [made] { made->End(); });
				return made;
			}();
			return *browser;
		}

		ComPtr<ICoreWebView2Environment3> environment;
		ComPtr<Composition::ICompositor> compositor;
		ComPtr<Capture::IGraphicsCaptureItemStatics> items;
		ComPtr<Capture::IDirect3D11CaptureFramePoolStatics2> pools;
		HWND window = nullptr;
		Fetcher fetcher;

		/** `ready` hears it later: an empty text when everything is there. */
		void Need(Ready ready)
		{
			waiting.push_back(std::move(ready));
			if(starting)
				return;
			starting = true;
			const QString problem = Start();
			if(!problem.isNull())
				QMetaObject::invokeMethod(qApp, [this, problem] { Tell(problem); }, Qt::QueuedConnection);
		}

		/** The browser's process ended: the next page starts another. */
		void Gone() { environment.Reset(); }

	private:
		using CreateFunction = decltype(&CreateCoreWebView2EnvironmentWithOptions);
		using VersionFunction = decltype(&GetAvailableCoreWebView2BrowserVersionString);
		std::vector<Ready> waiting;
		bool starting = false;
		CreateFunction create = nullptr;
		VersionFunction version = nullptr;
		PDISPATCHERQUEUECONTROLLER queue = nullptr;

		static QString TooOld() { return QCoreApplication::translate("WebPageView", "Web pages in the stream need Windows 10 version 1809 or newer."); }

		/** A problem, an empty text when all is there already, or null: it is on its way. */
		QString Start()
		{
			if(environment && fetcher.Device())
				return QStringLiteral("");
			if(!compositor)
			{
				// Windows' composition wants a queue on its thread; an app that has one already keeps it
				if(auto *messaging = LoadLibraryExW(L"CoreMessaging.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))
				{
					using CreateQueue = decltype(&CreateDispatcherQueueController);
					if(auto create_queue = reinterpret_cast<CreateQueue>(reinterpret_cast<void *>(GetProcAddress(messaging, "CreateDispatcherQueueController"))))
						create_queue({ sizeof(DispatcherQueueOptions), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE }, &queue);
				}
				const Name name(L"Windows.UI.Composition.Compositor");
				ComPtr<IInspectable> made;
				HRESULT hr = RoActivateInstance(name.name, made.GetAddressOf());
				if(SUCCEEDED(hr))
					hr = made->QueryInterface(__uuidof(Composition::ICompositor), reinterpret_cast<void **>(compositor.GetAddressOf()));
				if(SUCCEEDED(hr))
					hr = Factory(L"Windows.Graphics.Capture.GraphicsCaptureItem", items);
				if(SUCCEEDED(hr))
					hr = Factory(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool", pools);
				if(FAILED(hr))
				{
					qCWarning(chiakiWebPages) << "Windows cannot capture web pages:" << Code(hr);
					compositor.Reset();
					return TooOld();
				}
			}
			if(!window)
				window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
			const HRESULT card = fetcher.Open();
			if(FAILED(card))
			{
				qCWarning(chiakiWebPages) << "no graphics card for web pages:" << Code(card);
				return QCoreApplication::translate("WebPageView", "The graphics card cannot draw web pages (%1).").arg(Code(card));
			}
			if(environment)
				return QStringLiteral("");
			if(!create)
			{
				const QString file = QDir::toNativeSeparators(QCoreApplication::applicationDirPath() + QStringLiteral("/WebView2Loader.dll"));
				if(auto *loader = LoadLibraryExW(reinterpret_cast<const wchar_t *>(file.utf16()), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH))
				{
					create = reinterpret_cast<CreateFunction>(reinterpret_cast<void *>(GetProcAddress(loader, "CreateCoreWebView2EnvironmentWithOptions")));
					version = reinterpret_cast<VersionFunction>(reinterpret_cast<void *>(GetProcAddress(loader, "GetAvailableCoreWebView2BrowserVersionString")));
				}
				if(!create || !version)
				{
					create = nullptr;
					qCWarning(chiakiWebPages) << "WebView2Loader.dll is not next to the app";
					return QCoreApplication::translate("WebPageView", "A file of the app is missing: WebView2Loader.dll. Install the app again.");
				}
			}
			Text there;
			if(FAILED(version(nullptr, &there)) || !there.text)
				return QCoreApplication::translate("WebPageView", "This needs Microsoft’s WebView2 Runtime, which is free and not on this computer yet.");
			qCInfo(chiakiWebPages) << "WebView2" << there.get();
			const QString folder = QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/browser-sources"));
			QDir().mkpath(folder);
			ComPtr<ICoreWebView2EnvironmentOptions> options;
			options.Attach(new Options);
			const HRESULT hr = create(nullptr, reinterpret_cast<const wchar_t *>(folder.utf16()), options.Get(),
				WHEN(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, [this](HRESULT result, ICoreWebView2Environment *made) {
					if(SUCCEEDED(result) && made)
						result = made->QueryInterface(IID_ICoreWebView2Environment3, reinterpret_cast<void **>(environment.ReleaseAndGetAddressOf()));
					const QString problem = FAILED(result) || !environment ? Refused(result) : QStringLiteral("");
					QMetaObject::invokeMethod(qApp, [this, problem] { Tell(problem); }, Qt::QueuedConnection);
				}));
			return FAILED(hr) ? Refused(hr) : QString();
		}

		static QString Refused(HRESULT hr)
		{
			qCWarning(chiakiWebPages) << "WebView2 did not start:" << Code(hr);
			return QCoreApplication::translate("WebPageView", "Windows’ web view did not start (%1).").arg(Code(hr));
		}

		void Tell(const QString &problem)
		{
			starting = false;
			std::vector<Ready> now;
			now.swap(waiting);
			for(const Ready &ready : now)
				ready(problem);
		}

		void End()
		{
			waiting.clear();
			environment.Reset();
			items.Reset();
			pools.Reset();
			compositor.Reset();
			fetcher.Close();
			if(window)
				DestroyWindow(window);
			window = nullptr;
		}
};
} // namespace

/** One page. Outlives its item while WebView2 still has something to say to it: then `item` is null. */
struct WebPageView::Page : std::enable_shared_from_this<WebPageView::Page>
{
	WebPageView *item;
	QString address;
	bool asked = false;
	/** What was asked for last goes on when the page's first script is in place. */
	bool prepared = false;
	ComPtr<ICoreWebView2Controller> controller;
	ComPtr<ICoreWebView2CompositionController> composed;
	ComPtr<ICoreWebView2> web;
	ComPtr<Composition::IVisual> captured, drawn;
	std::shared_ptr<Pictures> pictures;

	explicit Page(WebPageView *item) : item(item) {}

	/** Never at once: the item may be taken away by whoever hears it. */
	template<class Function>
	void Say(Function function)
	{
		if(item)
			QMetaObject::invokeMethod(item, [of = item, function] { function(of); }, Qt::QueuedConnection);
	}

	void Failed(const QString &why)
	{
		Say([why](WebPageView *of) { emit of->failed(why); });
	}

	void Failed(const char *what, HRESULT hr)
	{
		qCWarning(chiakiWebPages) << what << Code(hr);
		Failed(QCoreApplication::translate("WebPageView", "Windows’ web view did not start (%1).").arg(Code(hr)));
	}

	void Go()
	{
		if(address.isEmpty())
			return;
		if(web)
		{
			if(prepared)
				Navigate();
			return;
		}
		if(asked)
			return;
		asked = true;
		Browser::Get().Need([self = shared_from_this()](const QString &problem) {
			if(!self->item)
				return;
			if(!problem.isEmpty())
			{
				self->asked = false;
				self->Failed(problem);
				return;
			}
			self->Make();
		});
	}

	void Make()
	{
		Browser &browser = Browser::Get();
		if(!browser.environment)
		{
			asked = false;
			return Failed("the browser is gone again", E_ABORT);
		}
		const HRESULT hr = browser.environment->CreateCoreWebView2CompositionController(browser.window,
			WHEN(ICoreWebView2CreateCoreWebView2CompositionControllerCompletedHandler, ([self = shared_from_this()](HRESULT result, ICoreWebView2CompositionController *made) {
				self->asked = false;
				if(FAILED(result) || !made)
				{
					// An environment whose browser ended does not come back
					Browser::Get().Gone();
					self->Failed("no web view:", FAILED(result) ? result : E_FAIL);
					return;
				}
				self->composed = made;
				self->controller = As<ICoreWebView2Controller>(self->composed, IID_ICoreWebView2Controller);
				if(!self->item || !self->controller)
				{
					self->Close();
					return;
				}
				self->controller->get_CoreWebView2(self->web.GetAddressOf());
				const HRESULT drawn = self->Draw();
				if(FAILED(drawn) || !self->web)
				{
					self->Close();
					self->Failed("the page cannot be drawn:", FAILED(drawn) ? drawn : E_FAIL);
					return;
				}
				self->Prepare();
			})));
		if(FAILED(hr))
		{
			asked = false;
			browser.Gone();
			Failed("no web view:", hr);
		}
	}

	/** The page into a visual, the visual into pictures. */
	HRESULT Draw()
	{
		Browser &browser = Browser::Get();
		const QSize size = item->page_size;
		ComPtr<Composition::IContainerVisual> outer, inner;
		HRESULT hr = browser.compositor->CreateContainerVisual(outer.GetAddressOf());
		if(SUCCEEDED(hr))
			hr = browser.compositor->CreateContainerVisual(inner.GetAddressOf());
		if(SUCCEEDED(hr))
			hr = outer->QueryInterface(__uuidof(Composition::IVisual), reinterpret_cast<void **>(captured.ReleaseAndGetAddressOf()));
		if(SUCCEEDED(hr))
			hr = inner->QueryInterface(__uuidof(Composition::IVisual), reinterpret_cast<void **>(drawn.ReleaseAndGetAddressOf()));
		ComPtr<Composition::IVisualCollection> children;
		if(SUCCEEDED(hr))
			hr = outer->get_Children(children.GetAddressOf());
		if(SUCCEEDED(hr))
			hr = children->InsertAtTop(drawn.Get());
		if(FAILED(hr))
			return hr;
		Shape(size);
		captured->put_IsVisible(true);
		hr = composed->put_RootVisualTarget(drawn.Get());
		if(FAILED(hr))
			return hr;

		// A pixel of the page is one of the picture, whatever the screen's scale; see-through where the page is
		if(auto newer = As<ICoreWebView2Controller3>(controller, IID_ICoreWebView2Controller3))
		{
			newer->put_BoundsMode(COREWEBVIEW2_BOUNDS_MODE_USE_RAW_PIXELS);
			newer->put_ShouldDetectMonitorScaleChanges(FALSE);
			newer->put_RasterizationScale(1.0);
		}
		if(auto newer = As<ICoreWebView2Controller2>(controller, IID_ICoreWebView2Controller2))
			newer->put_DefaultBackgroundColor({ 0, 0, 0, 0 });
		controller->put_Bounds({ 0, 0, size.width(), size.height() });
		controller->put_IsVisible(TRUE);
		return Watch(size);
	}

	void Shape(const QSize &size)
	{
		const Foundation::Numerics::Vector2 now = { static_cast<FLOAT>(size.width()), static_cast<FLOAT>(size.height()) };
		if(captured)
			captured->put_Size(now);
		if(drawn)
			drawn->put_Size(now);
	}

	HRESULT Watch(const QSize &size)
	{
		Browser &browser = Browser::Get();
		ComPtr<Capture::IGraphicsCaptureItem> source;
		HRESULT hr = browser.items->CreateFromVisual(captured.Get(), source.GetAddressOf());
		auto made = std::make_shared<Pictures>();
		made->size = size;
		if(SUCCEEDED(hr))
			hr = browser.pools->CreateFreeThreaded(browser.fetcher.Device(), kPixels,
				kWaiting, { size.width(), size.height() }, made->pool.GetAddressOf());
		if(SUCCEEDED(hr))
			hr = made->pool->CreateCaptureSession(source.Get(), made->session.GetAddressOf());
		if(FAILED(hr))
			return hr;
		ComPtr<Capture::IGraphicsCaptureSession2> without_pointer;
		if(SUCCEEDED(made->session->QueryInterface(__uuidof(Capture::IGraphicsCaptureSession2), reinterpret_cast<void **>(without_pointer.GetAddressOf()))))
			without_pointer->put_IsCursorCaptureEnabled(false);
		ComPtr<Capture::IGraphicsCaptureSession3> without_frame;
		if(SUCCEEDED(made->session->QueryInterface(__uuidof(Capture::IGraphicsCaptureSession3), reinterpret_cast<void **>(without_frame.GetAddressOf()))))
			without_frame->put_IsBorderRequired(false);
		made->came = [weak = weak_from_this()] {
			QMetaObject::invokeMethod(qApp, [weak] {
				if(auto self = weak.lock())
					self->Came();
			}, Qt::QueuedConnection);
		};
		hr = made->session->StartCapture();
		if(FAILED(hr))
			return hr;
		pictures = made;
		browser.fetcher.Add(pictures);
		return S_OK;
	}

	/** On the GUI thread: there is a new picture, or there will be none any more. */
	void Came()
	{
		if(!item || !pictures)
			return;
		bool broken;
		{
			std::lock_guard<std::mutex> lock(pictures->mutex);
			broken = pictures->broken;
		}
		if(!broken)
			return item->update();
		// The graphics card is gone: all of the page anew, on what is there now
		Close();
		Browser::Get().fetcher.Close();
		Failed(QCoreApplication::translate("WebPageView", "The graphics card was away for a moment."));
	}

	void Prepare()
	{
		ComPtr<ICoreWebView2Settings> settings;
		web->get_Settings(settings.GetAddressOf());
		if(settings)
		{
			settings->put_IsWebMessageEnabled(TRUE);
			settings->put_AreHostObjectsAllowed(FALSE);
			settings->put_AreDefaultScriptDialogsEnabled(FALSE);
			settings->put_AreDefaultContextMenusEnabled(FALSE);
			settings->put_AreDevToolsEnabled(FALSE);
			settings->put_IsStatusBarEnabled(FALSE);
			settings->put_IsZoomControlEnabled(FALSE);
			settings->put_IsBuiltInErrorPageEnabled(FALSE);
			if(auto newer = As<ICoreWebView2Settings4>(settings, IID_ICoreWebView2Settings4))
			{
				newer->put_IsPasswordAutosaveEnabled(FALSE);
				newer->put_IsGeneralAutofillEnabled(FALSE);
			}
		}
		// Its sound comes through the script; Windows itself plays none of it
		if(auto newer = As<ICoreWebView2_8>(web, IID_ICoreWebView2_8))
			newer->put_IsMuted(TRUE);

		EventRegistrationToken token;
		const std::weak_ptr<Page> weak = weak_from_this();
		web->add_NavigationStarting(WHEN(ICoreWebView2NavigationStartingEventHandler, ([weak](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *args) {
			auto self = weak.lock();
			Text to;
			args->get_Uri(&to);
			const QString scheme = QUrl(to.get()).scheme().toLower();
			static const QStringList fine = { QStringLiteral("http"), QStringLiteral("https"), QStringLiteral("about"), QStringLiteral("data"), QStringLiteral("blob") };
			if(!self || !fine.contains(scheme))
				args->put_Cancel(TRUE);
			else
				self->Say([](WebPageView *of) { emit of->started(); });
		})), &token);
		web->add_NavigationCompleted(WHEN(ICoreWebView2NavigationCompletedEventHandler, ([weak](ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *args) {
			if(auto self = weak.lock())
				self->Arrived(args);
		})), &token);
		web->add_DocumentTitleChanged(WHEN(ICoreWebView2DocumentTitleChangedEventHandler, ([weak](ICoreWebView2 *of, IUnknown *) {
			Text title;
			of->get_DocumentTitle(&title);
			if(auto self = weak.lock())
				self->Say([now = title.get()](WebPageView *item) {
					item->page_title = now;
					emit item->titleChanged();
				});
		})), &token);
		web->add_WebMessageReceived(WHEN(ICoreWebView2WebMessageReceivedEventHandler, ([weak](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *args) {
			Text text;
			if(FAILED(args->TryGetWebMessageAsString(&text)))
				return;
			if(auto self = weak.lock())
				self->Say([now = text.get()](WebPageView *item) { emit item->message(now); });
		})), &token);
		web->add_ProcessFailed(WHEN(ICoreWebView2ProcessFailedEventHandler, ([weak](ICoreWebView2 *, ICoreWebView2ProcessFailedEventArgs *args) {
			COREWEBVIEW2_PROCESS_FAILED_KIND kind = COREWEBVIEW2_PROCESS_FAILED_KIND_UNKNOWN_PROCESS_EXITED;
			args->get_ProcessFailedKind(&kind);
			if(auto self = weak.lock())
				self->Crashed(kind);
		})), &token);
		// A page in a stream has nobody to ask
		web->add_PermissionRequested(WHEN(ICoreWebView2PermissionRequestedEventHandler, ([](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *args) {
			args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
		})), &token);
		web->add_NewWindowRequested(WHEN(ICoreWebView2NewWindowRequestedEventHandler, ([](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *args) {
			args->put_Handled(TRUE);
		})), &token);
		if(auto newer = As<ICoreWebView2_4>(web, IID_ICoreWebView2_4))
			newer->add_DownloadStarting(WHEN(ICoreWebView2DownloadStartingEventHandler, ([](ICoreWebView2 *, ICoreWebView2DownloadStartingEventArgs *args) {
				args->put_Cancel(TRUE);
				args->put_Handled(TRUE);
			})), &token);
		if(auto newer = As<ICoreWebView2_10>(web, IID_ICoreWebView2_10))
			newer->add_BasicAuthenticationRequested(WHEN(ICoreWebView2BasicAuthenticationRequestedEventHandler, ([](ICoreWebView2 *, ICoreWebView2BasicAuthenticationRequestedEventArgs *args) {
				args->put_Cancel(TRUE);
			})), &token);
		if(auto newer = As<ICoreWebView2_18>(web, IID_ICoreWebView2_18))
			newer->add_LaunchingExternalUriScheme(WHEN(ICoreWebView2LaunchingExternalUriSchemeEventHandler, ([](ICoreWebView2 *, ICoreWebView2LaunchingExternalUriSchemeEventArgs *args) {
				args->put_Cancel(TRUE);
			})), &token);

		const QString script = item->script;
		const HRESULT hr = web->AddScriptToExecuteOnDocumentCreated(reinterpret_cast<const wchar_t *>(script.utf16()),
			WHEN(ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler, ([weak](HRESULT result, LPCWSTR) {
				if(FAILED(result))
					qCWarning(chiakiWebPages) << "a page without its sound:" << Code(result);
				if(auto self = weak.lock(); self && self->item && self->web)
				{
					self->prepared = true;
					self->Navigate();
				}
			})));
		if(FAILED(hr))
			Failed("the page's script:", hr);
	}

	void Navigate()
	{
		web->Stop();
		const QString to = QString::fromUtf8(QUrl(address).toEncoded());
		const HRESULT hr = web->Navigate(reinterpret_cast<const wchar_t *>(to.utf16()));
		if(FAILED(hr))
			Failed(hr == E_INVALIDARG ? QCoreApplication::translate("WebPageView", "That is not the address of a web page.")
				: QCoreApplication::translate("WebPageView", "The page did not open (%1).").arg(Code(hr)));
	}

	void Arrived(ICoreWebView2NavigationCompletedEventArgs *args)
	{
		BOOL fine = FALSE;
		COREWEBVIEW2_WEB_ERROR_STATUS why = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
		args->get_IsSuccess(&fine);
		args->get_WebErrorStatus(&why);
		int http = 0;
		ComPtr<ICoreWebView2NavigationCompletedEventArgs2> newer;
		if(SUCCEEDED(args->QueryInterface(IID_ICoreWebView2NavigationCompletedEventArgs2, reinterpret_cast<void **>(newer.GetAddressOf()))))
			newer->get_HttpStatusCode(&http);
		// Another address took its place
		if(!fine && why == COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED)
			return;
		if(!fine || http >= 400)
			qCInfo(chiakiWebPages) << "a page did not open: status" << static_cast<int>(why) << "http" << http;
		if(http >= 400)
			Failed(QCoreApplication::translate("WebPageView", "The website answered with error %1.").arg(http));
		else if(fine)
			Say([](WebPageView *of) { emit of->finished(); });
		else
			Failed(Why(why));
	}

	static QString Why(COREWEBVIEW2_WEB_ERROR_STATUS why)
	{
		switch(why)
		{
			case COREWEBVIEW2_WEB_ERROR_STATUS_HOST_NAME_NOT_RESOLVED:
				return QCoreApplication::translate("WebPageView", "There is no website at this address.");
			// (what it says about a computer that is there but has no website)
			case COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN:
			case COREWEBVIEW2_WEB_ERROR_STATUS_CANNOT_CONNECT:
			case COREWEBVIEW2_WEB_ERROR_STATUS_SERVER_UNREACHABLE:
			case COREWEBVIEW2_WEB_ERROR_STATUS_TIMEOUT:
				return QCoreApplication::translate("WebPageView", "The website does not answer.");
			case COREWEBVIEW2_WEB_ERROR_STATUS_DISCONNECTED:
			case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_ABORTED:
			case COREWEBVIEW2_WEB_ERROR_STATUS_CONNECTION_RESET:
				return QCoreApplication::translate("WebPageView", "The connection to the website was lost.");
			case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT:
			case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_EXPIRED:
			case COREWEBVIEW2_WEB_ERROR_STATUS_CLIENT_CERTIFICATE_CONTAINS_ERRORS:
			case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_REVOKED:
			case COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID:
				return QCoreApplication::translate("WebPageView", "The website’s certificate is not valid.");
			default:
				return QCoreApplication::translate("WebPageView", "The page did not open.");
		}
	}

	void Crashed(COREWEBVIEW2_PROCESS_FAILED_KIND kind)
	{
		// Its helpers come back by themselves
		if(kind != COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED && kind != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED
			&& kind != COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE)
			return;
		qCWarning(chiakiWebPages) << "a page crashed:" << static_cast<int>(kind);
		if(kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED)
		{
			Browser::Get().Gone();
			// Not while it is calling
			QMetaObject::invokeMethod(qApp, [self = shared_from_this()] { self->Close(); }, Qt::QueuedConnection);
		}
		Failed(QCoreApplication::translate("WebPageView", "The page crashed."));
	}

	void Resize(const QSize &size)
	{
		if(!controller || !pictures)
			return;
		Shape(size);
		controller->put_Bounds({ 0, 0, size.width(), size.height() });
		std::lock_guard<std::mutex> lock(pictures->mutex);
		pictures->size = size;
		pictures->readable.Reset();
		const HRESULT hr = pictures->pool->Recreate(Browser::Get().fetcher.Device(), kPixels,
			kWaiting, { size.width(), size.height() });
		if(FAILED(hr))
			qCWarning(chiakiWebPages) << "a page kept its size:" << Code(hr);
	}

	void Close()
	{
		if(pictures)
		{
			const std::shared_ptr<Pictures> gone = std::move(pictures);
			pictures.reset();
			{
				std::lock_guard<std::mutex> lock(gone->mutex);
				gone->came = nullptr;
				for(IUnknown *one : { static_cast<IUnknown *>(gone->session.Get()), static_cast<IUnknown *>(gone->pool.Get()) })
				{
					ComPtr<Foundation::IClosable> closable;
					if(one && SUCCEEDED(one->QueryInterface(__uuidof(Foundation::IClosable), reinterpret_cast<void **>(closable.GetAddressOf()))))
						closable->Close();
				}
				gone->session.Reset();
				gone->pool.Reset();
			}
			Browser::Get().fetcher.Remove(gone);
		}
		if(controller)
			controller->Close();
		web.Reset();
		composed.Reset();
		controller.Reset();
		captured.Reset();
		drawn.Reset();
		prepared = false;
	}
};

WebPageView::WebPageView(QQuickItem *parent) : QQuickItem(parent), page(std::make_shared<Page>(this))
{
	setFlag(ItemHasContents);
}

WebPageView::~WebPageView()
{
	page->item = nullptr;
	page->Close();
}

void WebPageView::setPageWidth(int width)
{
	SetPageSize({ width, page_size.height() });
}

void WebPageView::setPageHeight(int height)
{
	SetPageSize({ page_size.width(), height });
}

void WebPageView::SetPageSize(const QSize &size)
{
	const QSize now = size.expandedTo({ 16, 16 }).boundedTo({ 4096, 4096 });
	if(now == page_size)
		return;
	page_size = now;
	page->Resize(now);
	emit pageSizeChanged();
}

void WebPageView::open(const QString &address)
{
	page->address = address;
	page->Go();
}

void WebPageView::again()
{
	if(page->web && page->prepared)
		page->web->CallDevToolsProtocolMethod(L"Page.reload", L"{\"ignoreCache\":true}", nullptr);
	else
		page->Go();
}

QSGNode *WebPageView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
	auto *node = static_cast<QSGSimpleTextureNode *>(old);
	QImage image;
	if(const std::shared_ptr<Pictures> &pictures = page->pictures)
	{
		std::lock_guard<std::mutex> lock(pictures->mutex);
		if(pictures->fresh || !node)
			image = pictures->last;
		pictures->fresh = false;
	}
	if(!image.isNull())
	{
		if(QSGTexture *texture = window()->createTextureFromImage(image))
		{
			if(!node)
			{
				node = new QSGSimpleTextureNode;
				node->setOwnsTexture(true);
				node->setFiltering(QSGTexture::Linear);
			}
			node->setTexture(texture);
		}
	}
	if(!node)
		return nullptr;
	node->setRect(boundingRect());
	return node;
}
