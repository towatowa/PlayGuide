#include "pch.h"
#include "WebViewPage.xaml.h"
#if __has_include("WebViewPage.g.cpp")
#include "WebViewPage.g.cpp"
#endif
using namespace winrt::Microsoft::Web::WebView2::Core;
#include "Logger.h"
#include <winrt/Windows.Storage.h>
#include "Win32Helper.h"
#include "Global.h"
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Windows::Graphics::Imaging;

// To learn more about WinUI, the WinUI project structure,
// and more about our project templates, see: http://aka.ms/winui-project-info.

namespace winrt::PlayGuide::implementation
{
	decltype(WebViewPage::m_webView2Environment) WebViewPage::m_webView2Environment = nullptr;
	decltype(WebViewPage::m_localFolder)WebViewPage::m_localFolder{ L"" };


	WebViewPage::WebViewPage()
	{
		this->InitializeComponent();
	}
	WebViewPage::WebViewPage(hstring url, int idx)
	{
		this->InitializeComponent();
		m_url = url;
		id = idx;
		auto weak_this = this->get_weak();
		//这里 webview2的初始化时机问题，由于Loaded是在加入 Visual Tree 才会 Loaded（就是设置为导航页时）
		//因此如果在Loaded初始化会有白屏，正确的逻辑时机选择在Loaded更合适, 后续可以做WebView 预加载池优化响应速度
		/*DispatcherQueue().TryEnqueue([weak_this]() {
			if (auto self = weak_this.get()) {
				self->InitializeWebView();
			}
			});
		*/
		this->Loaded([weak_this](auto&&, auto&&) {
			if (auto self = weak_this.get()) {
				self->InitializeWebView();
			}
			});
	}

	void WebViewPage::PlayPause() noexcept
	{
		webView.ExecuteScriptAsync(LR"(
        (() => {
            const v = document.querySelector('video');
            if (v) v.paused ? v.play() : v.pause();
        })();
    )");
	}

	void WebViewPage::Seek(int sec) noexcept
	{
		std::wstring js = LR"(
        (() => {
            const v = document.querySelector('video');
            if (v) v.currentTime += )" + std::to_wstring(sec) + LR"(;
        })();
    )";

