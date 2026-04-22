#pragma once

namespace NL::UI
{
    enum class RendererType : char
    {
        DeferredContext = 0,
        SyncCopy = 1,
    };

    /// <summary>
    /// Chromium media-stream permission handling for getUserMedia().
    /// Default keeps prior behavior (embedded permission UI may not resolve; callers should opt in explicitly).
    /// </summary>
    enum class MediaAccessPermissionPolicy : unsigned char
    {
        Default = 0,
        /// Allow microphone-only capture on secure origins (https, or localhost / 127.0.0.1 over http).
        /// Does not auto-allow camera or screen capture.
        SecureOriginAudioCapture = 1,
    };

    /// <summary>
    /// Global (API) settings
    /// </summary>
    struct Settings
    {
        /// <summary>
        /// Cef debugging port (http://localhost:9009)
        /// </summary>
        int remoteDebuggingPort = 9009;
        /// <summary>
        /// Set to true to allow language switching in the game native menus (console, race, etc.)
        /// </summary>
        bool nativeMenuLangSwitching = true;
        /// <summary>
        /// Renderer type
        /// </summary>
        RendererType rendererType = RendererType::SyncCopy;
        MediaAccessPermissionPolicy mediaAccessPermissionPolicy = MediaAccessPermissionPolicy::Default;
        char padReserved{};
    };
    static_assert(sizeof(Settings) == 8);

    /// <summary>
    /// Browser settings
    /// </summary>
    struct BrowserSettings
    {
        /// <summary>
        /// Desired frame rate
        /// </summary>
        int frameRate = 60;
        int reservPad = 0;
    };
    static_assert(sizeof(BrowserSettings) == 8);
}
