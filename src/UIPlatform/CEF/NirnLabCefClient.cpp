#include "NirnLabCefClient.h"

#include <include/internal/cef_types.h>

namespace NL::CEF
{
    namespace
    {
        std::string GetActiveUrl(CefRefPtr<CefBrowser> browser, CefRefPtr<CefFrame> frame)
        {
            return frame ? frame->GetURL().ToString()
                         : browser ? browser->GetMainFrame()->GetURL().ToString() : "";
        }

        bool IsSecureEnoughForAutoMic(const std::string& url)
        {
            if (url.rfind("https://", 0) == 0)
            {
                return true;
            }
            if (url.rfind("http://localhost", 0) == 0 || url.rfind("http://127.0.0.1", 0) == 0)
            {
                return true;
            }
            return false;
        }
    }

    NirnLabCefClient::NirnLabCefClient(std::shared_ptr<NL::Providers::ICEFSettingsProvider> a_settingsProvider)
        : m_settingsProvider(std::move(a_settingsProvider))
    {
        const auto rendererType = m_settingsProvider->GetGlobalSettings().rendererType;
        switch (rendererType)
        {
        case NL::UI::RendererType::DeferredContext:
        default: {
            using RenderLayer = NL::Render::CEFCopyRenderLayer;
            static_assert(std::is_base_of_v<CefRenderHandler, RenderLayer>);

            auto renderLayer = new RenderLayer();
            m_cefRenderLayer = CefRefPtr<NL::Render::IRenderLayer>(renderLayer);
            m_cefRenderHandler = CefRefPtr<CefRenderHandler>(static_cast<CefRenderHandler*>(renderLayer));
            break;
        }
        case NL::UI::RendererType::SyncCopy: {
            using RenderLayer = NL::Render::CEFSyncCopyRenderLayer;
            static_assert(std::is_base_of_v<CefRenderHandler, RenderLayer>);

            auto renderLayer = new RenderLayer();
            m_cefRenderLayer = CefRefPtr<NL::Render::IRenderLayer>(renderLayer);
            m_cefRenderHandler = CefRefPtr<CefRenderHandler>(static_cast<CefRenderHandler*>(renderLayer));
            break;
        }
        }
    }

    CefRefPtr<NL::Render::IRenderLayer> NirnLabCefClient::GetRenderLayer()
    {
        return m_cefRenderLayer;
    }

    CefRefPtr<CefBrowser> NirnLabCefClient::GetBrowser()
    {
        return m_cefBrowser;
    }

    bool NirnLabCefClient::IsBrowserReady()
    {
        return m_cefBrowser != nullptr;
    }

    CefRefPtr<CefLifeSpanHandler> NirnLabCefClient::GetLifeSpanHandler()
    {
        return this;
    }

    CefRefPtr<CefLoadHandler> NirnLabCefClient::GetLoadHandler()
    {
        return this;
    }

    CefRefPtr<CefRenderHandler> NirnLabCefClient::GetRenderHandler()
    {
        return m_cefRenderHandler;
    }

    CefRefPtr<CefJSDialogHandler> NirnLabCefClient::GetJSDialogHandler()
    {
        return this;
    }

    CefRefPtr<CefPermissionHandler> NirnLabCefClient::GetPermissionHandler()
    {
        return this;
    }

    bool NirnLabCefClient::OnProcessMessageReceived(CefRefPtr<CefBrowser> browser,
                                                    CefRefPtr<CefFrame> frame,
                                                    CefProcessId source_process,
                                                    CefRefPtr<CefProcessMessage> message)
    {
        onIPCMessageReceived(message);
        return true;
    }

    void NirnLabCefClient::OnAfterCreated(CefRefPtr<CefBrowser> browser)
    {
        m_cefBrowser = browser;
        spdlog::info("{}: browser with id {} using \"{}\" render layer", NameOf(NirnLabCefClient::OnAfterCreated), browser->GetIdentifier(), m_cefRenderLayer->GetName());
        spdlog::info("{}: mediaAccessPermissionPolicy={}",
                     NameOf(NirnLabCefClient::OnAfterCreated),
                     static_cast<int>(m_settingsProvider ? m_settingsProvider->GetGlobalSettings().mediaAccessPermissionPolicy
                                                         : NL::UI::MediaAccessPermissionPolicy::Default));
        onAfterBrowserCreated(browser);
    }

    void NirnLabCefClient::OnBeforeClose(CefRefPtr<CefBrowser> browser)
    {
        onBeforeBrowserClose(browser);
        m_cefBrowser = nullptr;
    }

    void NirnLabCefClient::OnLoadStart(CefRefPtr<CefBrowser> browser,
                                       CefRefPtr<CefFrame> frame,
                                       TransitionType transition_type)
    {
        if (browser->IsSame(m_cefBrowser) && frame->IsMain())
        {
            onMainFrameLoadStart();
        }
    }