		webView.ExecuteScriptAsync(js);
	}

	void WebViewPage::Close()
	{
		if (webView)
		{
			try
			{
				if (auto core = webView.CoreWebView2())
				{
					core.Stop();
				}

				webView.Close();
			}
			catch (...)
			{
			}

			webView = (nullptr);
		}
	}

	hstring WebViewPage::GetUrl() noexcept
	{
		return webView.CoreWebView2().Source();
	}

	hstring WebViewPage::WebTitle() noexcept
	{
		return webView.CoreWebView2().DocumentTitle();
	}

	winrt::Windows::Foundation::IAsyncAction WebViewPage::InitializeEnvironment()
	{
		// 👇 创建带参数的环境
		winrt::Microsoft::Web::WebView2::Core::CoreWebView2EnvironmentOptions options;
		options.AdditionalBrowserArguments(
			L"--disable-background-timer-throttling "
			L"--disable-backgrounding-occluded-windows "
			L"--disable-renderer-backgrounding "
			L"--autoplay-policy=no-user-gesture-required"
		);

		if (m_localFolder.empty()) {
			m_localFolder = Win32Helper::GetLocalAppDataPath(); //winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path();
			m_localFolder = m_localFolder / "PlayGuide_Data";
			if (!utils::CreateDirectoryIfNotExists(m_localFolder)) {
				LOG_ERROR << "CreateDirectoryIfNotExists failed.\n";
			}
		}

		if (!m_webView2Environment) {
			m_webView2Environment = co_await winrt::Microsoft::Web::WebView2::Core::CoreWebView2Environment::CreateWithOptionsAsync(
				L"",
				m_localFolder.c_str(),// userDataFolder（可自定义）
				options
			);
		}
	}

	winrt::Windows::Foundation::IAsyncAction WebViewPage::InitializeWebView()
	{
		if (webView) co_return; //页面已经存在不需要初始化
		try {
			CreateWebView();
			auto weak_this = get_weak();
			if (!m_webView2Environment) {
				co_await InitializeEnvironment();
			}
			co_await webView.EnsureCoreWebView2Async(m_webView2Environment);
			auto core = webView.CoreWebView2();

			if (!core) {
				LOG_ERROR << "webView.CoreWebView2 is return nullptr.\n";
				throw std::runtime_error("webView.CoreWebView2 is return nullptr.");
			}

			core.NewWindowRequested([weak_this](auto const& sender, auto const& args)
				{
					if (auto self = weak_this.get())
					{
						args.Handled(true);
						/*
						auto core = self->webView.CoreWebView2();
						if (core)
						{
							core.Navigate(args.Uri());
						}
						*/
						hstring url = args.Uri();
						g_newWindowRequested.Invoke({ 65535, L"", url.c_str() });
					}
				});
			// 页面加载完成事件
			/*
			core.NavigationCompleted(
				[weak_this](auto&& sender, auto&& args)
				{
					if (auto self = weak_this.get())
					{
						bool isSuccess = args.IsSuccess();       // 是否加载成功
						hstring url = sender.Source();           // 最终 URL
						hstring title = sender.DocumentTitle();  // 网页标题

						LOG_INFO << L"页面加载完成：" << title.c_str() << L"\n";

						// 触发事件通知 MainWindow
						TabInfo info{ self->id, title.c_str(), url.c_str() };
						//g_webViewComplatedEvent.Invoke(info);
					}
				})
			core.DOMContentLoaded(
				[core, weak_this](auto const&, auto const&)
				{
					if (auto self = weak_this.get()) {
						core.ExecuteScriptAsync(L"document.title").Completed([self](auto const& op, auto)
							{
								auto result = op.GetResults();
								auto title = self->UnwrapJsString(result);
								TabInfo info{ self->id, title.c_str(), L""};
								g_webViewComplatedEvent.Invoke(info);
								LOG_DEBUG << L"页面加载完成：" << result.c_str() << L"\n";
							});
					}
				});*/
			core.DocumentTitleChanged(
				[weak_this](auto const& sender, auto const&)
				{
					if (auto self = weak_this.get()) {
						auto title = sender.DocumentTitle();
						TabInfo info{ self->id, title.c_str(), L"" };
						g_documentTitleChanged.Invoke(info);
						self->m_title = title;
						LOG_DEBUG << L"页面加载完成：" << title.c_str() << L"\n";
					}
				});
			
			core.SourceChanged(
				[weak_this, core](auto const&, auto const&)
				{
					if (auto self = weak_this.get()) {
						auto url = core.Source();
						TabInfo info{ self->id, L"", url.c_str()};
						g_sourceChanged.Invoke(info);
					}
				});
			core.NavigationStarting([weak_this](auto&&, auto&&) {
				if (auto self = weak_this.get()) {
					TabInfo info{ self->id, L"", L"" };
					g_navigationStarting.Invoke(info);
				}
				});
			webView.Source(winrt::Windows::Foundation::Uri(m_url));
			core.FaviconChanged(
				[weak_this](auto const& sender, auto const&)
				{
					if (auto self = weak_this.get())
					{
						self->FetchFaviconAsync();
					}
				});
			core.IsDocumentPlayingAudioChanged(
				[weak_this](auto const&, auto const&)
				{
					if (auto self = weak_this.get())
					{
						bool playing =
							self->webView.CoreWebView2().IsDocumentPlayingAudio();

						TabInfoEx info;
						info.idx = self->id;
						info.isPlayingAudio = playing;

						g_isDocumentPlayingAudio.Invoke(info);
					}
				});
		}
		catch (std::exception e)
		{
			std::string str = "InitWebView Error! " + std::string(e.what()) + "\n";
			LOG_ERROR << str;
		}
	}

	void WebViewPage::CreateWebView()
	{
		webView = winrt::Microsoft::UI::Xaml::Controls::WebView2();

		RootGrid().Children().Append(webView);
	}

	winrt::hstring WebViewPage::UnwrapJsString(winrt::hstring const& json)
	{
		using namespace winrt::Windows::Data::Json;

		return JsonValue::Parse(json).GetString();
	}

	Windows::Foundation::IAsyncAction WebViewPage::FetchFaviconAsync()
	{
		auto weak_this = get_weak();
		auto core = webView.CoreWebView2();
		if (!core) co_return;

		// 1. 获取图标流
		auto stream = co_await core.GetFaviconAsync(CoreWebView2FaviconImageFormat::Png);
		if (!stream) co_return;

		// 2. 切换到后台线程解码，避免卡顿
		co_await winrt::resume_background();

		Windows::Graphics::Imaging::SoftwareBitmap targetBitmap{ nullptr };

		try
		{
			auto randomAccessStream = stream.as<Windows::Storage::Streams::IRandomAccessStream>();
			auto decoder = co_await Windows::Graphics::Imaging::BitmapDecoder::CreateAsync(randomAccessStream);

			// 先获取原始位图
			auto originalBitmap = co_await decoder.GetSoftwareBitmapAsync();

			// 🔥 关键修复：检查并强制转换位图格式为 Bgra8 + Premultiplied
			if (originalBitmap.BitmapPixelFormat() != Windows::Graphics::Imaging::BitmapPixelFormat::Bgra8 ||
				originalBitmap.BitmapAlphaMode() != Windows::Graphics::Imaging::BitmapAlphaMode::Premultiplied)
			{
				targetBitmap = Windows::Graphics::Imaging::SoftwareBitmap::Convert(
					originalBitmap,
					Windows::Graphics::Imaging::BitmapPixelFormat::Bgra8,
					Windows::Graphics::Imaging::BitmapAlphaMode::Premultiplied
				);
				// 释放原位图内存
				originalBitmap.Close();
			}
			else
			{
				targetBitmap = originalBitmap;
			}
		}
		catch (winrt::hresult_error const& ex)
		{
			// 捕获解码或转换失败
			LOG_ERROR << ((L"Favicon Decode Error: " + std::wstring(ex.message()) + L"\n").c_str());
			co_return;
		}

		// 3. 彻底回到 UI 线程后再创建和操作 UI 对象
		co_await wil::resume_foreground(DispatcherQueue());

		auto self = weak_this.get();
		if (!self || !targetBitmap)
		{
			if (targetBitmap) targetBitmap.Close();
			co_return;
		}

		try
		{
			// 4. 在 UI 线程创建并设置图片源
			auto imageSource = winrt::Microsoft::UI::Xaml::Media::Imaging::SoftwareBitmapSource();

			// 此时格式已绝对正确，不会再抛出参数或格式不匹配异常
			co_await imageSource.SetBitmapAsync(targetBitmap);

			// 5. 释放位图原生内存（ImageSource 内部已完成复制）
			targetBitmap.Close();

			// 6. 触发通知
			TabInfoEx info;
			info.idx = self->id;
			info.favicon = imageSource;

			g_faviconChanged.Invoke(info);
		}
		catch (winrt::hresult_error const& ex)
		{
			// 捕获 UI 线程设置失败
			LOG_ERROR << ((L"Favicon UI Set Error: " + std::wstring(ex.message()) + L"\n").c_str());
			if (targetBitmap) targetBitmap.Close();
		}

	}
}