    void NirnLabCefClient::OnLoadEnd(CefRefPtr<CefBrowser> browser,
                                     CefRefPtr<CefFrame> frame,
                                     int httpStatusCode)
    {
        // YES, httpStatusCode can be negative o_O
        if (browser->IsSame(m_cefBrowser) && frame->IsMain() && httpStatusCode >= 0)
        {
            onMainFrameLoadEnd();
        }
    }

    void NirnLabCefClient::OnLoadError(CefRefPtr<CefBrowser> browser,
                                       CefRefPtr<CefFrame> frame,
                                       ErrorCode errorCode,
                                       const CefString& errorText,
                                       const CefString& failedUrl)
    {
        spdlog::error("NirnLabCefClient::OnLoadError, url {}, text {}", failedUrl.ToString().data(), errorText.ToString().data());
    }

    bool NirnLabCefClient::OnJSDialog(CefRefPtr<CefBrowser> browser,
                                      const CefString& origin_url,
                                      JSDialogType dialog_type,
                                      const CefString& message_text,
                                      const CefString& default_prompt_text,
                                      CefRefPtr<CefJSDialogCallback> callback,
                                      bool& suppress_message)
    {
        suppress_message = false;
        return false;
    }

    bool NirnLabCefClient::OnRequestMediaAccessPermission(CefRefPtr<CefBrowser> browser,
                                                        CefRefPtr<CefFrame> frame,
                                                        const CefString& requesting_origin,
                                                        uint32_t requested_permissions,
                                                        CefRefPtr<CefMediaAccessCallback> callback)
    {
        if (!m_settingsProvider || !callback)
        {
            return false;
        }

        const auto policy = m_settingsProvider->GetGlobalSettings().mediaAccessPermissionPolicy;
        if (policy != NL::UI::MediaAccessPermissionPolicy::SecureOriginAudioCapture)
        {
            return false;
        }

        const auto requestingOrigin = requesting_origin.ToString();
        const auto currentUrl = GetActiveUrl(browser, frame);

        const bool wantsAudio =
            (requested_permissions & CEF_MEDIA_PERMISSION_DEVICE_AUDIO_CAPTURE) != 0;
        const bool wantsOtherCapture =
            (requested_permissions & ~CEF_MEDIA_PERMISSION_DEVICE_AUDIO_CAPTURE) != 0;

        const bool securePage = IsSecureEnoughForAutoMic(currentUrl);
        const bool allowAudioCapture = wantsAudio && !wantsOtherCapture && securePage;

        spdlog::info(
            "{}: media permission request origin='{}' url='{}' perms={} allowAudioCapture={}",
            NameOf(NirnLabCefClient::OnRequestMediaAccessPermission),
            requestingOrigin,
            currentUrl,
            requested_permissions,
            allowAudioCapture);

        if (allowAudioCapture)
        {
            callback->Continue(CEF_MEDIA_PERMISSION_DEVICE_AUDIO_CAPTURE);
        }
        else
        {
            callback->Cancel();
        }

        return true;
    }

    bool NirnLabCefClient::OnShowPermissionPrompt(CefRefPtr<CefBrowser> browser,
                                                  uint64_t prompt_id,
                                                  const CefString& requesting_origin,
                                                  uint32_t requested_permissions,
                                                  CefRefPtr<CefPermissionPromptCallback> callback)
    {
        if (!m_settingsProvider || !callback)
        {
            return false;
        }

        const auto policy = m_settingsProvider->GetGlobalSettings().mediaAccessPermissionPolicy;
        if (policy != NL::UI::MediaAccessPermissionPolicy::SecureOriginAudioCapture)
        {
            return false;
        }

        const auto requestingOrigin = requesting_origin.ToString();
        const auto currentUrl = GetActiveUrl(browser, nullptr);
        const bool wantsMic =
            (requested_permissions & CEF_PERMISSION_TYPE_MIC_STREAM) != 0;
        const bool wantsOtherPermissions =
            (requested_permissions & ~CEF_PERMISSION_TYPE_MIC_STREAM) != 0;
        const bool securePage =
            IsSecureEnoughForAutoMic(!requestingOrigin.empty() ? requestingOrigin : currentUrl);
        const bool allowMicPrompt = wantsMic && !wantsOtherPermissions && securePage;

        spdlog::info(
            "{}: prompt_id={} origin='{}' url='{}' perms={} allowMicPrompt={}",
            NameOf(NirnLabCefClient::OnShowPermissionPrompt),
            prompt_id,
            requestingOrigin,
            currentUrl,
            requested_permissions,
            allowMicPrompt);

        if (!allowMicPrompt)
        {
            return false;
        }

        callback->Continue(CEF_PERMISSION_RESULT_ACCEPT);
        return true;
    }

    void NirnLabCefClient::OnDismissPermissionPrompt(CefRefPtr<CefBrowser> browser,
                                                     uint64_t prompt_id,
                                                     cef_permission_request_result_t result)
    {
        spdlog::info("{}: prompt_id={} result={}",
                     NameOf(NirnLabCefClient::OnDismissPermissionPrompt),
                     prompt_id,
                     static_cast<int>(result));
    }
}
